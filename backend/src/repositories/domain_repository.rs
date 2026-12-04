use crate::models::domain::{
    Domain, DomainNode, DomainNodeField, DomainNodeFieldUpdate, PursuitField, PursuitGoals,
};
use crate::models::entity::EntityType;
use crate::repositories::context_repository::ContextAssignmentUpdate;
use crate::repositories::{
    comment_repository, context_repository, entity_repository, goal_repository,
};
use serde_json::json;
use sqlx::PgPool;

pub async fn get_domains(pool: &PgPool) -> Result<Vec<Domain>, sqlx::Error> {
    sqlx::query_as::<_, Domain>("SELECT id, name, color, icon FROM domains ORDER BY id")
        .fetch_all(pool)
        .await
}

pub async fn update_domain(
    pool: &PgPool,
    id: i32,
    color: Option<&str>,
    icon: Option<&[u8]>,
) -> Result<Option<Domain>, sqlx::Error> {
    sqlx::query_as::<_, Domain>(
        "UPDATE domains
         SET color = $2, icon = $3
         WHERE id = $1
         RETURNING id, name, color, icon",
    )
    .bind(id)
    .bind(color)
    .bind(icon)
    .fetch_optional(pool)
    .await
}

pub async fn get_domain_nodes(pool: &PgPool) -> Result<Vec<DomainNode>, sqlx::Error> {
    let mut nodes = sqlx::query_as::<_, DomainNode>(
        "WITH flashcard_counts AS (
             SELECT domain_node_id, COUNT(*) AS count
             FROM flashcards
             GROUP BY domain_node_id
         ),
         task_counts AS (
             SELECT domain_node_id, COUNT(*) AS count
             FROM systemtasks
             WHERE domain_node_id IS NOT NULL
             GROUP BY domain_node_id
         )
         SELECT dn.entity_id AS id, dn.domain_id, dn.parent_id, dn.knowledge_level_id, dn.name,
                dn.is_system_value, dn.last_reviewed_at, link.context_id,
                d.domain_node_id IS NOT NULL AS has_document,
                COALESCE(fc.count, 0) AS flashcard_count,
                COALESCE(tc.count, 0) AS task_count,
                d.completeness_level_id, d.flashcard_status_id,
                d.verification_status_id, d.verification_level_id,
                dn.pursuit_knowledge_level_id, dn.pursuit_completeness_level_id,
                dn.pursuit_flashcard_status_id, dn.pursuit_verification_status_id,
                dn.pursuit_verification_level_id
         FROM domain_nodes dn
         LEFT JOIN context_entities link ON link.entity_id = dn.entity_id
         LEFT JOIN documents d ON d.domain_node_id = dn.entity_id
         LEFT JOIN flashcard_counts fc ON fc.domain_node_id = dn.entity_id
         LEFT JOIN task_counts tc ON tc.domain_node_id = dn.entity_id
         ORDER BY dn.domain_id, dn.entity_id",
    )
    .fetch_all(pool)
    .await?;
    let entity_ids = nodes.iter().map(|node| node.id).collect::<Vec<_>>();
    let comments = comment_repository::get_comments_for_entities(pool, &entity_ids).await?;
    for node in &mut nodes {
        node.comments = comments
            .iter()
            .filter(|comment| comment.entity_id == node.id)
            .cloned()
            .collect();
    }
    Ok(nodes)
}

pub async fn create_domain_node(
    pool: &PgPool,
    parent_id: i32,
    name: &str,
) -> Result<Option<DomainNode>, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let domain_id =
        sqlx::query_scalar::<_, i32>("SELECT domain_id FROM domain_nodes WHERE entity_id = $1")
            .bind(parent_id)
            .fetch_optional(&mut *transaction)
            .await?;
    let Some(domain_id) = domain_id else {
        return Ok(None);
    };
    let entity_id =
        entity_repository::create_entity(&mut transaction, EntityType::DomainNode).await?;
    let node = sqlx::query_as::<_, DomainNode>(
        "INSERT INTO domain_nodes (entity_id, domain_id, parent_id, name, is_system_value)
         VALUES ($1, $2, $3, $4, FALSE)
         RETURNING entity_id AS id, domain_id, parent_id, knowledge_level_id, name, is_system_value,
                   last_reviewed_at, FALSE AS has_document, 0::BIGINT AS flashcard_count,
                   0::BIGINT AS task_count,
                   NULL::INTEGER AS context_id,
                   NULL::INTEGER AS completeness_level_id,
                   NULL::INTEGER AS flashcard_status_id,
                   NULL::INTEGER AS verification_status_id,
                   NULL::INTEGER AS verification_level_id,
                   pursuit_knowledge_level_id, pursuit_completeness_level_id,
                   pursuit_flashcard_status_id, pursuit_verification_status_id,
                   pursuit_verification_level_id",
    )
    .bind(entity_id)
    .bind(domain_id)
    .bind(parent_id)
    .bind(name)
    .fetch_one(&mut *transaction)
    .await?;
    transaction.commit().await?;
    Ok(Some(node))
}

