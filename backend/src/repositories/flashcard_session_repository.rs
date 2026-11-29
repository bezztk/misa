use crate::models::flashcard::FlashcardSession;
use sqlx::{PgConnection, PgPool};

pub async fn get_finished_sessions(pool: &PgPool) -> Result<Vec<FlashcardSession>, sqlx::Error> {
    sqlx::query_as::<_, FlashcardSession>(
        "SELECT session.id, session.started_at, session.ended_at,
                COUNT(DISTINCT review.flashcard_id) AS card_count
         FROM flashcard_sessions AS session
         LEFT JOIN flashcard_reviews AS review ON review.session_id = session.id
         WHERE session.ended_at IS NOT NULL
         GROUP BY session.id, session.started_at, session.ended_at
         ORDER BY session.started_at DESC, session.id DESC",
    )
    .fetch_all(pool)
    .await
}

pub async fn start_session(pool: &PgPool) -> Result<i32, sqlx::Error> {
    sqlx::query_scalar("INSERT INTO flashcard_sessions DEFAULT VALUES RETURNING id")
        .fetch_one(pool)
        .await
}

pub async fn lock_open_session(
    connection: &mut PgConnection,
    session_id: i32,
) -> Result<bool, sqlx::Error> {
    let session = sqlx::query_scalar::<_, i32>(
        "SELECT id FROM flashcard_sessions WHERE id = $1 AND ended_at IS NULL FOR UPDATE",
    )
    .bind(session_id)
    .fetch_optional(connection)
    .await?;

    Ok(session.is_some())
}

pub async fn end_sessions(
    pool: &PgPool,
    session_id: Option<i32>,
    inactive: bool,
) -> Result<(), sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let open_sessions = sqlx::query_scalar::<_, i32>(
        "SELECT id FROM flashcard_sessions
         WHERE ended_at IS NULL AND (id = $1 OR $1 IS NULL)
         ORDER BY id
         FOR UPDATE",
    )
    .bind(session_id)
    .fetch_all(&mut *transaction)
    .await?;

    // Read reviews after taking the session locks so newly committed ratings are visible.
    sqlx::query(
        "WITH activity AS (
             SELECT session.id, session.started_at,
                    COALESCE(latest_review.reviewed_at, session.started_at) AS last_activity_at
             FROM flashcard_sessions AS session
             LEFT JOIN LATERAL (
                 SELECT reviewed_at FROM flashcard_reviews
                 WHERE session_id = session.id
                 ORDER BY reviewed_at DESC
                 LIMIT 1
             ) AS latest_review ON TRUE
             WHERE session.id = ANY($1)
         ), closing AS (
             SELECT id, started_at,
                    CASE WHEN $2 THEN last_activity_at
                         ELSE statement_timestamp()
                    END AS ended_at
             FROM activity
             WHERE NOT $3 OR last_activity_at < statement_timestamp() - INTERVAL '10 minutes'
         ), retained AS (
             UPDATE flashcard_sessions AS session
             SET ended_at = closing.ended_at
             FROM closing
             WHERE session.id = closing.id
               AND closing.ended_at >= closing.started_at + INTERVAL '1 minute'
         )
         DELETE FROM flashcard_sessions AS session
         USING closing
         WHERE session.id = closing.id
           AND closing.ended_at < closing.started_at + INTERVAL '1 minute'",
    )
    .bind(open_sessions)
    .bind(inactive)
    .bind(session_id.is_none())
    .execute(&mut *transaction)
    .await?;

    transaction.commit().await?;
    Ok(())
}
