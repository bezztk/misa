use crate::models::text_entry::{CreateTextEntry, SaveTextEntry, TextCategory, TextEntry};
use sqlx::PgPool;
use uuid::Uuid;

pub async fn get_entries(
    pool: &PgPool,
    book_id: Option<Uuid>,
    chapter_index: Option<i32>,
) -> Result<Vec<TextEntry>, sqlx::Error> {
    sqlx::query_as(
        "SELECT entry.id, entry.kind, entry.category_id, entry.title, entry.content,
                COALESCE(book.author, entry.author) AS author, entry.book_id, book.title AS book_title,
                entry.chapter_index, entry.start_offset, entry.end_offset, entry.created_at, entry.updated_at
         FROM text_entries entry
         LEFT JOIN books book ON book.id = entry.book_id
         WHERE $1::uuid IS NULL OR (entry.book_id = $1 AND entry.chapter_index = $2)
         ORDER BY entry.created_at DESC, entry.id DESC",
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
    let result = sqlx::query(
        "INSERT INTO text_entries (kind, category_id, title, content, author, book_id,
                                   chapter_index, start_offset, end_offset)
         VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9)
         ON CONFLICT (book_id, chapter_index, start_offset, end_offset) DO NOTHING",
    )
    .bind(&entry.kind)
    .bind(entry.category_id)
    .bind(optional_text(&entry.title))
    .bind(&entry.content)
    .bind(optional_text(&entry.author))
    .bind(new.book_id)
    .bind(new.chapter_index)
    .bind(new.start_offset)
    .bind(new.end_offset)
    .execute(pool)
    .await?;
    Ok(result.rows_affected() > 0)
}

pub async fn update_entry(
    pool: &PgPool,
    id: i32,
    entry: &SaveTextEntry,
) -> Result<bool, sqlx::Error> {
    let result = sqlx::query(
        "UPDATE text_entries
         SET kind = $1, category_id = $2, title = $3, updated_at = now(),
             content = CASE WHEN book_id IS NULL AND chapter_index IS NULL THEN COALESCE($4, content) ELSE content END,
             author = CASE WHEN book_id IS NULL AND chapter_index IS NULL THEN $5 ELSE author END
         WHERE id = $6",
    )
    .bind(&entry.kind)
    .bind(entry.category_id)
    .bind(optional_text(&entry.title))
    .bind(&entry.content)
    .bind(optional_text(&entry.author))
    .bind(id)
    .execute(pool)
    .await?;
    Ok(result.rows_affected() > 0)
}

pub async fn delete_entry(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("DELETE FROM text_entries WHERE id = $1")
        .bind(id)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() > 0)
}

pub async fn get_categories(pool: &PgPool) -> Result<Vec<TextCategory>, sqlx::Error> {
    sqlx::query_as("SELECT id, name FROM text_categories ORDER BY name, id")
        .fetch_all(pool)
        .await
}

pub async fn create_category(pool: &PgPool, name: &str) -> Result<(), sqlx::Error> {
    sqlx::query("INSERT INTO text_categories (name) VALUES ($1)")
        .bind(name)
        .execute(pool)
        .await?;
    Ok(())
}

pub async fn update_category(pool: &PgPool, id: i32, name: &str) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("UPDATE text_categories SET name = $1 WHERE id = $2")
        .bind(name)
        .bind(id)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() > 0)
}

pub async fn delete_category(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("DELETE FROM text_categories WHERE id = $1")
        .bind(id)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() > 0)
}
