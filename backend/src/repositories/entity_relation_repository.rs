use crate::models::entity::EntityRelationType;
use sqlx::PgConnection;

pub async fn link(
    connection: &mut PgConnection,
    source_entity_id: i32,
    target_entity_id: i32,
    relation_type: EntityRelationType,
) -> Result<bool, sqlx::Error> {
    let result = sqlx::query(
        "INSERT INTO entity_relations (source_entity_id, target_entity_id, relation_type_id)
         VALUES ($1, $2, $3)
         ON CONFLICT (source_entity_id, target_entity_id, relation_type_id) DO NOTHING",
    )
    .bind(source_entity_id)
    .bind(target_entity_id)
    .bind(relation_type as i32)
    .execute(connection)
    .await?;
    Ok(result.rows_affected() > 0)
}

pub async fn unlink(
    connection: &mut PgConnection,
    source_entity_id: i32,
    target_entity_id: i32,
    relation_type: EntityRelationType,
) -> Result<(), sqlx::Error> {
    sqlx::query(
        "DELETE FROM entity_relations
         WHERE source_entity_id = $1 AND target_entity_id = $2 AND relation_type_id = $3",
    )
    .bind(source_entity_id)
    .bind(target_entity_id)
    .bind(relation_type as i32)
    .execute(connection)
    .await?;
    Ok(())
}
