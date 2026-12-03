use crate::models::music::{PlaybackEvent, PlaybackIdKind};
use sqlx::PgPool;

pub async fn reserve_id(pool: &PgPool, kind: PlaybackIdKind) -> Result<i32, sqlx::Error> {
    let table = match kind {
        PlaybackIdKind::Session => "playback_sessions",
        PlaybackIdKind::Segment => "playback_segments",
    };
    sqlx::query_scalar("SELECT nextval(pg_get_serial_sequence($1, 'id'))::integer")
        .bind(table)
        .fetch_one(pool)
        .await
}

pub async fn apply_event(
    pool: &PgPool,
    session_id: i32,
    event: PlaybackEvent,
) -> Result<bool, sqlx::Error> {
    let mut tx = pool.begin().await?;
    // Serialize writes per session, including the checks against preceding segments.
    if !matches!(event, PlaybackEvent::SessionStarted { .. }) {
        sqlx::query_scalar::<_, i32>("SELECT id FROM playback_sessions WHERE id = $1 FOR UPDATE")
            .bind(session_id)
            .fetch_one(&mut *tx)
            .await?;
    }

    let applied = match event {
        PlaybackEvent::SessionStarted {
            track_id,
            started_at,
        } => {
            sqlx::query(
                "INSERT INTO playback_sessions (id, track_id, started_at)
                 OVERRIDING SYSTEM VALUE VALUES ($1, $2, $3)
                 ON CONFLICT (id) DO NOTHING",
            )
            .bind(session_id)
            .bind(track_id)
            .bind(started_at)
            .execute(&mut *tx)
            .await?;
            sqlx::query_scalar(
                "SELECT EXISTS (SELECT 1 FROM playback_sessions
                                WHERE id = $1 AND track_id = $2 AND started_at = $3)",
            )
            .bind(session_id)
            .bind(track_id)
            .bind(started_at)
            .fetch_one(&mut *tx)
            .await?
        }
        PlaybackEvent::SegmentStarted {
            segment_id,
            started_at,
            start_position_ms,
        } => {
            sqlx::query(
                "INSERT INTO playback_segments
                    (id, session_id, started_at, last_synced_at, start_position_ms, end_position_ms)
                 OVERRIDING SYSTEM VALUE
                 SELECT $2, id, $3, $3, $4, $4
                 FROM playback_sessions
                 WHERE id = $1 AND ended_at IS NULL AND started_at <= $3
                   AND NOT EXISTS (
                       SELECT 1 FROM playback_segments
                       WHERE session_id = $1 AND (ended_at IS NULL OR ended_at > $3)
                   )
                 ON CONFLICT (id) DO NOTHING",
            )
            .bind(session_id)
            .bind(segment_id)
            .bind(started_at)
            .bind(start_position_ms)
            .execute(&mut *tx)
            .await?;
            sqlx::query_scalar(
                "SELECT EXISTS (SELECT 1 FROM playback_segments
                                WHERE session_id = $1 AND id = $2 AND started_at = $3
                                  AND start_position_ms = $4)",
            )
            .bind(session_id)
            .bind(segment_id)
            .bind(started_at)
            .bind(start_position_ms)
            .fetch_one(&mut *tx)
            .await?
        }
        PlaybackEvent::SegmentUpdated {
            segment_id,
            observed_at,
            end_position_ms,
            ended,
        } => {
            sqlx::query(
                "UPDATE playback_segments
                 SET last_synced_at = $3, end_position_ms = $4,
                     ended_at = CASE WHEN $5 THEN $3 ELSE NULL END
                 WHERE session_id = $1 AND id = $2
                   AND ((ended_at IS NULL AND last_synced_at <= $3 AND end_position_ms <= $4)
                        OR ($5 AND ended_at = $3 AND end_position_ms = $4))",
            )
            .bind(session_id)
            .bind(segment_id)
            .bind(observed_at)
            .bind(end_position_ms)
            .bind(ended)
            .execute(&mut *tx)
            .await?
            .rows_affected()
                == 1
        }
        PlaybackEvent::SessionEnded {
            ended_at,
            is_completed,
        } => {
            sqlx::query(
                "UPDATE playback_sessions
                 SET ended_at = $2, is_completed = $3
                 WHERE id = $1
                   AND ((ended_at IS NULL AND started_at <= $2 AND NOT EXISTS (
                            SELECT 1 FROM playback_segments
                            WHERE session_id = $1 AND (ended_at IS NULL OR ended_at > $2)
                        ))
                        OR (ended_at = $2 AND is_completed = $3))",
            )
            .bind(session_id)
            .bind(ended_at)
            .bind(is_completed)
            .execute(&mut *tx)
            .await?
            .rows_affected()
                == 1
        }
    };

    tx.commit().await?;
    Ok(applied)
}
