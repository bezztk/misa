use crate::models::context::{Context, SaveContextRequest};
use crate::models::entity::EntityRelationType;
use sqlx::{PgConnection, PgPool};

pub enum ContextAssignmentUpdate {
    Updated,
    NotFound,
    InvalidGoal,
}

pub async fn get_contexts(pool: &PgPool) -> Result<Vec<Context>, sqlx::Error> {
    sqlx::query_as(
        "SELECT context.id, context.title, context.icon, context.color,
                (SELECT COUNT(*) FROM context_entities WHERE context_id = context.id)
                    AS entity_count,
                COALESCE((
                    SELECT jsonb_agg(to_jsonb(goal) || jsonb_build_object('entity_ids', ARRAY(
                        SELECT relation.source_entity_id
                        FROM entity_relations relation
                        WHERE relation.target_entity_id = goal.entity_id AND relation.relation_type_id = $1
                        ORDER BY relation.source_entity_id
                    )) ORDER BY goal.entity_id)
                    FROM goals goal WHERE goal.context_id = context.id
                ), '[]'::jsonb) AS goals
         FROM contexts context
         ORDER BY context.title, context.id",
    )
    .bind(EntityRelationType::ContributesTo as i32)
    .fetch_all(pool)
    .await
}

pub async fn create_context(
    pool: &PgPool,
    context: &SaveContextRequest,
) -> Result<Context, sqlx::Error> {
    sqlx::query_as(
        "INSERT INTO contexts (title, icon, color) VALUES ($1, $2, $3)
         RETURNING id, title, icon, color, 0::bigint AS entity_count, '[]'::jsonb AS goals",
    )
    .bind(context.title.trim())
    .bind(context.icon.as_deref())
    .bind(context.color.as_deref())
    .fetch_one(pool)
    .await
}

pub async fn update_context(
    pool: &PgPool,
    id: i32,
    context: &SaveContextRequest,
) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("UPDATE contexts SET title = $2, icon = $3, color = $4 WHERE id = $1")
        .bind(id)
        .bind(context.title.trim())
        .bind(context.icon.as_deref())
        .bind(context.color.as_deref())
        .execute(pool)
        .await?;
    Ok(result.rows_affected() > 0)
}

pub async fn delete_context(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let context = sqlx::query_scalar::<_, i32>("SELECT id FROM contexts WHERE id = $1 FOR UPDATE")
        .bind(id)
        .fetch_optional(&mut *transaction)
        .await?;
    if context.is_none() {
        return Ok(false);
    }

    sqlx::query("DELETE FROM entities USING goals WHERE entities.id = goals.entity_id AND goals.context_id = $1")
        .bind(id)
        .execute(&mut *transaction)
        .await?;
    let result = sqlx::query("DELETE FROM contexts WHERE id = $1")
        .bind(id)
        .execute(&mut *transaction)
        .await?;
    transaction.commit().await?;
    Ok(result.rows_affected() > 0)
}

pub async fn lock_context_owner(
    connection: &mut PgConnection,
    entity_id: i32,
) -> Result<Option<i32>, sqlx::Error> {
    // A task attached to a node inherits its context from that node.
    sqlx::query_scalar(
        "SELECT id FROM entities
         WHERE id = COALESCE((SELECT domain_node_id FROM systemtasks WHERE entity_id = $1), $1)
         FOR NO KEY UPDATE",
    )
    .bind(entity_id)
    .fetch_optional(connection)
    .await
}

pub async fn set_entity_contexts(
    connection: &mut PgConnection,
    entity_id: i32,
    context_ids: &[i32],
) -> Result<(), sqlx::Error> {
    lock_context_owner(connection, entity_id).await?;
    if context_ids.is_empty() {
        sqlx::query("DELETE FROM context_entities WHERE entity_id = $1")
            .bind(entity_id)
            .execute(connection)
            .await?;
    } else {
        sqlx::query(
            "INSERT INTO context_entities (context_id, entity_id)
             SELECT DISTINCT context_id, $1 FROM unnest($2::integer[]) AS requested(context_id)
             ON CONFLICT (entity_id) DO UPDATE SET context_id = EXCLUDED.context_id",
        )
        .bind(entity_id)
        .bind(context_ids)
        .execute(connection)
        .await?;
    }
    Ok(())
}