pub async fn create_root_domain_node(
    pool: &PgPool,
    domain_id: i32,
    name: &str,
) -> Result<Option<DomainNode>, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let domain_exists =
        sqlx::query_scalar::<_, bool>("SELECT EXISTS (SELECT 1 FROM domains WHERE id = $1)")
            .bind(domain_id)
            .fetch_one(&mut *transaction)
            .await?;
    if !domain_exists {
        return Ok(None);
    }
    let entity_id =
        entity_repository::create_entity(&mut transaction, EntityType::DomainNode).await?;
    let node = sqlx::query_as::<_, DomainNode>(
        "INSERT INTO domain_nodes (entity_id, domain_id, parent_id, name, is_system_value)
         VALUES ($1, $2, NULL, $3, FALSE)
         RETURNING entity_id AS id, domain_id, parent_id, knowledge_level_id, name, is_system_value,
                   last_reviewed_at, FALSE AS has_document, 0::BIGINT AS flashcard_count,
                   0::BIGINT AS task_count,
                   NULL::INTEGER AS context_id,
                   NULL::INTEGER AS completeness_level_id,
                   NULL::INTEGER AS flashcard_status_id,
                   NULL::INTEGER AS verification_status_id,
                   NULL::INTEGER AS verification_level_id,
                   pursuit_knowledge_level_id, pursuit_completeness_level_id,
                   pursuit_flashcard_status_id, pursuit_verification_status_id,
                   pursuit_verification_level_id",
    )
    .bind(entity_id)
    .bind(domain_id)
    .bind(name)
    .fetch_one(&mut *transaction)
    .await?;
    transaction.commit().await?;
    Ok(Some(node))
}

pub async fn update_domain_node_context(
    pool: &PgPool,
    id: i32,
    context_id: Option<i32>,
    goal_id: Option<i32>,
) -> Result<ContextAssignmentUpdate, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let node = sqlx::query_scalar::<_, i32>(
        "SELECT entity.id FROM entities entity
         JOIN domain_nodes node ON node.entity_id = entity.id
         WHERE entity.id = $1 FOR UPDATE OF entity",
    )
    .bind(id)
    .fetch_optional(&mut *transaction)
    .await?;
    if node.is_none() {
        return Ok(ContextAssignmentUpdate::NotFound);
    }

    context_repository::set_entity_contexts(&mut transaction, id, context_id.as_slice()).await?;
    if !goal_repository::set_entity_goal(&mut transaction, id, id, goal_id).await? {
        return Ok(ContextAssignmentUpdate::InvalidGoal);
    }
    goal_repository::remove_mismatched_task_goals(&mut transaction, id, context_id).await?;
    transaction.commit().await?;
    Ok(ContextAssignmentUpdate::Updated)
}

