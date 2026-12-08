use crate::api::error::{ApiError, ApiResult};
use crate::api::response::IdResponse;
use crate::models::product::{
    AddShoppingListItem, CreateProductCategory, ProductCategory, ProductDetails, ProductFields,
    ProductSummary, SaveProductCategory, SaveProductSources, SetShoppingListStatus,
    ShoppingListItem,
};
use crate::repositories::product_repository;
use crate::services::media_asset_service;
use crate::validation::parse_http_url;
use axum::Json;
use axum::body::{Body, to_bytes};
use axum::extract::{Path, State};
use axum::http::{StatusCode, header};
use axum::response::{IntoResponse, Response};
use sqlx::PgPool;

const PRODUCT_IMAGE_MAX_BYTES: usize = 64 * 1024 * 1024;

pub async fn list_categories(State(pool): State<PgPool>) -> ApiResult<Json<Vec<ProductCategory>>> {
    Ok(Json(product_repository::list_categories(&pool).await?))
}

pub async fn create_category(
    State(pool): State<PgPool>,
    Json(category): Json<CreateProductCategory>,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    let name = category.name.trim();
    if name.is_empty() {
        return Err(ApiError::BadRequest);
    }
    let id = product_repository::create_category(&pool, name, category.parent_id)
        .await
        .map_err(|error| match &error {
            sqlx::Error::Database(database_error)
                if database_error.is_foreign_key_violation() || database_error.is_check_violation() =>
            {
                ApiError::BadRequest
            }
            _ => error.into(),
        })?;
    Ok((StatusCode::CREATED, Json(IdResponse { id })))
}

pub async fn update_category(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(category): Json<SaveProductCategory>,
) -> ApiResult<StatusCode> {
    let name = category.name.trim();
    if name.is_empty() {
        return Err(ApiError::BadRequest);
    }
    no_content(product_repository::update_category(&pool, id, name).await?)
}

