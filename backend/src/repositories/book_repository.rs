use crate::models::book::{Book, CreateBook};
use sqlx::PgPool;
use uuid::Uuid;

pub async fn list(pool: &PgPool) -> Result<Vec<Book>, sqlx::Error> {
    sqlx::query_as(
        "SELECT id, title, author, epub_file_path, cover_file_path, chapter_index
         FROM books ORDER BY title, author, id",
    )
    .fetch_all(pool)
    .await
}

pub async fn get(pool: &PgPool, id: Uuid) -> Result<Option<Book>, sqlx::Error> {
    sqlx::query_as(
        "SELECT id, title, author, epub_file_path, cover_file_path, chapter_index
         FROM books WHERE id = $1",
    )
    .bind(id)
    .fetch_optional(pool)
    .await
}

pub async fn create(pool: &PgPool, book: &CreateBook) -> Result<(), sqlx::Error> {
    sqlx::query(
        "INSERT INTO books (id, title, author, epub_file_path, cover_file_path)
         VALUES ($1, $2, $3, $4, $5)",
    )
    .bind(book.id)
    .bind(&book.title)
    .bind(&book.author)
    .bind(format!("{}.epub", book.id))
    .bind(book.has_cover.then(|| format!("{}.png", book.id)))
    .execute(pool)
    .await?;
    Ok(())
}

pub async fn update_chapter(pool: &PgPool, id: Uuid, chapter: i32) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("UPDATE books SET chapter_index = $1 WHERE id = $2")
        .bind(chapter)
        .bind(id)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() > 0)
}
