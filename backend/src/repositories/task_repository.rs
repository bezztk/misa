use crate::models::entity::{EntityRelationType, EntityType};
use crate::models::system_task::{
    COMPLETED_SYSTEM_TASK_STATE_ID, IN_PROGRESS_SYSTEM_TASK_STATE_ID, OPEN_SYSTEM_TASK_STATE_ID,
    TaskField, TaskFieldUpdate, TaskListItem, TaskRelation, TaskRelationTarget, TaskRelationType,
};
use crate::repositories::context_repository::ContextAssignmentUpdate;
use crate::repositories::{
    comment_repository, context_repository, entity_relation_repository, entity_repository,
    goal_repository,
};
use chrono::{DateTime, Utc};
use serde_json::json;
use sqlx::PgPool;
use std::collections::HashMap;

pub async fn get_tasks(pool: &PgPool) -> Result<Vec<TaskListItem>, sqlx::Error> {
    let mut tasks = sqlx::query_as::<_, TaskListItem>(
        "SELECT task.entity_id AS id, task.name, task.domain_node_id, node.name AS domain_node_name,
                task.state_id, task.priority_id, task.due_at,
                COALESCE(planning.total, 0)
                    + (execution.scheduled_at IS NOT NULL)::integer AS planning_count,
                task.estimated_effort_minutes, task.routine_execution_id, execution.routine_id,
                routine.system_routine_type_key AS routine_system_type_key,
                execution.window_start AS routine_window_start, execution.window_end AS routine_window_end,
                execution.scheduled_at AS routine_scheduled_at, execution.slot > 0 AS routine_can_unschedule,
                ARRAY(
                    SELECT context_id
                    FROM context_entities
                    WHERE entity_id = COALESCE(task.domain_node_id, task.entity_id)
                ) AS context_ids
         FROM systemtasks task
         LEFT JOIN domain_nodes node ON node.entity_id = task.domain_node_id
         LEFT JOIN routine_executions execution ON execution.id = task.routine_execution_id
         LEFT JOIN routines routine ON routine.id = execution.routine_id
         LEFT JOIN (
             SELECT systemtask_id AS task_id, COUNT(*) AS total
             FROM calendar_entries
             WHERE systemtask_id IS NOT NULL
             GROUP BY systemtask_id
         ) planning ON planning.task_id = task.entity_id
         ORDER BY task.entity_id DESC",
    )
    .fetch_all(pool)
    .await?;
    let entity_ids = tasks.iter().map(|task| task.id).collect::<Vec<_>>();
    let comments = comment_repository::get_comments_for_entities(pool, &entity_ids).await?;
    let mut relations = get_task_relations_for_tasks(pool, &entity_ids).await?;
    for task in &mut tasks {
        task.comments = comments
            .iter()
            .filter(|comment| comment.entity_id == task.id)
            .cloned()
            .collect();
        task.relations = relations.remove(&task.id).unwrap_or_default();
    }
    Ok(tasks)
}

pub async fn get_task_relations(pool: &PgPool, id: i32) -> Result<Vec<TaskRelation>, sqlx::Error> {
    let mut relations = get_task_relations_for_tasks(pool, &[id]).await?;
    Ok(relations.remove(&id).unwrap_or_default())
}

