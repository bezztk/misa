use crate::api::error::{ApiError, ApiResult};
use crate::models::entity::EntityType;
use crate::models::routine::{CreateRoutineRequest, Routine, RoutineListItem, SystemRoutineType};
use crate::models::system_task::{EXPIRED_SYSTEM_TASK_STATE_ID, TaskField};
use crate::repositories::{comment_repository, entity_repository};
use chrono::{DateTime, NaiveDate, NaiveDateTime, NaiveTime, Utc};
use serde_json::json;
use sqlx::{PgPool, Postgres, Transaction};

const PENDING_ROUTINE_EXECUTION_STATE_ID: i32 = 1;

pub struct ExecutionWindow {
    pub start: NaiveDateTime,
    pub end: NaiveDateTime,
    pub has_next: bool,
    pub count: Option<i32>,
}

pub async fn get_routines(pool: &PgPool) -> Result<Vec<RoutineListItem>, sqlx::Error> {
    let mut routines = sqlx::query_as::<_, RoutineListItem>(
        "SELECT routine.*, schedule.next_scheduled_at, schedule.past_execution_count
         FROM routines routine
         CROSS JOIN LATERAL (
             SELECT min(scheduled_at) FILTER (WHERE scheduled_at >= NOW()) AS next_scheduled_at,
                    count(*) FILTER (WHERE window_end <= NOW()) AS past_execution_count
             FROM routine_executions WHERE routine_id = routine.id
         ) schedule
         ORDER BY routine.name, routine.id",
    )
    .fetch_all(pool)
    .await?;
    let entity_ids = routines
        .iter()
        .map(|item| item.routine.entity_id)
        .collect::<Vec<_>>();
    let comments = comment_repository::get_comments_for_entities(pool, &entity_ids).await?;
    for item in &mut routines {
        item.routine.comments = comments
            .iter()
            .filter(|comment| comment.entity_id == item.routine.entity_id)
            .cloned()
            .collect();
    }
    Ok(routines)
}

pub async fn save_routine(
    transaction: &mut Transaction<'_, Postgres>,
    existing: Option<&Routine>,
    routine: &CreateRoutineRequest,
    name: &str,
) -> Result<Option<i32>, sqlx::Error> {
    let (query, identity) = if let Some(existing) = existing {
        (
            "UPDATE routines SET name = $1, recurrence_rule = $2, start_at = $3, end_on = $4,
             max_occurrences = $5, estimated_duration_minutes = $6, flexible_period = $7,
             occurrences_per_period = $8, expiration_policy = $9
          WHERE id = $10 AND system_routine_type_key IS NOT DISTINCT FROM $11
          RETURNING id",
            existing.id,
        )
    } else {
        let entity_id = entity_repository::create_entity(transaction, EntityType::Routine).await?;
        ("INSERT INTO routines
            (name, recurrence_rule, start_at, end_on, max_occurrences, estimated_duration_minutes,
             flexible_period, occurrences_per_period, expiration_policy, entity_id, system_routine_type_key)
          VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11)
          ON CONFLICT (system_routine_type_key) DO NOTHING RETURNING id", entity_id)
    };
    sqlx::query_scalar(query)
        .bind(name)
        .bind(&routine.recurrence_rule)
        .bind(routine.start_at)
        .bind(routine.end_on)
        .bind(routine.max_occurrences)
        .bind(routine.estimated_duration_minutes)
        .bind(&routine.flexible_period)
        .bind(routine.occurrences_per_period)
        .bind(&routine.expiration_policy)
        .bind(identity)
        .bind(&routine.system_routine_type_key)
        .fetch_optional(&mut **transaction)
        .await
}

pub async fn lock_routine(
    transaction: &mut Transaction<'_, Postgres>,
    id: i32,
) -> Result<Option<Routine>, sqlx::Error> {
    sqlx::query_as("SELECT * FROM routines WHERE id = $1 FOR UPDATE")
        .bind(id)
        .fetch_optional(&mut **transaction)
        .await
}

pub async fn delete_routine(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let Some(routine) = lock_routine(&mut transaction, id).await? else {
        return Ok(false);
    };
    let task_ids: Vec<i32> = sqlx::query_scalar(
        "SELECT task.entity_id FROM systemtasks task
         JOIN routine_executions execution ON execution.id = task.routine_execution_id
         WHERE execution.routine_id = $1 FOR UPDATE OF task",
    )
    .bind(id)
    .fetch_all(&mut *transaction)
    .await?;
    sqlx::query("DELETE FROM systemtask_sessions WHERE systemtask_id = ANY($1)")
        .bind(&task_ids)
        .execute(&mut *transaction)
        .await?;
    sqlx::query(
        "DELETE FROM entities USING calendar_entries entry
                 WHERE entities.id = entry.entity_id AND entry.systemtask_id = ANY($1)",
    )
    .bind(&task_ids)
    .execute(&mut *transaction)
    .await?;
    sqlx::query("DELETE FROM entities WHERE id = ANY($1)")
        .bind(&task_ids)
        .execute(&mut *transaction)
        .await?;
    entity_repository::delete_entity(&mut *transaction, routine.entity_id, EntityType::Routine)
        .await?;
    transaction.commit().await?;
    Ok(true)
}

