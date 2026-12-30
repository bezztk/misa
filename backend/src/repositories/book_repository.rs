use crate::models::book::{Book, BookProgress, BookUpdate, CreateBook};
use sqlx::PgPool;

pub async fn list(pool: &PgPool) -> Result<Vec<Book>, sqlx::Error> {
    sqlx::query_as("SELECT * FROM books ORDER BY title, author, id")
        .fetch_all(pool)
        .await
}

pub async fn get(pool: &PgPool, id: i32) -> Result<Option<Book>, sqlx::Error> {
    sqlx::query_as("SELECT * FROM books WHERE id = $1")
        .bind(id)
        .fetch_optional(pool)
        .await
}

pub async fn create(pool: &PgPool, book: &CreateBook) -> Result<(), sqlx::Error> {
    let metadata = &book.metadata;
    sqlx::query(
        "INSERT INTO books (title, author, epub_file_path, cover_file_path,
                            description, language, publication_year, word_count)
         VALUES ($1, $2, $3, $4, NULLIF($5, ''), NULLIF($6, ''), $7, $8)",
    )
    .bind(metadata.title.trim())
    .bind(metadata.author.trim())
    .bind(format!("{}/book.epub", book.directory_id))
    .bind(
        book.has_cover
            .then(|| format!("{}/cover.png", book.directory_id)),
    )
    .bind(metadata.description.as_deref().map(str::trim))
    .bind(metadata.language.as_deref().map(str::trim))
    .bind(metadata.publication_year)
    .bind(book.word_count)
    .execute(pool)
    .await?;
    Ok(())
}

pub async fn update(pool: &PgPool, id: i32, update: BookUpdate) -> Result<bool, sqlx::Error> {
    let result = match update {
        BookUpdate::Metadata(metadata) => {
            sqlx::query(
                "UPDATE books SET title = $2, author = $3, description = NULLIF($4, ''),
                              language = NULLIF($5, ''), publication_year = $6 WHERE id = $1",
            )
            .bind(id)
            .bind(metadata.title.trim())
            .bind(metadata.author.trim())
            .bind(metadata.description.as_deref().map(str::trim))
            .bind(metadata.language.as_deref().map(str::trim))
            .bind(metadata.publication_year)
            .execute(pool)
            .await?
        }
        BookUpdate::RegisterCover => sqlx::query(
            "UPDATE books SET cover_file_path = split_part(epub_file_path, '/', 1) || '/cover.png'
             WHERE id = $1",
        )
        .bind(id)
        .execute(pool)
        .await?,
    };
    Ok(result.rows_affected() > 0)
}

pub async fn update_progress(
    pool: &PgPool,
    id: i32,
    progress: BookProgress,
) -> Result<bool, sqlx::Error> {
    let result = match progress {
        BookProgress::Opened => {
            sqlx::query("UPDATE books SET last_read_at = now() WHERE id = $1")
                .bind(id)
                .execute(pool)
                .await?
        }
        BookProgress::Bookmark {
            chapter_index,
            progress_words,
            word_count,
        } => {
            sqlx::query(
                "UPDATE books SET chapter_index = $2, progress_words = $3, word_count = $4,
                              last_read_at = now() WHERE id = $1",
            )
            .bind(id)
            .bind(chapter_index)
            .bind(progress_words)
            .bind(word_count)
            .execute(pool)
            .await?
        }
        BookProgress::MarkRead => {
            sqlx::query("UPDATE books SET is_read = true WHERE id = $1")
                .bind(id)
                .execute(pool)
                .await?
        }
    };
    Ok(result.rows_affected() > 0)
}

pub async fn delete(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let Some(author) =
        sqlx::query_scalar::<_, String>("SELECT author FROM books WHERE id = $1 FOR UPDATE")
            .bind(id)
            .fetch_optional(&mut *transaction)
            .await?
    else {
        return Ok(false);
    };
    sqlx::query(
        "WITH changed_entities AS (
             UPDATE entities SET updated_at = now()
             WHERE id IN (SELECT entity_id FROM text_entries WHERE book_id = $1)
             RETURNING id
         )
         UPDATE text_entries AS entry
         SET book_id = NULL, chapter_index = NULL, start_offset = NULL,
             end_offset = NULL, author = NULLIF($2, '')
         FROM changed_entities
         WHERE entry.entity_id = changed_entities.id",
    )
    .bind(id)
    .bind(author)
    .execute(&mut *transaction)
    .await?;
    sqlx::query("DELETE FROM books WHERE id = $1")
        .bind(id)
        .execute(&mut *transaction)
        .await?;
    transaction.commit().await?;
    Ok(true)
}
