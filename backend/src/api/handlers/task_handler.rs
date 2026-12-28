use crate::api::error::{ApiError, ApiResult};
use crate::api::response::IdResponse;
use crate::models::entity::EntityRelationType;
use crate::models::system_task::{
    CreateTaskRelationRequest, CreateTaskRequest, TaskContextsRequest, TaskField, TaskFieldUpdate,
    TaskFieldUpdateRequest, TaskListItem, TaskRelation, TaskRelationTarget, TaskRelationType,
};
use crate::repositories::context_repository::ContextAssignmentUpdate;
use crate::repositories::task_repository::{self, CreateTaskRelationResult, TaskFieldUpdateResult};
use crate::validation::valid_name;
use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use axum::response::{IntoResponse, Response};
use serde_json::json;
use sqlx::PgPool;

pub async fn get_tasks(State(pool): State<PgPool>) -> ApiResult<Json<Vec<TaskListItem>>> {
    Ok(Json(task_repository::get_tasks(&pool).await?))
}

pub async fn get_task_relations(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<Json<Vec<TaskRelation>>> {
    Ok(Json(task_repository::get_task_relations(&pool, id).await?))
}

pub async fn create_task_relation(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(payload): Json<CreateTaskRelationRequest>,
) -> ApiResult<StatusCode> {
    let other_id = payload.target_id;
    if id == other_id
        || (payload.target_kind == TaskRelationTarget::Person
            && payload.relation_type_id != TaskRelationType::RelatesTo as i32)
    {
        return Err(ApiError::BadRequest);
    }

    let (source_id, target_id, relation_type) = match payload.relation_type_id {
        kind if kind == TaskRelationType::PartOf as i32 => {
            (other_id, id, EntityRelationType::Contains)
        }
        kind if kind == TaskRelationType::DependsOn as i32 => {
            (id, other_id, EntityRelationType::DependsOn)
        }
        kind if kind == TaskRelationType::ShouldFollow as i32 => {
            (id, other_id, EntityRelationType::ShouldFollow)
        }
        kind if kind == TaskRelationType::RelatesTo as i32 => (
            id.min(other_id),
            id.max(other_id),
            EntityRelationType::RelatesTo,
        ),
        _ => return Err(ApiError::BadRequest),
    };

    match task_repository::create_task_relation(
        &pool,
        id,
        source_id,
        target_id,
        payload.target_kind,
        relation_type,
    )
    .await?
    {
        CreateTaskRelationResult::Created => Ok(StatusCode::CREATED),
        CreateTaskRelationResult::NotFound => Err(ApiError::NotFound),
        CreateTaskRelationResult::Duplicate => Err(ApiError::Conflict),
    }
}

pub async fn delete_task_relation(
    State(pool): State<PgPool>,
    Path((task_id, relation_id)): Path<(i32, i32)>,
) -> ApiResult<StatusCode> {
    if !task_repository::delete_task_relation(&pool, task_id, relation_id).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn create_task(
    State(pool): State<PgPool>,
    Json(payload): Json<CreateTaskRequest>,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    if !valid_name(&payload.name, 150)
        || (payload.domain_node_id.is_some() && !payload.context_ids.is_empty())
    {
        return Err(ApiError::BadRequest);
    }

    let id = task_repository::create_task(
        &pool,
        payload.name.trim(),
        &payload.context_ids,
        &payload.ratings,
        payload.domain_node_id,
        payload.due_at,
    )
    .await
    .map_err(|error| {
        match error
            .as_database_error()
            .and_then(|error| error.constraint())
        {
            Some("entities_importance_id_fkey" | "entities_urgency_id_fkey") => {
                ApiError::BadRequest
            }
            _ => error.into(),
        }
    })?;

    Ok((StatusCode::CREATED, Json(IdResponse { id })))
}

pub async fn update_task_contexts(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(payload): Json<TaskContextsRequest>,
) -> ApiResult<StatusCode> {
    match task_repository::update_task_contexts(&pool, id, &payload.context_ids, &payload.goal_ids)
        .await?
    {
        ContextAssignmentUpdate::Updated => Ok(StatusCode::NO_CONTENT),
        ContextAssignmentUpdate::NotFound => Err(ApiError::NotFound),
        ContextAssignmentUpdate::InvalidGoal => Err(ApiError::BadRequest),
    }
}

pub async fn update_task_field(
    State(pool): State<PgPool>,
    Path((id, field_id)): Path<(i32, i32)>,
    Json(payload): Json<TaskFieldUpdateRequest>,
) -> ApiResult<Response> {
    let field = TaskField::try_from(field_id).map_err(|_| ApiError::BadRequest)?;
    let update = match field {
        TaskField::Name => {
            let name = serde_json::from_value::<String>(payload.value)
                .map_err(|_| ApiError::BadRequest)?;
            if !valid_name(&name, 150) {
                return Err(ApiError::BadRequest);
            }
            TaskFieldUpdate::Name(name.trim().to_string())
        }
        TaskField::StateId => TaskFieldUpdate::StateId(
            serde_json::from_value(payload.value).map_err(|_| ApiError::BadRequest)?,
        ),
        TaskField::DueAt => TaskFieldUpdate::DueAt(
            serde_json::from_value(payload.value).map_err(|_| ApiError::BadRequest)?,
        ),
    };

    match task_repository::update_task_field(&pool, id, update).await? {
        TaskFieldUpdateResult::Updated => Ok(StatusCode::NO_CONTENT.into_response()),
        TaskFieldUpdateResult::Completed(name) => {
            Ok(Json(json!({"completed_task_name": name})).into_response())
        }
        TaskFieldUpdateResult::NotFound => Err(ApiError::NotFound),
        TaskFieldUpdateResult::Blocked => Err(ApiError::Conflict),
    }
}

pub async fn delete_task(State(pool): State<PgPool>, Path(id): Path<i32>) -> ApiResult<StatusCode> {
    if !task_repository::delete_task(&pool, id).await? {
        return Err(ApiError::NotFound);
    }

    Ok(StatusCode::NO_CONTENT)
}