pub async fn delete_untouched_future_executions(
    transaction: &mut Transaction<'_, Postgres>,
    id: i32,
) -> Result<(), sqlx::Error> {
    sqlx::query(
        "WITH candidates AS (
             SELECT task.entity_id, execution.id
             FROM routine_executions execution
             JOIN systemtasks task ON task.routine_execution_id = execution.id
             JOIN entities entity ON entity.id = task.entity_id
             WHERE execution.routine_id = $1 AND execution.window_start > NOW()
               AND entity.version = 1
               AND NOT EXISTS (SELECT 1 FROM comments WHERE entity_id = task.entity_id)
               AND NOT EXISTS (SELECT 1 FROM entity_relations
                               WHERE task.entity_id IN (source_entity_id, target_entity_id))
               AND NOT EXISTS (SELECT 1 FROM context_entities WHERE entity_id = task.entity_id)
               AND NOT EXISTS (SELECT 1 FROM calendar_entries WHERE systemtask_id = task.entity_id)
               AND NOT EXISTS (SELECT 1 FROM systemtask_sessions WHERE systemtask_id = task.entity_id)
             FOR UPDATE OF task, entity
         ), removed AS (
             DELETE FROM entities USING candidates
             WHERE entities.id = candidates.entity_id RETURNING candidates.id AS execution_id
         )
         DELETE FROM routine_executions USING removed WHERE id = removed.execution_id",
    )
    .bind(id)
    .execute(&mut **transaction)
    .await?;
    Ok(())
}

pub async fn get_system_routine_types(
    pool: &PgPool,
) -> Result<Vec<SystemRoutineType>, sqlx::Error> {
    sqlx::query_as(
        "SELECT system_type.key, system_type.name, routine.id IS NOT NULL AS is_created
         FROM system_routine_types system_type
         LEFT JOIN routines routine ON routine.system_routine_type_key = system_type.key
         ORDER BY system_type.name, system_type.key",
    )
    .fetch_all(pool)
    .await
}

pub async fn get_system_routine_name(
    pool: &PgPool,
    key: &str,
) -> Result<Option<String>, sqlx::Error> {
    sqlx::query_scalar("SELECT name FROM system_routine_types WHERE key = $1")
        .bind(key)
        .fetch_optional(pool)
        .await
}

pub async fn get_active_routine_ids(pool: &PgPool) -> Result<Vec<i32>, sqlx::Error> {
    sqlx::query_scalar("SELECT id FROM routines WHERE is_active")
        .fetch_all(pool)
        .await
}

pub async fn create_execution_windows(
    transaction: &mut Transaction<'_, Postgres>,
    routine: &Routine,
    windows: &[ExecutionWindow],
) -> Result<usize, sqlx::Error> {
    if windows.is_empty() {
        return Ok(0);
    }
    let starts: Vec<_> = windows.iter().map(|window| window.start).collect();
    let ends: Vec<_> = windows.iter().map(|window| window.end).collect();
    let has_next: Vec<_> = windows.iter().map(|window| window.has_next).collect();
    let count = windows[0].count;
    let ids: Vec<i32> = sqlx::query_scalar(
        "WITH bounds AS (
             SELECT starts_at AT TIME ZONE 'Europe/Berlin' AS start_at,
                    ends_at AT TIME ZONE 'Europe/Berlin' AS end_at, has_next
             FROM unnest($2::timestamp[], $3::timestamp[], $4::boolean[])
                  AS input(starts_at, ends_at, has_next)
         ), candidate AS (
             SELECT CASE WHEN $5::integer IS NULL THEN start_at ELSE
                        GREATEST(start_at, (
                            SELECT max(window_end) FROM routine_executions
                            WHERE routine_id = $1 AND window_end <= NOW()
                        )) END AS start_at, end_at, has_next
             FROM bounds
             WHERE start_at < end_at
               AND (($5::integer IS NULL AND start_at >= NOW())
                    OR ($5::integer IS NOT NULL AND start_at <= NOW() AND end_at > NOW()
                        AND NOT EXISTS (
                            SELECT 1 FROM routine_executions
                            WHERE routine_id = $1 AND window_start <= NOW() AND window_end > NOW()
                        )))
         )
         INSERT INTO routine_executions
             (routine_id, window_start, window_end, slot, has_next_occurrence, scheduled_at)
         SELECT $1, start_at, end_at, slot, has_next, CASE WHEN slot = 0 THEN start_at END
         FROM candidate CROSS JOIN generate_series(
             CASE WHEN $5::integer IS NULL THEN 0 ELSE 1 END, COALESCE($5::integer, 0)
         ) AS slots(slot)
         ON CONFLICT (routine_id, window_start, slot) DO NOTHING
         RETURNING id",
    )
    .bind(routine.id)
    .bind(&starts)
    .bind(&ends)
    .bind(&has_next)
    .bind(count)
    .fetch_all(&mut **transaction)
    .await?;

    for id in &ids {
        let task_id = entity_repository::create_entity(transaction, EntityType::SystemTask).await?;
        sqlx::query(
            "INSERT INTO systemtasks
                 (entity_id, name, state_id, priority_id, estimated_effort_minutes, routine_execution_id)
             VALUES ($1, $2, 1, 2, $3, $4)",
        )
        .bind(task_id)
        .bind(&routine.name)
        .bind(routine.estimated_duration_minutes)
        .bind(id)
        .execute(&mut **transaction)
        .await?;
    }

    Ok(ids.len())
}

