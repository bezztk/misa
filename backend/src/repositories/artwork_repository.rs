use sqlx::{PgExecutor, PgPool};

use crate::models::artwork::ArtworkFields;

pub async fn get(pool: &PgPool, id: i32) -> Result<Option<ArtworkFields>, sqlx::Error> {
    sqlx::query_as(
        "SELECT artworks.title, description, creation_date_text, location, collection, artwork_type, medium,
                media_assets.source_url, image_rights, person_id
         FROM artworks JOIN media_assets ON media_assets.entity_id = artworks.media_asset_id
         WHERE artworks.media_asset_id = $1",
    )
    .bind(id)
    .fetch_optional(pool)
    .await
}

pub async fn save(
    executor: impl PgExecutor<'_>,
    id: i32,
    fields: &ArtworkFields,
    create: bool,
) -> Result<bool, sqlx::Error> {
    let statement = if create {
        "WITH asset AS (
             UPDATE media_assets SET source_url = $11 WHERE entity_id = $1 RETURNING entity_id
         )
         INSERT INTO artworks (media_asset_id, title, description, creation_date_text, location,
                               collection, artwork_type, medium, image_rights, person_id)
         SELECT entity_id, $2, $3, $4, $5, $6, $7, $8, $9, $10 FROM asset"
    } else {
        "WITH asset AS (
             UPDATE media_assets SET source_url = $11
             WHERE entity_id = $1 AND EXISTS (SELECT 1 FROM artworks WHERE media_asset_id = $1)
             RETURNING entity_id
         )
         UPDATE artworks SET title = $2, description = $3, creation_date_text = $4, location = $5,
             collection = $6, artwork_type = $7, medium = $8, image_rights = $9, person_id = $10
         FROM asset WHERE artworks.media_asset_id = asset.entity_id"
    };
    let updated = sqlx::query(statement)
        .bind(id)
        .bind(&fields.title)
        .bind(&fields.description)
        .bind(&fields.creation_date_text)
        .bind(&fields.location)
        .bind(&fields.collection)
        .bind(&fields.artwork_type)
        .bind(&fields.medium)
        .bind(&fields.image_rights)
        .bind(fields.person_id)
        .bind(&fields.source_url)
        .execute(executor)
        .await?;
    Ok(updated.rows_affected() != 0)
}
