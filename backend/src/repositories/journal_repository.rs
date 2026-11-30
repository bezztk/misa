use crate::models::journal::{CreateJournalEntry, JournalEntry, JournalPrompts};
use chrono::NaiveDate;
use sqlx::PgPool;

pub async fn get_prompts(pool: &PgPool) -> Result<JournalPrompts, sqlx::Error> {
    let period_types = sqlx::query_as("SELECT id, name FROM journal_period_types ORDER BY id")
        .fetch_all(pool)
        .await?;
    let prompts =
        sqlx::query_as("SELECT id, period_type_id, title FROM journal_prompts ORDER BY id")
            .fetch_all(pool)
            .await?;
    Ok(JournalPrompts {
        period_types,
        prompts,
    })
}

pub async fn get_entries(pool: &PgPool, date: NaiveDate) -> Result<Vec<JournalEntry>, sqlx::Error> {
    sqlx::query_as(
        "WITH bounds AS (
             SELECT $1::date AS selected_date,
                    date_trunc('week', $1::date::timestamp)::date AS week_start,
                    date_trunc('month', $1::date::timestamp)::date AS month_start,
                    date_trunc('year', $1::date::timestamp)::date AS year_start
         )
         SELECT entry.id, entry.prompt_id, entry.content, entry.date, entry.created_at, entry.updated_at
         FROM journal_entries entry
         LEFT JOIN journal_prompts prompt ON prompt.id = entry.prompt_id
         LEFT JOIN journal_period_types period ON period.id = prompt.period_type_id
         CROSS JOIN bounds
         WHERE (COALESCE(period.name, 'Daily') = 'Daily' AND entry.date = selected_date)
            OR (period.name = 'Weekly' AND entry.date >= week_start AND entry.date < week_start + 7)
            OR (period.name = 'Monthly' AND entry.date >= month_start
                AND entry.date < (month_start + interval '1 month')::date)
            OR (period.name = 'Yearly' AND entry.date >= year_start
                AND entry.date < (year_start + interval '1 year')::date)
         ORDER BY entry.date, entry.created_at, entry.id",
    )
    .bind(date)
    .fetch_all(pool)
    .await
}

pub async fn create_prompt(
    pool: &PgPool,
    period_type_id: i32,
    title: &str,
) -> Result<(), sqlx::Error> {
    sqlx::query("INSERT INTO journal_prompts (period_type_id, title) VALUES ($1, $2)")
        .bind(period_type_id)
        .bind(title)
        .execute(pool)
        .await?;
    Ok(())
}

pub async fn update_prompt(pool: &PgPool, id: i32, title: &str) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("UPDATE journal_prompts SET title = $2 WHERE id = $1")
        .bind(id)
        .bind(title)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn create_entry(pool: &PgPool, entry: &CreateJournalEntry) -> Result<(), sqlx::Error> {
    sqlx::query("INSERT INTO journal_entries (prompt_id, content, date) VALUES ($1, $2, $3)")
        .bind(entry.prompt_id)
        .bind(&entry.content)
        .bind(entry.date)
        .execute(pool)
        .await?;
    Ok(())
}

pub async fn update_entry(pool: &PgPool, id: i32, content: &str) -> Result<bool, sqlx::Error> {
    let result =
        sqlx::query("UPDATE journal_entries SET content = $2, updated_at = now() WHERE id = $1")
            .bind(id)
            .bind(content)
            .execute(pool)
            .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn delete_entry(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("DELETE FROM journal_entries WHERE id = $1")
        .bind(id)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() != 0)
}