pub async fn expire_executions(
    transaction: &mut Transaction<'_, Postgres>,
    routine: &Routine,
) -> Result<(), sqlx::Error> {
    if routine.expiration_policy == "Never" {
        return Ok(());
    }

    let expired: Vec<(i32, i32)> = sqlx::query_as(
        "SELECT task.entity_id, task.state_id
         FROM systemtasks task JOIN routine_executions execution ON execution.id = task.routine_execution_id
         WHERE execution.routine_id = $1 AND task.state_id IN (1, 2)
           AND CASE WHEN $2::boolean THEN execution.window_end <= NOW()
                    ELSE (execution.has_next_occurrence AND execution.window_end <= NOW())
                         OR EXISTS (
                             SELECT 1 FROM routine_executions later
                             WHERE later.routine_id = execution.routine_id
                               AND later.window_start > execution.window_start
                               AND later.window_start <= NOW()
                         )
               END
         FOR NO KEY UPDATE OF task",
    )
    .bind(routine.id)
    .bind(routine.expiration_policy == "OnWindowEnd")
    .fetch_all(&mut **transaction)
    .await?;

    for (id, state) in expired {
        sqlx::query("UPDATE systemtasks SET state_id = $2 WHERE entity_id = $1")
            .bind(id)
            .bind(EXPIRED_SYSTEM_TASK_STATE_ID)
            .execute(&mut **transaction)
            .await?;
        entity_repository::create_field_version(
            transaction,
            id,
            EntityType::SystemTask,
            TaskField::StateId as i32,
            json!(state),
            json!(EXPIRED_SYSTEM_TASK_STATE_ID),
        )
        .await?;
    }
    Ok(())
}

pub async fn schedule_execution(
    pool: &PgPool,
    id: i32,
    scheduled_at: Option<DateTime<Utc>>,
) -> ApiResult<()> {
    let mut transaction = pool.begin().await?;
    let (task_id, valid, previous): (i32, bool, Option<DateTime<Utc>>) = sqlx::query_as(
        "SELECT task.entity_id, task.state_id IN (1, 2) AND execution.window_end > NOW()
             AND CASE WHEN $2::timestamptz IS NULL THEN execution.slot > 0
                      ELSE $2 >= GREATEST(execution.window_start, NOW()) AND $2 < execution.window_end
                           AND $2 + COALESCE(task.estimated_effort_minutes, 0) * INTERVAL '1 minute'
                               <= execution.window_end
                 END AS valid,
                execution.scheduled_at
         FROM routine_executions execution
         JOIN systemtasks task ON task.routine_execution_id = execution.id
         WHERE execution.id = $1 FOR UPDATE OF task, execution",
    )
    .bind(id)
    .bind(scheduled_at)
    .fetch_optional(&mut *transaction)
    .await?
    .ok_or(ApiError::NotFound)?;
    if previous == scheduled_at {
        return Ok(());
    }
    if !valid {
        return Err(ApiError::BadRequest);
    }
    sqlx::query("UPDATE routine_executions SET scheduled_at = $2 WHERE id = $1")
        .bind(id)
        .bind(scheduled_at)
        .execute(&mut *transaction)
        .await?;
    sqlx::query("UPDATE entities SET version = version + 1, updated_at = NOW() WHERE id = $1")
        .bind(task_id)
        .execute(&mut *transaction)
        .await?;
    transaction.commit().await?;
    Ok(())
}