pub async fn delete_domain_node(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    sqlx::query(
        "WITH RECURSIVE node_tree (entity_id) AS (
             SELECT entity_id FROM domain_nodes WHERE entity_id = $1
             UNION ALL
             SELECT node.entity_id
             FROM domain_nodes node
             JOIN node_tree parent ON parent.entity_id = node.parent_id
         ),
         task_entities (entity_id) AS (
             SELECT task.entity_id
             FROM systemtasks task
             JOIN node_tree node ON node.entity_id = task.domain_node_id
         )
         DELETE FROM systemtask_sessions
         WHERE systemtask_id IN (SELECT entity_id FROM task_entities)
            OR routine_execution_id IN (
                SELECT execution.id
                FROM systemtask_routine_executions execution
                JOIN systemtask_routines routine ON routine.id = execution.routine_id
                WHERE routine.systemtask_id IN (SELECT entity_id FROM task_entities)
            )",
    )
    .bind(id)
    .execute(&mut *transaction)
    .await?;

    let result = sqlx::query(
        "WITH RECURSIVE node_tree (entity_id) AS (
             SELECT entity_id FROM domain_nodes WHERE entity_id = $1
             UNION ALL
             SELECT node.entity_id
             FROM domain_nodes node
             JOIN node_tree parent ON parent.entity_id = node.parent_id
         ),
         task_entities (entity_id) AS (
             SELECT task.entity_id
             FROM systemtasks task
             JOIN node_tree node ON node.entity_id = task.domain_node_id
         ),
         related_entities (entity_id) AS (
             SELECT entity_id FROM node_tree
             UNION
             SELECT flashcard.entity_id
             FROM flashcards flashcard
             JOIN node_tree node ON node.entity_id = flashcard.domain_node_id
             UNION
             SELECT entity_id FROM task_entities
             UNION
             SELECT entry.entity_id
             FROM calendar_entries entry
             WHERE entry.systemtask_id IN (SELECT entity_id FROM task_entities)
                OR entry.routine_execution_id IN (
                    SELECT execution.id
                    FROM systemtask_routine_executions execution
                    JOIN systemtask_routines routine ON routine.id = execution.routine_id
                    WHERE routine.systemtask_id IN (SELECT entity_id FROM task_entities)
                )
         )
         DELETE FROM entities
         WHERE id IN (SELECT entity_id FROM related_entities)",
    )
    .bind(id)
    .execute(&mut *transaction)
    .await?;

    transaction.commit().await?;

    Ok(result.rows_affected() > 0)
}

pub async fn update_domain_node_field(
    pool: &PgPool,
    id: i32,
    update: DomainNodeFieldUpdate,
) -> Result<bool, sqlx::Error> {
    let mut transaction = pool.begin().await?;

    let (field, old_value, new_value) = match update {
        DomainNodeFieldUpdate::Name(value) => {
            let Some(old_value) = sqlx::query_scalar::<_, String>(
                "SELECT name FROM domain_nodes WHERE entity_id = $1 FOR UPDATE",
            )
            .bind(id)
            .fetch_optional(&mut *transaction)
            .await?
            else {
                return Ok(false);
            };
            if old_value == value {
                return Ok(true);
            }
            sqlx::query("UPDATE domain_nodes SET name = $2 WHERE entity_id = $1")
                .bind(id)
                .bind(&value)
                .execute(&mut *transaction)
                .await?;
            (DomainNodeField::Name, json!(old_value), json!(value))
        }
        DomainNodeFieldUpdate::KnowledgeLevelId(value) => {
            let Some(old_value) = sqlx::query_scalar::<_, Option<i32>>(
                "SELECT knowledge_level_id FROM domain_nodes WHERE entity_id = $1 FOR UPDATE",
            )
            .bind(id)
            .fetch_optional(&mut *transaction)
            .await?
            else {
                return Ok(false);
            };
            if old_value == value {
                return Ok(true);
            }
            sqlx::query("UPDATE domain_nodes SET knowledge_level_id = $2 WHERE entity_id = $1")
                .bind(id)
                .bind(value)
                .execute(&mut *transaction)
                .await?;
            (
                DomainNodeField::KnowledgeLevelId,
                json!(old_value),
                json!(value),
            )
        }
        DomainNodeFieldUpdate::CompletenessLevelId(value) => {
            let Some(old_value) = sqlx::query_scalar::<_, Option<i32>>(
                "SELECT completeness_level_id FROM documents WHERE domain_node_id = $1 FOR UPDATE",
            )
            .bind(id)
            .fetch_optional(&mut *transaction)
            .await?
            else {
                return Ok(false);
            };
            if old_value == value {
                return Ok(true);
            }
            sqlx::query(
                "UPDATE documents SET completeness_level_id = $2 WHERE domain_node_id = $1",
            )
            .bind(id)
            .bind(value)
            .execute(&mut *transaction)
            .await?;
            (
                DomainNodeField::CompletenessLevelId,
                json!(old_value),
                json!(value),
            )
        }
        DomainNodeFieldUpdate::FlashcardStatusId(value) => {
            let Some(old_value) = sqlx::query_scalar::<_, Option<i32>>(
                "SELECT flashcard_status_id FROM documents WHERE domain_node_id = $1 FOR UPDATE",
            )
            .bind(id)
            .fetch_optional(&mut *transaction)
            .await?
            else {
                return Ok(false);
            };
            if old_value == value {
                return Ok(true);
            }
            sqlx::query("UPDATE documents SET flashcard_status_id = $2 WHERE domain_node_id = $1")
                .bind(id)
                .bind(value)
                .execute(&mut *transaction)
                .await?;
            (
                DomainNodeField::FlashcardStatusId,
                json!(old_value),
                json!(value),
            )
        }
        DomainNodeFieldUpdate::VerificationStatusId(value) => {
            let Some(old_value) = sqlx::query_scalar::<_, Option<i32>>(
                "SELECT verification_status_id FROM documents WHERE domain_node_id = $1 FOR UPDATE",
            )
            .bind(id)
            .fetch_optional(&mut *transaction)
            .await?
            else {
                return Ok(false);
            };
            if old_value == value {
                return Ok(true);
            }
            sqlx::query(
                "UPDATE documents SET verification_status_id = $2 WHERE domain_node_id = $1",
            )
            .bind(id)
            .bind(value)
            .execute(&mut *transaction)
            .await?;
            (
                DomainNodeField::VerificationStatusId,
                json!(old_value),
                json!(value),
            )
        }
        DomainNodeFieldUpdate::VerificationLevelId(value) => {
            let Some(old_value) = sqlx::query_scalar::<_, Option<i32>>(
                "SELECT verification_level_id FROM documents WHERE domain_node_id = $1 FOR UPDATE",
            )
            .bind(id)
            .fetch_optional(&mut *transaction)
            .await?
            else {
                return Ok(false);
            };
            if old_value == value {
                return Ok(true);
            }
            sqlx::query(
                "UPDATE documents SET verification_level_id = $2 WHERE domain_node_id = $1",
            )
            .bind(id)
            .bind(value)
            .execute(&mut *transaction)
            .await?;
            (
                DomainNodeField::VerificationLevelId,
                json!(old_value),
                json!(value),
            )
        }
    };

    entity_repository::create_field_version(
        &mut transaction,
        id,
        EntityType::DomainNode,
        field as i32,
        old_value,
        new_value,
    )
    .await?;
    transaction.commit().await?;

    Ok(true)
}

