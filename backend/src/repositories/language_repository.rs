use crate::models::language::{Expression, ExpressionDetails, ExpressionInput, LanguageData};
use sqlx::PgPool;

pub async fn get_language_data(pool: &PgPool) -> Result<LanguageData, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    sqlx::query("SET TRANSACTION ISOLATION LEVEL REPEATABLE READ, READ ONLY")
        .execute(&mut *transaction)
        .await?;
    let data = LanguageData {
        expressions: sqlx::query_as(
            "SELECT id, meaning_id, expression_type_id, part_of_speech_id, explanation IS NOT NULL AS has_explanation,
                    de_content, de_example_sentence IS NOT NULL AS de_has_example_sentence,
                    de_no_direct_translation, de_usage_goal_id, de_is_favorite,
                    en_content, en_example_sentence IS NOT NULL AS en_has_example_sentence,
                    en_no_direct_translation, en_usage_goal_id, en_is_favorite,
                    tr_content, tr_example_sentence IS NOT NULL AS tr_has_example_sentence,
                    tr_no_direct_translation, tr_usage_goal_id, tr_is_favorite
             FROM expressions
             ORDER BY lower(COALESCE(de_content, en_content, tr_content)), id",
        )
        .fetch_all(&mut *transaction)
        .await?,
        contexts: sqlx::query_as("SELECT id, name FROM language_contexts ORDER BY lower(name), id")
            .fetch_all(&mut *transaction)
            .await?,
        meanings: sqlx::query_as("SELECT id, context_id, title FROM meanings ORDER BY lower(title), id")
            .fetch_all(&mut *transaction)
            .await?,
        expression_types: sqlx::query_as("SELECT id, name FROM expression_types ORDER BY id")
            .fetch_all(&mut *transaction)
            .await?,
        parts_of_speech: sqlx::query_as("SELECT id, name FROM parts_of_speech ORDER BY id")
            .fetch_all(&mut *transaction)
            .await?,
        usage_goals: sqlx::query_as("SELECT id, name FROM usage_goals ORDER BY id")
            .fetch_all(&mut *transaction)
            .await?,
    };
    transaction.commit().await?;
    Ok(data)
}

pub async fn get_expression(
    pool: &PgPool,
    id: i32,
) -> Result<Option<ExpressionDetails>, sqlx::Error> {
    sqlx::query_as(
        "SELECT selected.*, (
             SELECT count(*) FROM expressions related
             WHERE related.meaning_id = selected.meaning_id AND related.id <> selected.id
         ) AS related_count
         FROM expressions selected WHERE selected.id = $1",
    )
    .bind(id)
    .fetch_optional(pool)
    .await
}

pub async fn get_related_expressions(
    pool: &PgPool,
    id: i32,
) -> Result<Vec<Expression>, sqlx::Error> {
    sqlx::query_as(
        "SELECT * FROM expressions
         WHERE meaning_id = (SELECT meaning_id FROM expressions WHERE id = $1) AND id <> $1
         ORDER BY lower(COALESCE(de_content, en_content, tr_content)), id",
    )
    .bind(id)
    .fetch_all(pool)
    .await
}

pub async fn create_context(pool: &PgPool, name: &str) -> Result<(), sqlx::Error> {
    sqlx::query("INSERT INTO language_contexts (name) VALUES ($1)")
        .bind(name)
        .execute(pool)
        .await?;
    Ok(())
}

pub async fn update_context(pool: &PgPool, id: i32, name: &str) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("UPDATE language_contexts SET name = $2 WHERE id = $1")
        .bind(id)
        .bind(name)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn delete_context(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("DELETE FROM language_contexts WHERE id = $1")
        .bind(id)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn create_meaning(
    pool: &PgPool,
    context_id: i32,
    title: &str,
) -> Result<(), sqlx::Error> {
    sqlx::query("INSERT INTO meanings (context_id, title) VALUES ($1, $2)")
        .bind(context_id)
        .bind(title)
        .execute(pool)
        .await?;
    Ok(())
}

pub async fn update_meaning(
    pool: &PgPool,
    id: i32,
    context_id: i32,
    title: &str,
) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("UPDATE meanings SET context_id = $2, title = $3 WHERE id = $1")
        .bind(id)
        .bind(context_id)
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

pub async fn save_expression(
    pool: &PgPool,
    id: Option<i32>,
    input: &ExpressionInput,
) -> Result<Option<i32>, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let fields = &input.fields;
    let meaning_id = if let Some(title) = &input.new_meaning_title {
        Some(
            sqlx::query_scalar(
                "INSERT INTO meanings (context_id, title) VALUES ($1, $2) RETURNING id",
            )
            .bind(input.new_meaning_context_id)
            .bind(title)
            .fetch_one(&mut *transaction)
            .await?,
        )
    } else {
        fields.meaning_id
    };

    let statement = if id.is_some() {
        "UPDATE expressions
         SET meaning_id = $1, expression_type_id = $2, part_of_speech_id = $3, explanation = $4,
             de_content = $5, de_example_sentence = $6, de_no_direct_translation = $7,
             de_usage_goal_id = $8, de_is_favorite = $9,
             en_content = $10, en_example_sentence = $11, en_no_direct_translation = $12,
             en_usage_goal_id = $13, en_is_favorite = $14,
             tr_content = $15, tr_example_sentence = $16, tr_no_direct_translation = $17,
             tr_usage_goal_id = $18, tr_is_favorite = $19
         WHERE id = $20 RETURNING id"
    } else {
        "INSERT INTO expressions (
             meaning_id, expression_type_id, part_of_speech_id, explanation,
             de_content, de_example_sentence, de_no_direct_translation, de_usage_goal_id, de_is_favorite,
             en_content, en_example_sentence, en_no_direct_translation, en_usage_goal_id, en_is_favorite,
             tr_content, tr_example_sentence, tr_no_direct_translation, tr_usage_goal_id, tr_is_favorite
         ) VALUES (
             $1, $2, $3, $4,
             $5, $6, $7, $8, $9,
             $10, $11, $12, $13, $14,
             $15, $16, $17, $18, $19
         ) RETURNING id"
    };
    let mut query = sqlx::query_scalar(statement)
        .bind(meaning_id)
        .bind(fields.expression_type_id)
        .bind(fields.part_of_speech_id)
        .bind(fields.explanation.as_deref())
        .bind(fields.de_content.as_deref())
        .bind(fields.de_example_sentence.as_deref())
        .bind(fields.de_no_direct_translation)
        .bind(fields.de_usage_goal_id)
        .bind(fields.de_is_favorite)
        .bind(fields.en_content.as_deref())
        .bind(fields.en_example_sentence.as_deref())
        .bind(fields.en_no_direct_translation)
        .bind(fields.en_usage_goal_id)
        .bind(fields.en_is_favorite)
        .bind(fields.tr_content.as_deref())
        .bind(fields.tr_example_sentence.as_deref())
        .bind(fields.tr_no_direct_translation)
        .bind(fields.tr_usage_goal_id)
        .bind(fields.tr_is_favorite);
    if let Some(id) = id {
        query = query.bind(id);
    }
    let saved = query.fetch_optional(&mut *transaction).await?;
    if saved.is_some() {
        transaction.commit().await?;
    }
    Ok(saved)
}

pub async fn update_expression_assignment(
    pool: &PgPool,
    id: i32,
    meaning_id: Option<i32>,
) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("UPDATE expressions SET meaning_id = $2 WHERE id = $1")
        .bind(id)
        .bind(meaning_id)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn delete_expression(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("DELETE FROM expressions WHERE id = $1")
        .bind(id)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() != 0)
}
