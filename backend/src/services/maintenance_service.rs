use crate::repositories::{experiment_repository, flashcard_session_repository};
use crate::services::routine_execution_service;
use sqlx::PgPool;
use std::time::Duration;

pub async fn run(pool: PgPool) {
    let mut interval = tokio::time::interval(Duration::from_secs(5 * 60));

    loop {
        interval.tick().await;
        if let Err(error) = experiment_repository::finish_due(&pool, None).await {
            eprintln!("Could not end expired experiments: {error}");
        }
        if let Err(error) = flashcard_session_repository::end_sessions(&pool, None, true).await {
            eprintln!("Could not close inactive flashcard sessions: {error}");
        }
        if let Err(error) = routine_execution_service::generate_executions(&pool).await {
            eprintln!("Could not maintain routine executions: {error}");
        }
    }
}
