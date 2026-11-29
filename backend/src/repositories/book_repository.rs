use crate::models::book::{Book, BookAnnotation, CreateBook, CreateBookAnnotation};
use crate::repositories::literary_repository;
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

pub async fn get_annotations(
    pool: &PgPool,
    book_id: Uuid,
    chapter_index: i32,
) -> Result<Vec<BookAnnotation>, sqlx::Error> {
    sqlx::query_as(
        "SELECT a.id, a.book_id, a.chapter_index, a.start_offset, a.end_offset,
                a.selected_text, a.created_at, entry.kind AS literary_kind
         FROM book_annotations a
         LEFT JOIN literary_entries entry ON entry.book_annotation_id = a.id
         WHERE a.book_id = $1 AND a.chapter_index = $2
         ORDER BY a.start_offset, a.id",
    )
    .bind(book_id)
    .bind(chapter_index)
    .fetch_all(pool)
    .await
}

pub async fn create_annotation(
    pool: &PgPool,
    book_id: Uuid,
    chapter_index: i32,
    annotation: &CreateBookAnnotation,
) -> Result<(), sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let annotation_id: i32 = sqlx::query_scalar(
        "INSERT INTO book_annotations (book_id, chapter_index, start_offset, end_offset, selected_text)
         VALUES ($1, $2, $3, $4, $5)
         RETURNING id",
    )
    .bind(book_id)
    .bind(chapter_index)
    .bind(annotation.start_offset)
    .bind(annotation.end_offset)
    .bind(&annotation.selected_text)
    .fetch_one(&mut *transaction)
    .await?;

    if let Some(entry) = &annotation.literary_entry {
        literary_repository::create_entry(&mut *transaction, entry, Some(annotation_id)).await?;
    }
    transaction.commit().await
}

pub async fn delete_annotation(
    pool: &PgPool,
    book_id: Uuid,
    annotation_id: i32,
) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("DELETE FROM book_annotations WHERE book_id = $1 AND id = $2")
        .bind(book_id)
        .bind(annotation_id)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() > 0)
}
