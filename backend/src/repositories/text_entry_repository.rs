use crate::models::entity::EntityType;
use crate::models::text_entry::{CreateTextEntry, SaveTextEntry, TextEntry};
use crate::repositories::entity_repository;
use sqlx::PgPool;

pub async fn get_entries(
    pool: &PgPool,
    book_id: Option<i32>,
    chapter_index: Option<i32>,
) -> Result<Vec<TextEntry>, sqlx::Error> {
    sqlx::query_as(
        "SELECT entry.entity_id, entry.title, entry.content,
                COALESCE(book.author, entry.author) AS author, entry.book_id, book.title AS book_title,
                entry.chapter_index, entry.start_offset, entry.end_offset,
                ARRAY(
                    SELECT tag.name FROM entity_tags AS assignment
                    JOIN tags AS tag ON tag.id = assignment.tag_id
                    WHERE assignment.entity_id = entry.entity_id AND (
                        tag.system_key IS NULL OR EXISTS (
                            SELECT 1 FROM tag_entity_types AS allowed
                            WHERE allowed.tag_id = tag.id AND allowed.entity_type_id = entity.type_id
                        )
                    )
                    ORDER BY lower(tag.name), tag.name, tag.id
                ) AS tags
         FROM text_entries entry
         JOIN entities entity ON entity.id = entry.entity_id
         LEFT JOIN books book ON book.entity_id = entry.book_id
         WHERE $1::int IS NULL OR (entry.book_id = $1 AND entry.chapter_index = $2)
         ORDER BY entity.created_at DESC, entry.entity_id DESC",
    )
    .bind(book_id)
    .bind(chapter_index)
    .fetch_all(pool)
    .await
}

fn optional_text(value: &Option<String>) -> Option<&str> {
    value
        .as_deref()
        .map(str::trim)
        .filter(|value| !value.is_empty())
}

pub async fn create_entry(pool: &PgPool, new: &CreateTextEntry) -> Result<bool, sqlx::Error> {
    let entry = &new.entry;
    let mut transaction = pool.begin().await?;
    let entity_id =
        entity_repository::create_entity(&mut transaction, EntityType::TextEntry).await?;
    let result = sqlx::query(
        "INSERT INTO text_entries (entity_id, title, content, author, book_id, chapter_index, start_offset, end_offset)
         VALUES ($1, $2, $3, $4, $5, $6, $7, $8)
         ON CONFLICT (book_id, chapter_index, start_offset, end_offset) DO NOTHING",
    )
    .bind(entity_id)
    .bind(optional_text(&entry.title))
    .bind(&entry.content)
    .bind(optional_text(&entry.author))
    .bind(new.book_id)
    .bind(new.chapter_index)
    .bind(new.start_offset)
    .bind(new.end_offset)
    .execute(&mut *transaction)
    .await?;
    if result.rows_affected() == 0 {
        transaction.rollback().await?;
        return Ok(false);
    }
    transaction.commit().await?;
    Ok(true)
}

pub async fn update_entry(
    pool: &PgPool,
    entity_id: i32,
    entry: &SaveTextEntry,
) -> Result<bool, sqlx::Error> {
    let result = sqlx::query(
        "WITH changed_entity AS (
             UPDATE entities SET updated_at = now() WHERE id = $4 AND type_id = $5 RETURNING id
         )
         UPDATE text_entries AS entry
         SET title = $1,
             content = CASE WHEN book_id IS NULL AND chapter_index IS NULL THEN COALESCE($2, content) ELSE content END,
             author = CASE WHEN book_id IS NULL AND chapter_index IS NULL THEN $3 ELSE author END
         FROM changed_entity
         WHERE entry.entity_id = changed_entity.id",
    )
    .bind(optional_text(&entry.title))
    .bind(&entry.content)
    .bind(optional_text(&entry.author))
    .bind(entity_id)
    .bind(EntityType::TextEntry as i32)
    .execute(pool)
    .await?;
    Ok(result.rows_affected() > 0)
}

pub async fn delete_entry(pool: &PgPool, entity_id: i32) -> Result<bool, sqlx::Error> {
    entity_repository::delete_entity(pool, entity_id, EntityType::TextEntry).await
}
