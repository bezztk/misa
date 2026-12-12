use crate::api::error::{ApiError, ApiResult};
use crate::models::dance::{DanceCard, DanceDetails, DanceFields, DanceGenre, DanceMasteryLevel};
use crate::repositories::dance_repository;
use crate::services::{dance_thumbnail_service, media_asset_service};
use axum::Json;
use axum::extract::{Path, Query, State};
use axum::http::{StatusCode, header};
use axum::response::{IntoResponse, Response};
use serde::Deserialize;
use sqlx::PgPool;

#[derive(Deserialize)]
pub struct CardFilter {
    genre_id: Option<i32>,
}

pub async fn genres(State(pool): State<PgPool>) -> ApiResult<Json<Vec<DanceGenre>>> {
    Ok(Json(dance_repository::genres(&pool).await?))
}

pub async fn mastery_levels(State(pool): State<PgPool>) -> ApiResult<Json<Vec<DanceMasteryLevel>>> {
    Ok(Json(dance_repository::mastery_levels(&pool).await?))
}

pub async fn cards(
    State(pool): State<PgPool>,
    Query(filter): Query<CardFilter>,
) -> ApiResult<Json<Vec<DanceCard>>> {
    let cards = dance_repository::cards(&pool, filter.genre_id).await?;
    for card in &cards {
        if !card.has_thumbnail && card.has_front_video {
            dance_thumbnail_service::start(&pool, card.entity_id);
        }
    }
    Ok(Json(cards))
}

pub async fn thumbnail(
    State(pool): State<PgPool>,
    Path(entity_id): Path<i32>,
) -> ApiResult<Response> {
    let mut data = dance_thumbnail_service::read(&pool, entity_id).await?;
    if data.is_none() {
        let mut job = dance_thumbnail_service::start(&pool, entity_id);
        if job.wait_for(|ready| *ready).await.is_ok() {
            data = dance_thumbnail_service::read(&pool, entity_id).await?;
        }
    }
    let data = data.ok_or(ApiError::NotFound)?;
    Ok((
        [(header::CONTENT_TYPE, media_asset_service::WEBP_MIME_TYPE)],
        data,
    )
        .into_response())
}

pub async fn details(
    State(pool): State<PgPool>,
    Path(entity_id): Path<i32>,
) -> ApiResult<Json<DanceDetails>> {
    dance_repository::details(&pool, entity_id)
        .await?
        .map(Json)
        .ok_or(ApiError::NotFound)
}

pub async fn update(
    State(pool): State<PgPool>,
    Path(entity_id): Path<i32>,
    Json(fields): Json<DanceFields>,
) -> ApiResult<StatusCode> {
    match dance_repository::update(&pool, entity_id, &fields).await {
        Ok(true) => Ok(StatusCode::NO_CONTENT),
        Ok(false) => Err(ApiError::NotFound),
        Err(sqlx::Error::Database(error)) if error.is_foreign_key_violation() => {
            Err(ApiError::BadRequest)
        }
        Err(error) => Err(error.into()),
    }
}
