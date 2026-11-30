use super::*;
use crate::models::context::SaveContextRequest;
use crate::models::goal::Goal;
use crate::repositories::context_repository;
use sqlx::postgres::PgPoolOptions;

async fn create_context(pool: &PgPool, title: &str) -> i32 {
    context_repository::create_context(
        pool,
        &SaveContextRequest {
            title: title.into(),
            icon: None,
            color: None,
        },
    )
    .await
    .unwrap()
    .id
}

async fn load_goal(pool: &PgPool, goal_id: i32) -> Goal {
    context_repository::get_contexts(pool)
        .await
        .unwrap()
        .into_iter()
        .flat_map(|context| context.goals.0)
        .find(|goal| goal.entity_id == goal_id)
        .unwrap()
}

async fn set_contexts(pool: &PgPool, entity_id: i32, contexts: &[i32]) -> Result<(), sqlx::Error> {
    let mut connection = pool.acquire().await?;
    context_repository::set_entity_contexts(&mut connection, entity_id, contexts).await
}

#[tokio::test]
#[ignore = "requires PostgreSQL via MISA_TEST_DATABASE_URL"]
async fn goal_relations_follow_entity_lifecycle() {
    let url = std::env::var("MISA_TEST_DATABASE_URL").unwrap();
    let pool = PgPoolOptions::new()
        .max_connections(1)
        .connect(&url)
        .await
        .unwrap();
    // Use the consolidated schema in temporary tables on this connection.
    let (schema, _) = include_str!("../../../database.sql")
        .split_once("CREATE TABLE entity_fields")
        .unwrap();
    sqlx::raw_sql(sqlx::AssertSqlSafe(
        schema.replace("CREATE TABLE ", "CREATE TEMP TABLE "),
    ))
    .execute(&pool)
    .await
    .unwrap();

    let context_a = create_context(&pool, "A").await;
    let context_b = create_context(&pool, "B").await;
    let goal = SaveGoalRequest {
        name: "Ziel".into(),
        description: None,
        deadline: None,
    };
    let a1 = create_goal(&pool, context_a, &goal).await.unwrap().unwrap();
    let a2 = create_goal(&pool, context_a, &goal).await.unwrap().unwrap();
    let b1 = create_goal(&pool, context_b, &goal).await.unwrap().unwrap();
    let (task_id, idea_id) = {
        let mut connection = pool.acquire().await.unwrap();
        (
            entity_repository::create_entity(&mut connection, EntityType::SystemTask)
                .await
                .unwrap(),
            entity_repository::create_entity(&mut connection, EntityType::Idea)
                .await
                .unwrap(),
        )
    };
    set_contexts(&pool, task_id, &[context_a]).await.unwrap();
    assert!(
        set_contexts(&pool, task_id, &[context_a, context_b])
            .await
            .is_err()
    );
    assert!(!link_entity(&pool, b1, task_id).await.unwrap());
    assert!(link_entity(&pool, a1, task_id).await.unwrap());
    assert!(link_entity(&pool, a1, task_id).await.unwrap());
    assert!(link_entity(&pool, a2, task_id).await.unwrap());
    assert_eq!(load_goal(&pool, a1).await.entity_ids, [task_id]);
    assert_eq!(load_goal(&pool, a2).await.entity_ids, [task_id]);

    assert!(set_goal_completion(&pool, a1, true).await.unwrap());
    let completed = load_goal(&pool, a1).await;
    assert!(completed.completed_at.is_some());
    assert_eq!(completed.entity_ids, [task_id]);
    assert!(set_goal_completion(&pool, a1, false).await.unwrap());
    let reopened = load_goal(&pool, a1).await;
    assert!(reopened.completed_at.is_none());
    assert_eq!(reopened.entity_ids, [task_id]);

    set_contexts(&pool, task_id, &[context_b]).await.unwrap();
    assert_eq!(load_goal(&pool, a1).await.entity_ids, [task_id]);
    assert!(link_entity(&pool, b1, task_id).await.unwrap());
    set_contexts(&pool, task_id, &[]).await.unwrap();
    assert_eq!(load_goal(&pool, a1).await.entity_ids, [task_id]);
    assert_eq!(load_goal(&pool, b1).await.entity_ids, [task_id]);
    unlink_entity(&pool, a1, task_id).await.unwrap();
    assert!(load_goal(&pool, a1).await.entity_ids.is_empty());
    assert_eq!(load_goal(&pool, a2).await.entity_ids, [task_id]);

    set_contexts(&pool, task_id, &[context_b]).await.unwrap();
    assert!(
        context_repository::delete_context(&pool, context_b)
            .await
            .unwrap()
    );
    let remaining: Vec<i32> = sqlx::query_scalar(
        "SELECT source_entity_id FROM entity_relations WHERE target_entity_id = $1",
    )
    .bind(task_id)
    .fetch_all(&pool)
    .await
    .unwrap();
    assert_eq!(remaining, [a2]);

    {
        let mut connection = pool.acquire().await.unwrap();
        entity_relation_repository::link(
            &mut connection,
            task_id,
            idea_id,
            EntityRelationType::Contains,
        )
        .await
        .unwrap();
    }
    unlink_entity(&pool, task_id, idea_id).await.unwrap();
    let non_goal_link: bool = sqlx::query_scalar(
        "SELECT EXISTS (SELECT 1 FROM entity_relations WHERE source_entity_id = $1 AND target_entity_id = $2)",
    )
    .bind(task_id)
    .bind(idea_id)
    .fetch_one(&pool)
    .await
    .unwrap();
    assert!(non_goal_link);

    sqlx::query("DELETE FROM entities WHERE id = $1")
        .bind(task_id)
        .execute(&pool)
        .await
        .unwrap();
    assert!(load_goal(&pool, a2).await.entity_ids.is_empty());
    let relation_count: i64 = sqlx::query_scalar("SELECT COUNT(*) FROM entity_relations")
        .fetch_one(&pool)
        .await
        .unwrap();
    assert_eq!(relation_count, 0);
}
