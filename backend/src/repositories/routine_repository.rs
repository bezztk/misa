use crate::models::entity::EntityType;
use crate::models::routine::{Routine, SaveRoutineRequest, SystemRoutineType};
use crate::repositories::entity_repository;
use chrono::{DateTime, NaiveDate, NaiveDateTime, NaiveTime, Utc};
use serde_json::Value;
use sqlx::{PgPool, Postgres, Transaction};

const PENDING_ROUTINE_EXECUTION_STATE_ID: i32 = 1;

#[derive(sqlx::FromRow)]
pub struct RoutineSchedule {
    pub entity_id: i32,
    pub recurrence_rule: String,
    pub start_at: NaiveDateTime,
    pub end_on: Option<NaiveDate>,
    pub max_occurrences: Option<i32>,
    pub today: NaiveDate,
}

pub async fn get_routines(pool: &PgPool) -> Result<Vec<Routine>, sqlx::Error> {
    sqlx::query_as(
        "SELECT id, entity_id, name, system_routine_type_key, recurrence_rule, start_at, end_on,
                max_occurrences, estimated_duration_minutes, is_active
         FROM routines ORDER BY name, id",
    )
    .fetch_all(pool)
    .await
}

pub async fn create_routine(
    pool: &PgPool,
    routine: &SaveRoutineRequest,
    name: &str,
) -> Result<Option<i32>, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let entity_id = entity_repository::create_entity(&mut transaction, EntityType::Routine).await?;
    let routine: Option<Routine> = sqlx::query_as(
        "INSERT INTO routines
            (name, recurrence_rule, start_at, end_on, max_occurrences, estimated_duration_minutes,
             system_routine_type_key, entity_id)
         VALUES ($1, $2, $3, $4, $5, $6, $7, $8)
         ON CONFLICT (system_routine_type_key) DO NOTHING
         RETURNING id, entity_id, name, system_routine_type_key, recurrence_rule, start_at, end_on,
                   max_occurrences, estimated_duration_minutes, is_active",
    )
    .bind(name)
    .bind(&routine.recurrence_rule)
    .bind(routine.start_at)
    .bind(routine.end_on)
    .bind(routine.max_occurrences)
    .bind(routine.estimated_duration_minutes)
    .bind(routine.system_routine_type_key.as_deref())
    .bind(entity_id)
    .fetch_optional(&mut *transaction)
    .await?;
    let Some(routine) = routine else {
        return Ok(None);
    };
    let initial_fields = routine
        .field_values()
        .into_iter()
        .filter(|(_, value)| !value.is_null())
        .map(|(field, value)| (field, Value::Null, value))
        .collect();
    entity_repository::create_field_version_group(
        &mut transaction,
        routine.entity_id,
        EntityType::Routine,
        initial_fields,
    )
    .await?;
    transaction.commit().await?;
    Ok(Some(routine.id))
}

pub async fn lock_routine(
    transaction: &mut Transaction<'_, Postgres>,
    id: i32,
) -> Result<Option<Routine>, sqlx::Error> {
    sqlx::query_as(
        "SELECT id, entity_id, name, system_routine_type_key, recurrence_rule, start_at, end_on,
                max_occurrences, estimated_duration_minutes, is_active
         FROM routines WHERE id = $1 FOR UPDATE",
    )
    .bind(id)
    .fetch_optional(&mut **transaction)
    .await
}

pub async fn update_routine(
    transaction: &mut Transaction<'_, Postgres>,
    routine: &Routine,
) -> Result<(), sqlx::Error> {
    sqlx::query(
        "UPDATE routines
         SET name = $2,
             recurrence_rule = $3, start_at = $4, end_on = $5,
             max_occurrences = $6, estimated_duration_minutes = $7
         WHERE id = $1",
    )
    .bind(routine.id)
    .bind(&routine.name)
    .bind(&routine.recurrence_rule)
    .bind(routine.start_at)
    .bind(routine.end_on)
    .bind(routine.max_occurrences)
    .bind(routine.estimated_duration_minutes)
    .execute(&mut **transaction)
    .await?;
    Ok(())
}

