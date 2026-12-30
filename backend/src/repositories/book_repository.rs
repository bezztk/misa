use crate::models::book::{Book, BookProgress, BookUpdate, CreateBook};
use crate::models::entity::EntityType;
use crate::repositories::entity_repository;
use sqlx::PgPool;

const BOOK_QUERY: &str = "SELECT book.*,
        ARRAY(
            SELECT tag.name FROM entity_tags AS assignment
            JOIN tags AS tag ON tag.id = assignment.tag_id
            WHERE assignment.entity_id = book.entity_id AND (
                tag.system_key IS NULL OR EXISTS (
                    SELECT 1 FROM tag_entity_types AS allowed
                    WHERE allowed.tag_id = tag.id AND allowed.entity_type_id = entity.type_id
                )
            )
            ORDER BY lower(tag.name), tag.name, tag.id
        ) AS tags
     FROM books AS book
     JOIN entities AS entity ON entity.id = book.entity_id
     WHERE $1::integer IS NULL OR book.entity_id = $1
     ORDER BY book.title, book.author, book.entity_id";

pub async fn list(pool: &PgPool) -> Result<Vec<Book>, sqlx::Error> {
    sqlx::query_as(BOOK_QUERY)
        .bind(None::<i32>)
        .fetch_all(pool)
        .await
}

pub async fn get(pool: &PgPool, id: i32) -> Result<Option<Book>, sqlx::Error> {
    sqlx::query_as(BOOK_QUERY)
        .bind(id)
        .fetch_optional(pool)
        .await
}

pub async fn create(pool: &PgPool, book: &CreateBook) -> Result<(), sqlx::Error> {
    let metadata = &book.metadata;
    let mut transaction = pool.begin().await?;
    let entity_id = entity_repository::create_entity(&mut transaction, EntityType::Book).await?;
    sqlx::query(
        "INSERT INTO books (entity_id, title, author, epub_file_path, cover_file_path,
                            description, language, publication_year, word_count)
         VALUES ($1, $2, $3, $4, $5, NULLIF($6, ''), NULLIF($7, ''), $8, $9)",
    )
    .bind(entity_id)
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
    .execute(&mut *transaction)
    .await?;
    transaction.commit().await?;
    Ok(())
}

pub async fn update(pool: &PgPool, id: i32, update: BookUpdate) -> Result<bool, sqlx::Error> {
    let result = match update {
        BookUpdate::Metadata(metadata) => {
            sqlx::query(
                "UPDATE books SET title = $2, author = $3, description = NULLIF($4, ''),
                              language = NULLIF($5, ''), publication_year = $6 WHERE entity_id = $1",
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
             WHERE entity_id = $1",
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
            sqlx::query("UPDATE books SET last_read_at = now() WHERE entity_id = $1")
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
                              last_read_at = now() WHERE entity_id = $1",
            )
            .bind(id)
            .bind(chapter_index)
            .bind(progress_words)
            .bind(word_count)
            .execute(pool)
            .await?
        }
        BookProgress::MarkRead => {
            sqlx::query("UPDATE books SET is_read = true WHERE entity_id = $1")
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
        sqlx::query_scalar::<_, String>("SELECT author FROM books WHERE entity_id = $1 FOR UPDATE")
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
    let deleted = entity_repository::delete_entity(&mut *transaction, id, EntityType::Book).await?;
    if deleted {
        transaction.commit().await?;
    }
    Ok(deleted)
}
