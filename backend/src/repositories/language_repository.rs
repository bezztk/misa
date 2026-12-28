use crate::models::language::{
    Expression, ExpressionDetails, ExpressionInput, ExpressionReplacement, LanguageData,
};
use sqlx::PgPool;

pub async fn get_language_data(pool: &PgPool) -> Result<LanguageData, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    sqlx::query("SET TRANSACTION ISOLATION LEVEL REPEATABLE READ, READ ONLY")
        .execute(&mut *transaction)
        .await?;
    let data = LanguageData {
        expressions: sqlx::query_as(
            "SELECT id, meaning_id, content, english_variant, usage_goal_id
             FROM expressions
             ORDER BY lower(content), id",
        )
        .fetch_all(&mut *transaction)
        .await?,
        contexts: sqlx::query_as("SELECT id, name FROM language_contexts ORDER BY lower(name), id")
            .fetch_all(&mut *transaction)
            .await?,
        meanings: sqlx::query_as(
            "SELECT id, context_id, title FROM meanings ORDER BY lower(title), id",
        )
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
         ORDER BY lower(content), id",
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
         SET meaning_id = $1, content = $2, english_variant = $3, usage_goal_id = $4
         WHERE id = $5 RETURNING id"
    } else {
        "INSERT INTO expressions (meaning_id, content, english_variant, usage_goal_id)
         VALUES ($1, $2, $3, $4) RETURNING id"
    };
    let mut query = sqlx::query_scalar(statement)
        .bind(meaning_id)
        .bind(fields.content.as_str())
        .bind(fields.english_variant.as_deref())
        .bind(fields.usage_goal_id);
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

pub async fn get_expression_replacements(
    pool: &PgPool,
) -> Result<Vec<ExpressionReplacement>, sqlx::Error> {
    sqlx::query_as(
        "SELECT id, source_expression, replacement_expression, is_done, created_at
         FROM expression_replacements
         ORDER BY is_done, created_at DESC, id DESC",
    )
    .fetch_all(pool)
    .await
}

pub async fn create_expression_replacement(
    pool: &PgPool,
    source: &str,
    replacement: &str,
) -> Result<(), sqlx::Error> {
    sqlx::query(
        "INSERT INTO expression_replacements (source_expression, replacement_expression)
         VALUES ($1, $2)",
    )
    .bind(source)
    .bind(replacement)
    .execute(pool)
    .await?;
    Ok(())
}

pub async fn update_expression_replacement_status(
    pool: &PgPool,
    id: i32,
    is_done: bool,
) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("UPDATE expression_replacements SET is_done = $2 WHERE id = $1")
        .bind(id)
        .bind(is_done)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() != 0)
}