async fn get_task_relations_for_tasks(
    pool: &PgPool,
    task_ids: &[i32],
) -> Result<HashMap<i32, Vec<TaskRelation>>, sqlx::Error> {
    let rows = sqlx::query_as::<_, (i32, i32, i32, String, bool, EntityRelationType, bool)>(
        "SELECT task.entity_id, relation.id, other.id,
                COALESCE(other_task.name, NULLIF(BTRIM(person.display_name), ''),
                         NULLIF(BTRIM(CONCAT_WS(' ', NULLIF(BTRIM(person.first_name), ''),
                                                    NULLIF(BTRIM(person.last_name), ''))), ''),
                         'Unbenannte Person') AS target_name,
                person.entity_id IS NOT NULL AS is_person,
                relation.relation_type_id, relation.source_entity_id = task.entity_id AS outgoing
         FROM systemtasks task
         JOIN entity_relations relation
             ON task.entity_id IN (relation.source_entity_id, relation.target_entity_id)
         JOIN entities other ON other.id = CASE
             WHEN relation.source_entity_id = task.entity_id THEN relation.target_entity_id
             ELSE relation.source_entity_id
         END
         LEFT JOIN systemtasks other_task ON other_task.entity_id = other.id
         LEFT JOIN persons person ON person.entity_id = other.id AND relation.relation_type_id = $2
         WHERE task.entity_id = ANY($1) AND (other_task.entity_id IS NOT NULL OR person.entity_id IS NOT NULL)
         ORDER BY task.entity_id, target_name, other.id, relation.relation_type_id",
    )
    .bind(task_ids)
    .bind(EntityRelationType::RelatesTo as i32)
    .fetch_all(pool)
    .await?;

    let mut relations = HashMap::<_, Vec<_>>::new();
    for (task_id, id, target_id, target_name, is_person, relation_type, outgoing) in rows {
        let perspective = match (relation_type, outgoing) {
            (EntityRelationType::Contains, true) => TaskRelationType::Contains,
            (EntityRelationType::Contains, false) => TaskRelationType::PartOf,
            (EntityRelationType::DependsOn, true) => TaskRelationType::DependsOn,
            (EntityRelationType::DependsOn, false) => TaskRelationType::Blocks,
            (EntityRelationType::ShouldFollow, true) => TaskRelationType::ShouldFollow,
            (EntityRelationType::ShouldFollow, false) => TaskRelationType::ShouldPrecede,
            (EntityRelationType::RelatesTo, _) => TaskRelationType::RelatesTo,
        };
        relations.entry(task_id).or_default().push(TaskRelation {
            id,
            target_id,
            target_name,
            target_kind: if is_person {
                TaskRelationTarget::Person
            } else {
                TaskRelationTarget::Task
            },
            relation_type_id: perspective as i32,
        });
    }
    Ok(relations)
}

pub enum CreateTaskRelationResult {
    Created,
    NotFound,
    Duplicate,
}

pub async fn create_task_relation(
    pool: &PgPool,
    task_id: i32,
    source_id: i32,
    target_id: i32,
    target_kind: TaskRelationTarget,
    relation_type: EntityRelationType,
) -> Result<CreateTaskRelationResult, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let other_type = match target_kind {
        TaskRelationTarget::Task => EntityType::SystemTask,
        TaskRelationTarget::Person => EntityType::Person,
    };
    let entities = sqlx::query_scalar::<_, i32>(
        "SELECT id FROM entities
         WHERE id IN ($1, $2) AND type_id = CASE WHEN id = $3 THEN $4::integer ELSE $5 END
         ORDER BY id
         FOR KEY SHARE",
    )
    .bind(source_id)
    .bind(target_id)
    .bind(task_id)
    .bind(EntityType::SystemTask as i32)
    .bind(other_type as i32)
    .fetch_all(&mut *transaction)
    .await?;
    if entities.len() != 2 {
        return Ok(CreateTaskRelationResult::NotFound);
    }

    if relation_type == EntityRelationType::DependsOn {
        // Serialize adding prerequisites with starting the dependent task.
        sqlx::query("SELECT entity_id FROM systemtasks WHERE entity_id = $1 FOR NO KEY UPDATE")
            .bind(source_id)
            .execute(&mut *transaction)
            .await?;
    }

    let created =
        entity_relation_repository::link(&mut transaction, source_id, target_id, relation_type)
            .await?;
    transaction.commit().await?;
    Ok(if created {
        CreateTaskRelationResult::Created
    } else {
        CreateTaskRelationResult::Duplicate
    })
}

pub async fn delete_task_relation(
    pool: &PgPool,
    task_id: i32,
    relation_id: i32,
) -> Result<bool, sqlx::Error> {
    let result = sqlx::query(
        "DELETE FROM entity_relations relation
         USING systemtasks task, entities other
         WHERE relation.id = $2
           AND task.entity_id = $1
           AND task.entity_id IN (relation.source_entity_id, relation.target_entity_id)
           AND other.id = CASE
               WHEN relation.source_entity_id = task.entity_id THEN relation.target_entity_id
               ELSE relation.source_entity_id
           END
           AND (other.type_id = $3 OR (other.type_id = $4 AND relation.relation_type_id = $5))",
    )
    .bind(task_id)
    .bind(relation_id)
    .bind(EntityType::SystemTask as i32)
    .bind(EntityType::Person as i32)
    .bind(EntityRelationType::RelatesTo as i32)
    .execute(pool)
    .await?;
    Ok(result.rows_affected() > 0)
}

