use crate::api::error::{ApiError, ApiResult};
use crate::models::media_asset::IconAppearance;
use crate::models::tag::{SaveTagRequest, TagAppearance};
use crate::services::media_asset_service;
use base64::{Engine as _, engine::general_purpose::STANDARD};
use sqlx::PgPool;
use std::collections::{HashMap, hash_map::Entry};

pub async fn validate_tag(pool: &PgPool, tag: &SaveTagRequest) -> ApiResult<()> {
    if tag.name.trim().is_empty()
        || tag.color.as_deref().is_some_and(|color| {
            !color.strip_prefix('#').is_some_and(|hex| {
                hex.len() == 6 && hex.bytes().all(|byte| byte.is_ascii_hexdigit())
            })
        })
    {
        return Err(ApiError::BadRequest);
    }

    media_asset_service::validate_icon_appearance(
        pool,
        &IconAppearance {
            icon_id: tag.icon_id,
            icon_color: None,
        },
    )
    .await
}

pub async fn load_icons(pool: &PgPool, appearances: Vec<&mut TagAppearance>) -> ApiResult<()> {
    let mut icons = HashMap::new();
    for appearance in appearances {
        if let Some(id) = appearance.icon_id {
            let icon = match icons.entry(id) {
                Entry::Occupied(entry) => entry.into_mut(),
                Entry::Vacant(entry) => {
                    let icon = media_asset_service::read_icon(pool, Some(id))
                        .await?
                        .map(|bytes| STANDARD.encode(bytes));
                    entry.insert(icon)
                }
            };
            appearance.icon = icon.clone();
        }
    }
    Ok(())
}