#[derive(sqlx::FromRow)]
pub struct RoutineExecutionSource {
    pub id: i32,
    pub name: String,
    pub recurrence_rule_set: String,
    pub is_optional: bool,
    pub estimated_duration: Option<i32>,
    pub local_now: NaiveDateTime,
    pub has_future_execution: bool,
}

pub struct NewRoutineExecution {
    pub routine_id: i32,
    pub name: String,
    pub is_optional: bool,
    pub estimated_duration: Option<i32>,
    pub occurrence_on: NaiveDate,
    pub time: Option<NaiveTime>,
    pub until_utc: Option<DateTime<Utc>>,
}

pub async fn get_active_routine_execution_sources(
    pool: &PgPool,
) -> Result<Vec<RoutineExecutionSource>, sqlx::Error> {
    sqlx::query_as::<_, RoutineExecutionSource>(
        "SELECT r.id, st.name, r.recurrence_rule_set, r.is_optional,
                st.estimated_effort_minutes AS estimated_duration,
                clock.local_now,
                EXISTS (
                    SELECT 1
                    FROM systemtask_routine_executions execution
                    WHERE execution.routine_id = r.id
                      AND (
                          execution.scheduled_at > clock.now
                          OR (
                              execution.scheduled_at IS NULL
                              AND execution.occurrence_on > clock.local_now::date
                          )
                      )
                ) AS has_future_execution
         FROM systemtask_routines r
         JOIN systemtasks st ON st.entity_id = r.systemtask_id
         CROSS JOIN (
             SELECT NOW() AS now,
                    NOW() AT TIME ZONE 'Europe/Berlin' AS local_now
         ) clock
         WHERE r.is_active",
    )
    .fetch_all(pool)
    .await
}

pub async fn create_routine_executions(
    pool: &PgPool,
    executions: &[NewRoutineExecution],
) -> Result<usize, sqlx::Error> {
    if executions.is_empty() {
        return Ok(0);
    }

    let mut transaction = pool.begin().await?;
    let mut created = 0;
    for execution in executions {
        let result = sqlx::query(
            "WITH candidate AS (
             SELECT $1::INTEGER AS routine_id,
                    $2::TEXT AS name,
                    $3::BOOLEAN AS is_optional,
                    $4::INTEGER AS estimated_duration,
                    $5::DATE AS occurrence_on,
                    $6::TIME AS occurrence_time,
                    $7::TIMESTAMPTZ AS until_utc,
                    CASE
                        WHEN $6::TIME IS NULL
                            THEN $5::DATE::timestamp AT TIME ZONE 'Europe/Berlin'
                        ELSE ($5::DATE + $6::TIME)
                             AT TIME ZONE 'Europe/Berlin'
                    END AS start_at,
                    CASE
                        WHEN $6::TIME IS NULL THEN NULL
                        ELSE ($5::DATE + $6::TIME)
                             AT TIME ZONE 'Europe/Berlin'
                    END AS scheduled_at
         ),
         new_execution AS (
             INSERT INTO systemtask_routine_executions
                 (routine_id, state_id, is_optional, occurrence_on, scheduled_at)
             SELECT routine_id, $8, is_optional, occurrence_on, scheduled_at
             FROM candidate
             WHERE scheduled_at IS NULL
                OR until_utc::timestamptz IS NULL
                OR scheduled_at <= until_utc::timestamptz
             ON CONFLICT (routine_id, occurrence_on) DO NOTHING
             RETURNING id, routine_id, occurrence_on
         ),
         new_entity AS (
             INSERT INTO entities (type_id)
             SELECT $9::INTEGER FROM new_execution
             RETURNING id
         )
         INSERT INTO calendar_entries
             (entity_id, routine_execution_id, name, start_at, end_at, is_locked)
         SELECT new_entity.id,
                new_execution.id,
                candidate.name,
                candidate.start_at,
                CASE
                    WHEN candidate.estimated_duration IS NULL THEN NULL
                    ELSE candidate.start_at
                         + candidate.estimated_duration::integer * INTERVAL '1 minute'
                END,
                false
         FROM new_execution
         JOIN candidate USING (routine_id, occurrence_on)
         CROSS JOIN new_entity",
        )
        .bind(execution.routine_id)
        .bind(&execution.name)
        .bind(execution.is_optional)
        .bind(execution.estimated_duration)
        .bind(execution.occurrence_on)
        .bind(execution.time)
        .bind(execution.until_utc)
        .bind(PENDING_ROUTINE_EXECUTION_STATE_ID)
        .bind(EntityType::CalendarEntry as i32)
        .execute(&mut *transaction)
        .await?;
        created += result.rows_affected() as usize;
    }
    transaction.commit().await?;
    Ok(created)
}
