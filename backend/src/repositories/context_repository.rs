use crate::models::context::{Context, SaveContextRequest};
use sqlx::{PgConnection, PgPool};

pub async fn get_contexts(pool: &PgPool) -> Result<Vec<Context>, sqlx::Error> {
    sqlx::query_as(
        "SELECT context.id, context.title, context.icon, context.color,
                (SELECT COUNT(*) FROM context_entities WHERE context_id = context.id)
                    AS entity_count,
                COALESCE((
                    SELECT jsonb_agg(to_jsonb(goal) || jsonb_build_object('entity_ids', ARRAY(
                        SELECT assignment.entity_id
                        FROM context_entities link
                        JOIN context_entities assignment ON assignment.id = link.assignment_id
                        WHERE link.goal_id = goal.entity_id
                        ORDER BY assignment.entity_id
                    )) ORDER BY goal.entity_id)
                    FROM goals goal WHERE goal.context_id = context.id
                ), '[]'::jsonb) AS goals
         FROM contexts context
         ORDER BY context.title, context.id",
    )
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

pub async fn set_entity_contexts(
    connection: &mut PgConnection,
    entity_id: i32,
    context_ids: &[i32],
) -> Result<(), sqlx::Error> {
    sqlx::query("DELETE FROM context_entities WHERE entity_id = $1 AND NOT (context_id = ANY($2))")
        .bind(entity_id)
        .bind(context_ids)
        .execute(&mut *connection)
        .await?;
    sqlx::query(
        "INSERT INTO context_entities (context_id, entity_id)
         SELECT DISTINCT requested.context_id, $1
         FROM unnest($2::integer[]) AS requested(context_id)
         WHERE NOT EXISTS (
             SELECT 1 FROM context_entities
             WHERE entity_id = $1 AND context_id = requested.context_id
         )",
    )
    .bind(entity_id)
    .bind(context_ids)
    .execute(connection)
    .await?;
    Ok(())
}
