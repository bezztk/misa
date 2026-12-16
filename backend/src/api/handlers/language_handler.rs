use crate::api::error::{ApiError, ApiResult};
use crate::models::language::{
    Expression, ExpressionAssignment, ExpressionDetails, ExpressionInput, LanguageContextInput,
    LanguageData, MeaningInput, WORD_EXPRESSION_TYPE_ID,
};
use crate::repositories::language_repository;
use axum::Json;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use sqlx::PgPool;

pub async fn get_expressions(State(pool): State<PgPool>) -> ApiResult<Json<LanguageData>> {
    Ok(Json(language_repository::get_language_data(&pool).await?))
}

pub async fn get_expression(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<Json<ExpressionDetails>> {
    language_repository::get_expression(&pool, id)
        .await?
        .map(Json)
        .ok_or(ApiError::NotFound)
}

pub async fn get_related_expressions(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<Json<Vec<Expression>>> {
    Ok(Json(
        language_repository::get_related_expressions(&pool, id).await?,
    ))
}

pub async fn create_context(
    State(pool): State<PgPool>,
    Json(context): Json<LanguageContextInput>,
) -> ApiResult<StatusCode> {
    let name = context.name.trim();
    if name.is_empty() {
        return Err(ApiError::BadRequest);
    }
    language_repository::create_context(&pool, name).await?;
    Ok(StatusCode::CREATED)
}

pub async fn update_context(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(context): Json<LanguageContextInput>,
) -> ApiResult<StatusCode> {
    let name = context.name.trim();
    if name.is_empty() {
        return Err(ApiError::BadRequest);
    }
    change_status(language_repository::update_context(&pool, id, name).await?)
}

pub async fn delete_context(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<StatusCode> {
    match language_repository::delete_context(&pool, id).await {
        Ok(changed) => change_status(changed),
        Err(sqlx::Error::Database(error)) if error.is_foreign_key_violation() => {
            Err(ApiError::Conflict)
        }
        Err(error) => Err(error.into()),
    }
}

pub async fn create_meaning(
    State(pool): State<PgPool>,
    Json(meaning): Json<MeaningInput>,
) -> ApiResult<StatusCode> {
    let title = meaning.title.trim();
    if title.is_empty() {
        return Err(ApiError::BadRequest);
    }
    language_repository::create_meaning(&pool, meaning.context_id, title)
        .await
        .map_err(reference_error)?;
    Ok(StatusCode::CREATED)
}

pub async fn update_meaning(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(meaning): Json<MeaningInput>,
) -> ApiResult<StatusCode> {
    let title = meaning.title.trim();
    if title.is_empty() {
        return Err(ApiError::BadRequest);
    }
    change_status(
        language_repository::update_meaning(&pool, id, meaning.context_id, title)
            .await
            .map_err(reference_error)?,
    )
}

pub async fn delete_meaning(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<StatusCode> {
    change_status(language_repository::delete_meaning(&pool, id).await?)
}

pub async fn create_expression(
    State(pool): State<PgPool>,
    Json(input): Json<ExpressionInput>,
) -> ApiResult<StatusCode> {
    save_expression(&pool, None, input).await?;
    Ok(StatusCode::CREATED)
}

pub async fn update_expression(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(input): Json<ExpressionInput>,
) -> ApiResult<StatusCode> {
    save_expression(&pool, Some(id), input).await?;
    Ok(StatusCode::NO_CONTENT)
}

pub async fn update_expression_assignment(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
    Json(assignment): Json<ExpressionAssignment>,
) -> ApiResult<StatusCode> {
    change_status(
        language_repository::update_expression_assignment(&pool, id, assignment.meaning_id)
            .await
            .map_err(reference_error)?,
    )
}

pub async fn delete_expression(
    State(pool): State<PgPool>,
    Path(id): Path<i32>,
) -> ApiResult<StatusCode> {
    change_status(language_repository::delete_expression(&pool, id).await?)
}

async fn save_expression(
    pool: &PgPool,
    id: Option<i32>,
    mut input: ExpressionInput,
) -> ApiResult<()> {
    let fields = &mut input.fields;
    if input.new_meaning_title.is_some() != input.new_meaning_context_id.is_some() {
        return Err(ApiError::BadRequest);
    }
    if let Some(title) = &mut input.new_meaning_title {
        *title = title.trim().to_owned();
        if title.is_empty() || fields.meaning_id.is_some() {
            return Err(ApiError::BadRequest);
        }
    }

    if fields.expression_type_id == WORD_EXPRESSION_TYPE_ID {
        if fields.part_of_speech_id.is_none() {
            return Err(ApiError::BadRequest);
        }
    } else {
        fields.part_of_speech_id = None;
    }

    trim_optional(&mut fields.explanation);
    for (content, example, missing_translation) in [
        (
            &mut fields.de_content,
            &mut fields.de_example_sentence,
            &mut fields.de_no_direct_translation,
        ),
        (
            &mut fields.en_content,
            &mut fields.en_example_sentence,
            &mut fields.en_no_direct_translation,
        ),
        (
            &mut fields.tr_content,
            &mut fields.tr_example_sentence,
            &mut fields.tr_no_direct_translation,
        ),
    ] {
        trim_optional(content);
        trim_optional(example);
        if content.is_some() {
            *missing_translation = false;
        }
    }
    if fields.de_content.is_none() && fields.en_content.is_none() && fields.tr_content.is_none() {
        return Err(ApiError::BadRequest);
    }

    language_repository::save_expression(pool, id, &input)
        .await
        .map_err(reference_error)?
        .map(|_| ())
        .ok_or(ApiError::NotFound)
}

fn reference_error(error: sqlx::Error) -> ApiError {
    match error {
        sqlx::Error::Database(error) if error.is_foreign_key_violation() => ApiError::BadRequest,
        error => error.into(),
    }
}

fn trim_optional(value: &mut Option<String>) {
    *value = value.take().and_then(|text| {
        let trimmed = text.trim();
        (!trimmed.is_empty()).then(|| trimmed.to_owned())
    });
}

fn change_status(changed: bool) -> ApiResult<StatusCode> {
    if changed {
        Ok(StatusCode::NO_CONTENT)
    } else {
        Err(ApiError::NotFound)
    }
}