pub async fn create_task(
    pool: &PgPool,
    name: &str,
    context_ids: &[i32],
    priority_id: i32,
    domain_node_id: Option<i32>,
    due_at: Option<DateTime<Utc>>,
) -> Result<i32, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let entity_id =
        entity_repository::create_entity(&mut transaction, EntityType::SystemTask).await?;
    sqlx::query(
        "INSERT INTO systemtasks
            (entity_id, name, state_id, priority_id, domain_node_id, due_at)
         VALUES ($1, $2, $3, $4, $5, $6)",
    )
    .bind(entity_id)
    .bind(name)
    .bind(OPEN_SYSTEM_TASK_STATE_ID)
    .bind(priority_id)
    .bind(domain_node_id)
    .bind(due_at)
    .execute(&mut *transaction)
    .await?;
    if domain_node_id.is_none() {
        context_repository::set_entity_contexts(&mut transaction, entity_id, context_ids).await?;
    }
    transaction.commit().await?;
    Ok(entity_id)
}

pub async fn update_task_contexts(
    pool: &PgPool,
    id: i32,
    context_ids: &[i32],
    goal_id: Option<i32>,
) -> Result<ContextAssignmentUpdate, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let task = sqlx::query_scalar::<_, Option<i32>>(
        "SELECT domain_node_id FROM systemtasks
         WHERE entity_id = $1
         FOR UPDATE",
    )
    .bind(id)
    .fetch_optional(&mut *transaction)
    .await?;
    let Some(node_id) = task else {
        return Ok(ContextAssignmentUpdate::NotFound);
    };
    if node_id.is_none() {
        context_repository::set_entity_contexts(&mut transaction, id, context_ids).await?;
    }
    let context_owner_id = node_id.unwrap_or(id);
    if !goal_repository::set_entity_goal(&mut transaction, id, context_owner_id, goal_id).await? {
        return Ok(ContextAssignmentUpdate::InvalidGoal);
    }
    transaction.commit().await?;
    Ok(ContextAssignmentUpdate::Updated)
}

pub enum TaskFieldUpdateResult {
    Updated,
    NotFound,
    Blocked,
}

