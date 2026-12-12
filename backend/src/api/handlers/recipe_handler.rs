use axum::Json;
use axum::extract::{Path, Query, State};
use axum::http::StatusCode;
use serde::Deserialize;
use sqlx::PgPool;

use crate::api::error::{ApiError, ApiResult};
use crate::api::response::IdResponse;
use crate::models::recipe::{RecipeDetails, RecipeListEntry, SaveRecipe};
use crate::repositories::recipe_repository as repository;
use crate::validation::valid_name;

#[derive(Deserialize)]
pub struct RecipeQuery {
    query: Option<String>,
}

pub async fn list(
    State(pool): State<PgPool>,
    Query(params): Query<RecipeQuery>,
) -> ApiResult<Json<Vec<RecipeListEntry>>> {
    let query = params
        .query
        .as_deref()
        .map(str::trim)
        .filter(|query| !query.is_empty());
    Ok(Json(repository::list(&pool, query).await?))
}

pub async fn details(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<Json<RecipeDetails>> {
    Ok(Json(repository::details(&pool, id).await?))
}

fn validate(recipe: &SaveRecipe) -> ApiResult<()> {
    if !valid_name(recipe.name.trim(), 150)
        || recipe.servings < 1
        || recipe
            .ingredients
            .iter()
            .any(|ingredient| !ingredient.weight_g.is_finite() || ingredient.weight_g <= 0.0)
    {
        return Err(ApiError::BadRequest);
    }
    Ok(())
}

pub async fn create(
    State(pool): State<PgPool>,
    Json(recipe): Json<SaveRecipe>,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    validate(&recipe)?;
    let id = repository::save(&pool, None, &recipe).await?;
    Ok((StatusCode::CREATED, Json(IdResponse { id })))
}

pub async fn update(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(recipe): Json<SaveRecipe>,
) -> ApiResult<StatusCode> {
    validate(&recipe)?;
    repository::save(&pool, Some(id), &recipe).await?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn delete(State(pool): State<PgPool>, Path(id): Path<i32>) -> ApiResult<StatusCode> {
    if !repository::delete(&pool, id).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}
