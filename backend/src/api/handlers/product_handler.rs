use crate::api::error::{ApiError, ApiResult};
use crate::api::response::IdResponse;
use crate::models::product::{
    AddShoppingListItem, CreateProductCategory, FoodItem, FoodItemFields, Product, ProductCategory, ProductFields,
    ProductImportPreview, SaveProduct, SaveProductCategory, SetShoppingListStatus,
    ShoppingListItem,
};
use crate::repositories::product_repository;
use crate::services::open_food_facts_client::{self, LookupError};
use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use sqlx::PgPool;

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

pub async fn list_products(State(pool): State<PgPool>) -> ApiResult<Json<Vec<Product>>> {
    Ok(Json(product_repository::list_products(&pool).await?))
}

pub async fn get_product(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<Json<Product>> {
    product_repository::get_product(&pool, id)
        .await?
        .map(Json)
        .ok_or(ApiError::NotFound)
}

pub async fn create_product(
    State(pool): State<PgPool>,
    Json(product): Json<SaveProduct>,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    validate_product(&pool, &product.fields).await?;
    let id = product_repository::create_product(&pool, &product)
        .await
        .map_err(product_write_error)?;
    Ok((StatusCode::CREATED, Json(IdResponse { id })))
}

pub async fn update_product(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(product): Json<SaveProduct>,
) -> ApiResult<StatusCode> {
    validate_product(&pool, &product.fields).await?;
    let updated = product_repository::update_product(&pool, id, &product)
        .await
        .map_err(product_write_error)?;
    no_content(updated)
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

pub async fn get_food_item(
    State(pool): State<PgPool>,
    Path(product_id): Path<i32>,
) -> ApiResult<Json<FoodItem>> {
    product_repository::get_food_item(&pool, product_id)
        .await?
        .map(Json)
        .ok_or(ApiError::NotFound)
}

pub async fn save_food_item(
    State(pool): State<PgPool>,
    Path(product_id): Path<i32>,
    Json(food_item): Json<FoodItemFields>,
) -> ApiResult<(StatusCode, Json<IdResponse>)> {
    let (id, created) = product_repository::save_food_item(&pool, product_id, &food_item)
        .await
        .map_err(product_write_error)?
        .ok_or(ApiError::NotFound)?;
    let status = if created {
        StatusCode::CREATED
    } else {
        StatusCode::OK
    };
    Ok((status, Json(IdResponse { id })))
}

pub async fn delete_food_item(
    State(pool): State<PgPool>,
    Path(product_id): Path<i32>,
) -> ApiResult<StatusCode> {
    no_content(product_repository::delete_food_item(&pool, product_id).await?)
}

pub async fn import_preview(Path(gtin): Path<String>) -> ApiResult<Json<ProductImportPreview>> {
    if !valid_gtin(&gtin) {
        return Err(ApiError::BadRequest);
    }
    open_food_facts_client::lookup(&gtin)
        .await
        .map(Json)
        .map_err(|error| match error {
            LookupError::NotFound => ApiError::NotFound,
            LookupError::Upstream => ApiError::BadGateway,
        })
}

async fn validate_product(pool: &PgPool, product: &ProductFields) -> ApiResult<()> {
    if product.name.trim().is_empty()
        || product
            .gtin
            .as_deref()
            .is_some_and(|gtin| !valid_gtin(gtin))
        || product
            .rating
            .is_some_and(|rating| !(1..=5).contains(&rating))
    {
        return Err(ApiError::BadRequest);
    }
    if let Some(image_id) = product.image_id
        && !product_repository::image_exists(pool, image_id).await?
    {
        return Err(ApiError::BadRequest);
    }
    Ok(())
}

fn valid_gtin(gtin: &str) -> bool {
    matches!(gtin.len(), 8 | 12 | 13 | 14) && gtin.bytes().all(|byte| byte.is_ascii_digit())
}

fn no_content(changed: bool) -> ApiResult<StatusCode> {
    if changed {
        Ok(StatusCode::NO_CONTENT)
    } else {
        Err(ApiError::NotFound)
    }
}

fn product_write_error(error: sqlx::Error) -> ApiError {
    if let sqlx::Error::Database(database_error) = &error {
        if database_error.is_unique_violation() {
            return ApiError::Conflict;
        }
        if database_error.is_foreign_key_violation()
            || database_error.code().as_deref() == Some("22003")
        {
            return ApiError::BadRequest;
        }
    }
    error.into()
}