pub async fn update_task_field(
    pool: &PgPool,
    id: i32,
    update: TaskFieldUpdate,
) -> Result<TaskFieldUpdateResult, sqlx::Error> {
    let mut transaction = pool.begin().await?;

    let (field, old_value, new_value) = match update {
        TaskFieldUpdate::Name(value) => {
            let Some(old_value) = sqlx::query_scalar::<_, String>(
                "SELECT name FROM systemtasks WHERE entity_id = $1 FOR UPDATE",
            )
            .bind(id)
            .fetch_optional(&mut *transaction)
            .await?
            else {
                return Ok(TaskFieldUpdateResult::NotFound);
            };
            if old_value == value {
                return Ok(TaskFieldUpdateResult::Updated);
            }
            sqlx::query("UPDATE systemtasks SET name = $2 WHERE entity_id = $1")
                .bind(id)
                .bind(&value)
                .execute(&mut *transaction)
                .await?;
            (TaskField::Name, json!(old_value), json!(value))
        }
        TaskFieldUpdate::StateId(value) => {
            let Some(old_value) = sqlx::query_scalar::<_, i32>(
                "SELECT state_id FROM systemtasks WHERE entity_id = $1 FOR NO KEY UPDATE",
            )
            .bind(id)
            .fetch_optional(&mut *transaction)
            .await?
            else {
                return Ok(TaskFieldUpdateResult::NotFound);
            };
            if old_value == value {
                return Ok(TaskFieldUpdateResult::Updated);
            }
            if value == IN_PROGRESS_SYSTEM_TASK_STATE_ID
                || (value == COMPLETED_SYSTEM_TASK_STATE_ID
                    && old_value != IN_PROGRESS_SYSTEM_TASK_STATE_ID)
            {
                let blocked = sqlx::query_scalar::<_, bool>(
                    "SELECT EXISTS (
                         SELECT 1 FROM entity_relations relation
                         JOIN systemtasks prerequisite ON prerequisite.entity_id = relation.target_entity_id
                         WHERE relation.source_entity_id = $1
                           AND relation.relation_type_id = $2
                           AND prerequisite.state_id <> $3
                     )",
                )
                .bind(id)
                .bind(EntityRelationType::DependsOn as i32)
                .bind(COMPLETED_SYSTEM_TASK_STATE_ID)
                .fetch_one(&mut *transaction)
                .await?;
                if blocked {
                    return Ok(TaskFieldUpdateResult::Blocked);
                }
            }
            sqlx::query("UPDATE systemtasks SET state_id = $2 WHERE entity_id = $1")
                .bind(id)
                .bind(value)
                .execute(&mut *transaction)
                .await?;
            (TaskField::StateId, json!(old_value), json!(value))
        }
        TaskFieldUpdate::PriorityId(value) => {
            let Some(old_value) = sqlx::query_scalar::<_, i32>(
                "SELECT priority_id FROM systemtasks WHERE entity_id = $1 FOR UPDATE",
            )
            .bind(id)
            .fetch_optional(&mut *transaction)
            .await?
            else {
                return Ok(TaskFieldUpdateResult::NotFound);
            };
            if old_value == value {
                return Ok(TaskFieldUpdateResult::Updated);
            }
            sqlx::query("UPDATE systemtasks SET priority_id = $2 WHERE entity_id = $1")
                .bind(id)
                .bind(value)
                .execute(&mut *transaction)
                .await?;
            (TaskField::PriorityId, json!(old_value), json!(value))
        }
        TaskFieldUpdate::DueAt(value) => {
            let Some(old_value) = sqlx::query_scalar::<_, Option<DateTime<Utc>>>(
                "SELECT due_at FROM systemtasks WHERE entity_id = $1 FOR UPDATE",
            )
            .bind(id)
            .fetch_optional(&mut *transaction)
            .await?
            else {
                return Ok(TaskFieldUpdateResult::NotFound);
            };
            if old_value == value {
                return Ok(TaskFieldUpdateResult::Updated);
            }
            sqlx::query("UPDATE systemtasks SET due_at = $2 WHERE entity_id = $1")
                .bind(id)
                .bind(value)
                .execute(&mut *transaction)
                .await?;
            (TaskField::DueAt, json!(old_value), json!(value))
        }
    };

    entity_repository::create_field_version(
        &mut transaction,
        id,
        EntityType::SystemTask,
        field as i32,
        old_value,
        new_value,
    )
    .await?;
    transaction.commit().await?;

    Ok(TaskFieldUpdateResult::Updated)
}

pub async fn delete_task(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let mut transaction = pool.begin().await?;

    let deletable: Option<bool> = sqlx::query_scalar(
        "SELECT routine_execution_id IS NULL FROM systemtasks WHERE entity_id = $1 FOR UPDATE",
    )
    .bind(id)
    .fetch_optional(&mut *transaction)
    .await?;
    if deletable != Some(true) {
        return Ok(false);
    }

    sqlx::query(
        "DELETE FROM systemtask_sessions
         WHERE systemtask_id = $1
            OR routine_execution_id IN (
                SELECT execution.id
                FROM systemtask_routine_executions execution
                JOIN systemtask_routines routine ON routine.id = execution.routine_id
                WHERE routine.systemtask_id = $1
            )",
    )
    .bind(id)
    .execute(&mut *transaction)
    .await?;
    sqlx::query(
        "DELETE FROM entities
         WHERE id IN (
             SELECT entry.entity_id
             FROM calendar_entries entry
             WHERE entry.systemtask_id = $1
                OR entry.routine_execution_id IN (
                    SELECT execution.id
                    FROM systemtask_routine_executions execution
                    JOIN systemtask_routines routine ON routine.id = execution.routine_id
                    WHERE routine.systemtask_id = $1
                )
         )",
    )
    .bind(id)
    .execute(&mut *transaction)
    .await?;
    let result = sqlx::query("DELETE FROM entities WHERE id = $1")
        .bind(id)
        .execute(&mut *transaction)
        .await?;

    transaction.commit().await?;

    Ok(result.rows_affected() > 0)
}
