use crate::models::journal::{
    CreateJournalEntry, JournalEntry, JournalPeriodType, JournalPrompt, JournalPromptAppearance,
};
use chrono::NaiveDate;
use sqlx::PgPool;

pub async fn get_prompts(pool: &PgPool) -> Result<Vec<JournalPrompt>, sqlx::Error> {
    sqlx::query_as(
        "SELECT id, period_type, title, icon, background_color, prompt_text_color, entry_text_color
         FROM journal_prompts
         ORDER BY id",
    )
    .fetch_all(pool)
    .await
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
         CROSS JOIN bounds
         WHERE (COALESCE(prompt.period_type, $2) = $2 AND entry.date = selected_date)
            OR (prompt.period_type = $3 AND entry.date >= week_start AND entry.date < week_start + 7)
            OR (prompt.period_type = $4 AND entry.date >= month_start
                AND entry.date < (month_start + interval '1 month')::date)
            OR (prompt.period_type = $5 AND entry.date >= year_start
                AND entry.date < (year_start + interval '1 year')::date)
         ORDER BY entry.date, entry.created_at, entry.id",
    )
    .bind(date)
    .bind(JournalPeriodType::Daily)
    .bind(JournalPeriodType::Weekly)
    .bind(JournalPeriodType::Monthly)
    .bind(JournalPeriodType::Yearly)
    .fetch_all(pool)
    .await
}

pub async fn get_entry_dates(
    pool: &PgPool,
    from: NaiveDate,
    to: NaiveDate,
) -> Result<Vec<NaiveDate>, sqlx::Error> {
    sqlx::query_scalar(
        "SELECT DISTINCT date FROM journal_entries
         WHERE prompt_id IS NOT NULL AND date BETWEEN $1 AND $2
         ORDER BY date",
    )
    .bind(from)
    .bind(to)
    .fetch_all(pool)
    .await
}

pub async fn update_prompt_appearance(
    pool: &PgPool,
    id: i32,
    appearance: &JournalPromptAppearance,
) -> Result<bool, sqlx::Error> {
    let result = sqlx::query(
        "UPDATE journal_prompts
         SET icon = $2, background_color = $3, prompt_text_color = $4, entry_text_color = $5
         WHERE id = $1",
    )
    .bind(id)
    .bind(appearance.icon.as_deref())
    .bind(appearance.background_color.as_deref())
    .bind(appearance.prompt_text_color.as_deref())
    .bind(appearance.entry_text_color.as_deref())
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