pub async fn delete_category(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<StatusCode> {
    match product_repository::delete_category(&pool, id).await {
        Ok(deleted) => no_content(deleted),
        Err(sqlx::Error::Database(error)) if error.is_foreign_key_violation() => {
            Err(ApiError::Conflict)
        }
        Err(error) => Err(error.into()),
    }
}

pub async fn list_products(State(pool): State<PgPool>) -> ApiResult<Json<Vec<ProductSummary>>> {
    Ok(Json(product_repository::list_products(&pool).await?))
}

pub async fn get_product(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<Json<ProductDetails>> {
    product_repository::get_product(&pool, id)
        .await?
        .map(Json)
        .ok_or(ApiError::NotFound)
}

pub async fn create_product(
    State(pool): State<PgPool>,
    Json(product): Json<ProductFields>,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    validate_product(&product)?;
    let id = product_repository::create_product(&pool, &product)
        .await
        .map_err(product_write_error)?;
    Ok((StatusCode::CREATED, Json(IdResponse { id })))
}

pub async fn update_product(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(product): Json<ProductFields>,
) -> ApiResult<StatusCode> {
    validate_product(&product)?;
    let updated = product_repository::update_product(&pool, id, &product)
        .await
        .map_err(product_write_error)?;
    no_content(updated)
}

pub async fn update_product_sources(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(mut changes): Json<SaveProductSources>,
) -> ApiResult<StatusCode> {
    validate_sources(&mut changes)?;
    let updated = product_repository::update_product_sources(&pool, id, &changes)
        .await
        .map_err(product_write_error)?;
    no_content(updated)
}

pub async fn upload_product_image(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    body: Body,
) -> ApiResult<StatusCode> {
    let data = to_bytes(body, PRODUCT_IMAGE_MAX_BYTES)
        .await
        .map_err(|_| ApiError::BadRequest)?;
    let image = data.clone();
    tokio::task::spawn_blocking(move || media_asset_service::product_image(image, true))
        .await
        .map_err(ApiError::internal)??;
    no_content(product_repository::set_image(&pool, id, Some(&data)).await?)
}

pub async fn get_product_image(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<Response> {
    serve_product_image(&pool, id, false).await
}

pub async fn get_product_thumbnail(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<Response> {
    serve_product_image(&pool, id, true).await
}

async fn serve_product_image(pool: &PgPool, id: i32, thumbnail: bool) -> ApiResult<Response> {
    let data = product_repository::get_image(pool, id)
        .await?
        .ok_or(ApiError::NotFound)?;
    let (mime_type, image) =
        tokio::task::spawn_blocking(move || media_asset_service::product_image(data.into(), thumbnail))
            .await
            .map_err(ApiError::internal)??;
    Ok(([(header::CONTENT_TYPE, mime_type)], image).into_response())
}

pub async fn delete_product_image(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<StatusCode> {
    no_content(product_repository::set_image(&pool, id, None).await?)
}

pub async fn delete_product(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<StatusCode> {
    match product_repository::delete_product(&pool, id).await {
        Ok(deleted) => no_content(deleted),
        Err(sqlx::Error::Database(error)) if error.is_foreign_key_violation() => {
            Err(ApiError::Conflict)
        }
        Err(error) => Err(error.into()),
    }
}

pub async fn list_shopping_items(
    State(pool): State<PgPool>,
) -> ApiResult<Json<Vec<ShoppingListItem>>> {
    Ok(Json(product_repository::list_shopping_items(&pool).await?))
}

pub async fn add_shopping_item(
    State(pool): State<PgPool>,
    Json(item): Json<AddShoppingListItem>,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    let id = product_repository::add_shopping_item(&pool, item.product_id)
        .await
        .map_err(product_write_error)?;
    Ok((StatusCode::CREATED, Json(IdResponse { id })))
}

pub async fn finish_shopping_item(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(item): Json<SetShoppingListStatus>,
) -> ApiResult<StatusCode> {
    if !matches!(item.status, 1 | 2) {
        return Err(ApiError::BadRequest);
    }
    no_content(product_repository::finish_shopping_item(&pool, id, item.status).await?)
}

fn validate_product(fields: &ProductFields) -> ApiResult<()> {
    if fields.name.trim().is_empty()
        || fields
            .rating
            .is_some_and(|rating| !(1..=5).contains(&rating))
    {
        return Err(ApiError::BadRequest);
    }
    Ok(())
}

fn validate_sources(changes: &mut SaveProductSources) -> ApiResult<()> {
    let trim = |value: &Option<String>| {
        value
            .as_deref()
            .map(str::trim)
            .filter(|text| !text.is_empty())
            .map(str::to_owned)
    };
    for source in &mut changes.source_changes {
        source.name = trim(&source.name);
        source.url = trim(&source.url);
        if (source.name.is_none() && source.url.is_none())
            || source
                .url
                .as_deref()
                .is_some_and(|url| parse_http_url(url).is_none())
            || source
                .price
                .as_deref()
                .is_some_and(|price| !valid_decimal(price))
        {
            return Err(ApiError::BadRequest);
        }
    }
    Ok(())
}

fn valid_decimal(value: &str) -> bool {
    let mut parts = value.strip_prefix('-').unwrap_or(value).split('.');
    let digits = |part: &str| !part.is_empty() && part.bytes().all(|byte| byte.is_ascii_digit());
    parts.next().is_some_and(digits) && parts.next().is_none_or(digits) && parts.next().is_none()
}

fn no_content(changed: bool) -> ApiResult<StatusCode> {
    if changed {
        Ok(StatusCode::NO_CONTENT)
    } else {
        Err(ApiError::NotFound)
    }
}

fn product_write_error(error: sqlx::Error) -> ApiError {
    if matches!(error, sqlx::Error::RowNotFound) {
        return ApiError::Conflict;
    }
    if let sqlx::Error::Database(database_error) = &error {
        if database_error.is_foreign_key_violation()
            || database_error.code().as_deref() == Some("22003")
        {
            return ApiError::BadRequest;
        }
    }
    error.into()
}
