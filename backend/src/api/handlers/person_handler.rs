use crate::api::error::{ApiError, ApiResult};
use crate::api::response::IdResponse;
use crate::models::entity::EntityType;
use crate::models::person::{Person, SavePersonRequest};
use crate::repositories::{entity_repository, person_repository};
use crate::services::tag_service;
use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use person_repository::SavePersonOutcome;
use sqlx::PgPool;

pub async fn list(State(pool): State<PgPool>) -> ApiResult<Json<Vec<Person>>> {
    let mut people = person_repository::list(&pool).await?;
    let appearances = people
        .iter_mut()
        .flat_map(|person| &mut person.tags.0)
        .map(|tag| &mut tag.appearance)
        .collect();
    tag_service::load_icons(&pool, appearances).await?;
    Ok(Json(people))
}

pub async fn create(
    State(pool): State<PgPool>,
    Json(person): Json<SavePersonRequest>,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    let id = save(&pool, None, person).await?;
    Ok((StatusCode::CREATED, Json(IdResponse { id })))
}

pub async fn update(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(person): Json<SavePersonRequest>,
) -> ApiResult<StatusCode> {
    save(&pool, Some(id), person).await?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn delete(State(pool): State<PgPool>, Path(id): Path<i32>) -> ApiResult<StatusCode> {
    if !entity_repository::delete_entity(&pool, id, EntityType::Person).await? {
        return Err(ApiError::NotFound);
    }
    Ok(StatusCode::NO_CONTENT)
}

async fn save(pool: &PgPool, id: Option<i32>, mut person: SavePersonRequest) -> ApiResult<i32> {
    let fields = &person.fields;
    if (fields.birth_date.is_some() && fields.birth_date_text.is_some())
        || (fields.death_date.is_some() && fields.death_date_text.is_some())
    {
        return Err(ApiError::BadRequest);
    }
    for account in &mut person.social_accounts {
        let platform = account.fields.platform.trim();
        if platform.is_empty() {
            return Err(ApiError::BadRequest);
        }
        account.fields.platform = platform.to_owned();
    }

    match person_repository::save(pool, id, &person).await {
        Ok(SavePersonOutcome::Saved(id)) => Ok(id),
        Ok(SavePersonOutcome::NotFound) => Err(ApiError::NotFound),
        Ok(SavePersonOutcome::InvalidAccount) => Err(ApiError::BadRequest),
        Err(sqlx::Error::Database(error)) if error.is_foreign_key_violation() => {
            Err(ApiError::BadRequest)
        }
        Err(error) => Err(error.into()),
    }
}
