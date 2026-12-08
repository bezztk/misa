use crate::models::language::{Meaning, WordInput};
use sqlx::PgPool;

pub async fn get_meanings(pool: &PgPool) -> Result<Vec<Meaning>, sqlx::Error> {
    sqlx::query_as(
        "SELECT meaning.id, meaning.title,
                COALESCE((
                    SELECT jsonb_agg(
                        jsonb_build_object('id', word.id, 'language_code', language.code,
                                           'term', word.term, 'example_sentence', word.example_sentence,
                                           'explanation', word.explanation)
                        ORDER BY lower(word.term), word.id
                    )
                    FROM words word JOIN languages language ON language.id = word.language_id
                    WHERE word.meaning_id = meaning.id
                ), '[]'::jsonb) AS words
         FROM meanings meaning
         ORDER BY lower(meaning.title), meaning.id",
    )
    .fetch_all(pool)
    .await
}

pub async fn create_meaning(pool: &PgPool, title: &str) -> Result<(), sqlx::Error> {
    sqlx::query("INSERT INTO meanings (title) VALUES ($1)")
        .bind(title)
        .execute(pool)
        .await?;
    Ok(())
}

pub async fn update_meaning(pool: &PgPool, id: i32, title: &str) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("UPDATE meanings SET title = $2 WHERE id = $1")
        .bind(id)
        .bind(title)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn delete_meaning(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("DELETE FROM meanings WHERE id = $1")
        .bind(id)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn create_word(
    pool: &PgPool,
    meaning_id: i32,
    word: &WordInput,
) -> Result<bool, sqlx::Error> {
    let result = sqlx::query(
        "INSERT INTO words (meaning_id, language_id, term, example_sentence, explanation)
         SELECT $1, id, $3, $4, $5 FROM languages WHERE code = $2",
    )
    .bind(meaning_id)
    .bind(&word.language_code)
    .bind(word.term.trim())
    .bind(word.example_sentence.as_deref())
    .bind(word.explanation.as_deref())
    .execute(pool)
    .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn update_word(pool: &PgPool, id: i32, word: &WordInput) -> Result<bool, sqlx::Error> {
    let result = sqlx::query(
        "UPDATE words SET language_id = language.id, term = $3, example_sentence = $4, explanation = $5
         FROM languages language WHERE words.id = $1 AND language.code = $2",
    )
    .bind(id)
    .bind(&word.language_code)
    .bind(word.term.trim())
    .bind(word.example_sentence.as_deref())
    .bind(word.explanation.as_deref())
    .execute(pool)
    .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn delete_word(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("DELETE FROM words WHERE id = $1")
        .bind(id)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() != 0)
}