pub async fn delete_routine(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let entity_id: Option<i32> =
        sqlx::query_scalar("SELECT entity_id FROM routines WHERE id = $1 FOR UPDATE")
            .bind(id)
            .fetch_optional(&mut *transaction)
            .await?;
    let Some(entity_id) = entity_id else {
        return Ok(false);
    };

    delete_execution_calendar_entities(&mut transaction, id, false).await?;
    sqlx::query("DELETE FROM routines WHERE id = $1")
        .bind(id)
        .execute(&mut *transaction)
        .await?;
    sqlx::query("DELETE FROM entities WHERE id = $1")
        .bind(entity_id)
        .execute(&mut *transaction)
        .await?;
    transaction.commit().await?;
    Ok(true)
}

pub async fn delete_future_executions(
    transaction: &mut Transaction<'_, Postgres>,
    id: i32,
) -> Result<(), sqlx::Error> {
    delete_execution_calendar_entities(transaction, id, true).await?;
    sqlx::query("DELETE FROM routine_executions WHERE routine_id = $1 AND scheduled_at >= NOW()")
        .bind(id)
        .execute(&mut **transaction)
        .await?;
    Ok(())
}

async fn delete_execution_calendar_entities(
    transaction: &mut Transaction<'_, Postgres>,
    id: i32,
    future_only: bool,
) -> Result<(), sqlx::Error> {
    sqlx::query(
        "DELETE FROM entities
         USING calendar_entries entry, routine_executions execution
         WHERE execution.routine_id = $1 AND (NOT $2 OR execution.scheduled_at >= NOW())
           AND entry.standalone_routine_execution_id = execution.id AND entities.id = entry.entity_id",
    )
    .bind(id)
    .bind(future_only)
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

pub async fn lock_active_routine_schedule(
    transaction: &mut Transaction<'_, Postgres>,
    id: i32,
) -> Result<Option<RoutineSchedule>, sqlx::Error> {
    sqlx::query_as(
        "SELECT entity_id, recurrence_rule, start_at, end_on, max_occurrences,
                (NOW() AT TIME ZONE 'Europe/Berlin')::date AS today
         FROM routines WHERE id = $1 AND is_active FOR UPDATE",
    )
    .bind(id)
    .fetch_optional(&mut **transaction)
    .await
}

pub async fn create_scheduled_executions(
    transaction: &mut Transaction<'_, Postgres>,
    routine_id: i32,
    schedule: &RoutineSchedule,
    starts: &[NaiveDateTime],
) -> Result<usize, sqlx::Error> {
    let missing: Vec<DateTime<Utc>> = sqlx::query_scalar(
        "SELECT start_at AT TIME ZONE 'Europe/Berlin'
         FROM unnest($1::timestamp[]) AS candidate(start_at)
         WHERE start_at AT TIME ZONE 'Europe/Berlin' >= NOW()
         EXCEPT
         SELECT scheduled_at FROM routine_executions WHERE routine_id = $2
         ORDER BY 1",
    )
    .bind(starts)
    .bind(routine_id)
    .fetch_all(&mut **transaction)
    .await?;
    if missing.is_empty() {
        return Ok(0);
    }
    let version_group_id: i32 = sqlx::query_scalar(
        "SELECT version_group_id FROM entity_field_versions
         WHERE entity_id = $1 ORDER BY version DESC LIMIT 1",
    )
    .bind(schedule.entity_id)
    .fetch_one(&mut **transaction)
    .await?;

    let mut created = 0;
    for scheduled_at in missing {
        let result = sqlx::query(
            "WITH new_execution AS (
                 INSERT INTO routine_executions (routine_id, scheduled_at, routine_entity_id, version_group_id)
                 VALUES ($1, $2, $4, $5)
                 ON CONFLICT (routine_id, scheduled_at) DO NOTHING
                 RETURNING id, routine_id, scheduled_at
             ), new_entity AS (
                 INSERT INTO entities (type_id)
                 SELECT $3 FROM new_execution
                 RETURNING id
             )
             INSERT INTO calendar_entries
                 (entity_id, standalone_routine_execution_id, name, start_at, end_at, is_locked)
             SELECT new_entity.id, new_execution.id, routine.name, new_execution.scheduled_at,
                    new_execution.scheduled_at + routine.estimated_duration_minutes * INTERVAL '1 minute',
                    false
             FROM new_execution
             JOIN routines routine ON routine.id = new_execution.routine_id
             CROSS JOIN new_entity",
        )
        .bind(routine_id)
        .bind(scheduled_at)
        .bind(EntityType::CalendarEntry as i32)
        .bind(schedule.entity_id)
        .bind(version_group_id)
        .execute(&mut **transaction)
        .await?;
        created += result.rows_affected() as usize;
    }
    Ok(created)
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
