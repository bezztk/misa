use super::*;
use crate::api::{error::ApiError, handlers::task_handler};
use crate::models::context::SaveContextRequest;
use crate::models::goal::Goal;
use crate::models::system_task::{CreateTaskRequest, TaskContextsRequest};
use crate::repositories::{context_repository, domain_repository, task_repository};
use axum::{
    Json,
    extract::{Path, State},
    http::StatusCode,
};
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

async fn test_pool() -> PgPool {
    let url = std::env::var("MISA_TEST_DATABASE_URL").unwrap();
    let pool = PgPoolOptions::new()
        .max_connections(1)
        .connect(&url)
        .await
        .unwrap();
    // Use the consolidated schema in temporary tables on this connection.
    let schema =
        include_str!("../../../database.sql").replace("CREATE TABLE ", "CREATE TEMP TABLE ");
    sqlx::raw_sql(sqlx::AssertSqlSafe(schema))
        .execute(&pool)
        .await
        .unwrap();
    pool
}

#[tokio::test]
#[ignore = "requires PostgreSQL via MISA_TEST_DATABASE_URL"]
async fn goal_relations_follow_entity_lifecycle() {
    let pool = test_pool().await;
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
    let task_id = task_repository::create_task(&pool, "Aufgabe", &[], 1, None, None)
        .await
        .unwrap();
    let idea_id = {
        let mut connection = pool.acquire().await.unwrap();
        entity_repository::create_entity(&mut connection, EntityType::Idea)
            .await
            .unwrap()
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

async fn task_contexts(pool: &PgPool, task_id: i32) -> Vec<i32> {
    task_repository::get_tasks(pool)
        .await
        .unwrap()
        .into_iter()
        .find(|task| task.id == task_id)
        .unwrap()
        .context_ids
}

#[tokio::test]
#[ignore = "requires PostgreSQL via MISA_TEST_DATABASE_URL"]
async fn domain_task_inherits_context_for_listing_and_goal_links() {
    let pool = test_pool().await;
    let context_a = create_context(&pool, "A").await;
    let context_b = create_context(&pool, "B").await;
    let goal = SaveGoalRequest {
        name: "Ziel".into(),
        description: None,
        deadline: None,
    };
    let goal_a = create_goal(&pool, context_a, &goal).await.unwrap().unwrap();
    let goal_b = create_goal(&pool, context_b, &goal).await.unwrap().unwrap();
    let node = domain_repository::create_root_domain_node(&pool, 1, "Aufschrieb")
        .await
        .unwrap()
        .unwrap();

    let mut task = CreateTaskRequest {
        name: "Verschachtelte Aufgabe".into(),
        context_ids: vec![context_b],
        priority_id: 1,
        domain_node_id: Some(node.id),
        due_at: None,
    };
    assert!(matches!(
        task_handler::create_task(State(pool.clone()), Json(task)).await,
        Err(ApiError::BadRequest)
    ));
    task = CreateTaskRequest {
        name: "Verschachtelte Aufgabe".into(),
        context_ids: vec![],
        priority_id: 1,
        domain_node_id: Some(node.id),
        due_at: None,
    };
    let (status, Json(created)) = task_handler::create_task(State(pool.clone()), Json(task))
        .await
        .unwrap();
    let task_id = created.id;
    assert_eq!(status, StatusCode::CREATED);
    assert!(task_contexts(&pool, task_id).await.is_empty());
    assert!(!link_entity(&pool, goal_a, task_id).await.unwrap());

    let assignment = Json(TaskContextsRequest {
        context_ids: vec![context_b],
    });
    assert!(matches!(
        task_handler::update_task_contexts(State(pool.clone()), Path(task_id), assignment).await,
        Err(ApiError::BadRequest)
    ));
    assert!(
        domain_repository::update_domain_node_context(&pool, node.id, Some(context_a))
            .await
            .unwrap()
    );
    assert_eq!(task_contexts(&pool, task_id).await, [context_a]);
    assert!(link_entity(&pool, goal_a, task_id).await.unwrap());

    // Old databases may still have a direct assignment before the cleanup migration.
    set_contexts(&pool, task_id, &[context_b]).await.unwrap();
    assert_eq!(task_contexts(&pool, task_id).await, [context_a]);
    assert!(!link_entity(&pool, goal_b, task_id).await.unwrap());
    set_contexts(&pool, task_id, &[]).await.unwrap();

    assert!(
        domain_repository::update_domain_node_context(&pool, node.id, Some(context_b))
            .await
            .unwrap()
    );
    assert_eq!(task_contexts(&pool, task_id).await, [context_b]);
    assert!(link_entity(&pool, goal_b, task_id).await.unwrap());
    assert!(
        domain_repository::update_domain_node_context(&pool, node.id, None)
            .await
            .unwrap()
    );
    assert!(task_contexts(&pool, task_id).await.is_empty());
    assert_eq!(load_goal(&pool, goal_a).await.entity_ids, [task_id]);
    assert_eq!(load_goal(&pool, goal_b).await.entity_ids, [task_id]);

    let standalone =
        task_repository::create_task(&pool, "Eigenständige Aufgabe", &[context_a], 1, None, None)
            .await
            .unwrap();
    let assignment = Json(TaskContextsRequest {
        context_ids: vec![context_b],
    });
    assert_eq!(
        task_handler::update_task_contexts(State(pool.clone()), Path(standalone), assignment)
            .await
            .unwrap(),
        StatusCode::NO_CONTENT
    );
    assert_eq!(task_contexts(&pool, standalone).await, [context_b]);

    let nested_assignments: i64 =
        sqlx::query_scalar("SELECT COUNT(*) FROM context_entities WHERE entity_id = $1")
            .bind(task_id)
            .fetch_one(&pool)
            .await
            .unwrap();
    assert_eq!(nested_assignments, 0);
}