pub async fn update_pursuit(
    pool: &PgPool,
    id: i32,
    goals: &PursuitGoals,
) -> Result<bool, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let Some(previous) = sqlx::query_as::<_, PursuitGoals>(
        "SELECT pursuit_knowledge_level_id, pursuit_completeness_level_id,
                pursuit_flashcard_status_id, pursuit_verification_status_id,
                pursuit_verification_level_id
         FROM domain_nodes WHERE entity_id = $1 FOR UPDATE",
    )
    .bind(id)
    .fetch_optional(&mut *transaction)
    .await?
    else {
        return Ok(false);
    };
    if previous == *goals {
        return Ok(true);
    }

    sqlx::query(
        "UPDATE domain_nodes
         SET pursuit_knowledge_level_id = $2, pursuit_completeness_level_id = $3,
             pursuit_flashcard_status_id = $4, pursuit_verification_status_id = $5,
             pursuit_verification_level_id = $6
         WHERE entity_id = $1",
    )
    .bind(id)
    .bind(goals.knowledge_level_id)
    .bind(goals.completeness_level_id)
    .bind(goals.flashcard_status_id)
    .bind(goals.verification_status_id)
    .bind(goals.verification_level_id)
    .execute(&mut *transaction)
    .await?;

    for (field, old, new) in [
        (
            PursuitField::KnowledgeLevel,
            previous.knowledge_level_id,
            goals.knowledge_level_id,
        ),
        (
            PursuitField::CompletenessLevel,
            previous.completeness_level_id,
            goals.completeness_level_id,
        ),
        (
            PursuitField::FlashcardStatus,
            previous.flashcard_status_id,
            goals.flashcard_status_id,
        ),
        (
            PursuitField::VerificationStatus,
            previous.verification_status_id,
            goals.verification_status_id,
        ),
        (
            PursuitField::VerificationLevel,
            previous.verification_level_id,
            goals.verification_level_id,
        ),
    ] {
        if old != new {
            entity_repository::create_field_version(
                &mut transaction,
                id,
                EntityType::DomainNode,
                field as i32,
                json!(old),
                json!(new),
            )
            .await?;
        }
    }
    transaction.commit().await?;

    Ok(true)
}
