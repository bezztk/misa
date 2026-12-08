use crate::api::error::{ApiError, ApiResult};
use crate::api::response::IdResponse;
use crate::models::purchase_decision::{
    FinishPurchaseDecision, PurchaseDecision, SavePurchaseDecision,
};
use crate::repositories::purchase_decision_repository as repository;
use axum::{Json, extract::Path, extract::State, http::StatusCode};
use sqlx::PgPool;

pub async fn list(State(pool): State<PgPool>) -> ApiResult<Json<Vec<PurchaseDecision>>> {
    Ok(Json(repository::list(&pool).await?))
}

pub async fn create(
    State(pool): State<PgPool>,
    Json(decision): Json<SavePurchaseDecision>,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    let name = decision.name.trim();
    if name.is_empty() {
        return Err(ApiError::BadRequest);
    }
    let id = repository::create(&pool, name, decision.description.as_deref()).await?;
    Ok((StatusCode::CREATED, Json(IdResponse { id })))
}

pub async fn update(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(decision): Json<SavePurchaseDecision>,
) -> ApiResult<StatusCode> {
    let name = decision.name.trim();
    if name.is_empty() {
        return Err(ApiError::BadRequest);
    }
    if !repository::update(&pool, id, name, decision.description.as_deref()).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn finish(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(decision): Json<FinishPurchaseDecision>,
) -> ApiResult<StatusCode> {
    if !matches!(decision.status, 1 | 2) {
        return Err(ApiError::BadRequest);
    }
    if !repository::finish(&pool, id, decision.status).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn delete(State(pool): State<PgPool>, Path(id): Path<i32>) -> ApiResult<StatusCode> {
    if !repository::delete(&pool, id).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

pub async fn add_product(
    State(pool): State<PgPool>,
    Path((id, product_id)): Path<(i32, i32)>,
) -> ApiResult<StatusCode> {
    match repository::add_product(&pool, id, product_id).await {
        Ok(()) => Ok(StatusCode::NO_CONTENT),
        Err(sqlx::Error::Database(error)) if error.is_foreign_key_violation() => {
            Err(ApiError::NotFound)
        }
        Err(error) => Err(error.into()),
    }
}

pub async fn remove_product(
    State(pool): State<PgPool>,
    Path((id, product_id)): Path<(i32, i32)>,
) -> ApiResult<StatusCode> {
    repository::remove_product(&pool, id, product_id).await?;
    Ok(StatusCode::NO_CONTENT)
}
