use sqlx::{PgExecutor, PgPool};

use crate::models::artwork::ArtworkFields;

pub async fn get(pool: &PgPool, id: i32) -> Result<Option<ArtworkFields>, sqlx::Error> {
    sqlx::query_as(
        "SELECT title, description, creation_date_text, location, collection, artwork_type, medium,
                source_url, image_rights, person_id FROM artworks WHERE media_asset_id = $1",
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
        "INSERT INTO artworks (media_asset_id, title, description, creation_date_text, location,
                                collection, artwork_type, medium, source_url, image_rights, person_id)
         VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11)"
    } else {
        "UPDATE artworks SET title = $2, description = $3, creation_date_text = $4, location = $5,
             collection = $6, artwork_type = $7, medium = $8, source_url = $9, image_rights = $10,
             person_id = $11 WHERE media_asset_id = $1"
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
        .bind(&fields.source_url)
        .bind(&fields.image_rights)
        .bind(fields.person_id)
        .execute(executor)
        .await?;
    Ok(updated.rows_affected() != 0)
}
