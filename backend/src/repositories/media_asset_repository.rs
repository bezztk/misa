use sqlx::{PgConnection, PgPool, Postgres, QueryBuilder};

use crate::models::media_asset::{AssetFilter, MediaAlbum, MediaAsset, NewMediaAsset};

const PAGE_SIZE: usize = 96;

pub async fn list(
    pool: &PgPool,
    filter: AssetFilter,
    before: Option<i32>,
) -> Result<(Vec<MediaAsset>, Option<i32>), sqlx::Error> {
    let mut query = QueryBuilder::<Postgres>::new("SELECT * FROM media_assets WHERE TRUE");
    match filter {
        AssetFilter::All => (),
        AssetFilter::Favorites => {
            query.push(" AND is_favorite");
        }
        AssetFilter::Unassigned => {
            query.push(" AND album_id IS NULL");
        }
        AssetFilter::Album(id) => {
            query.push(" AND album_id = ").push_bind(id);
        }
    }
    if let Some(id) = before {
        query.push(" AND id < ").push_bind(id);
    }
    query
        .push(" ORDER BY id DESC LIMIT ")
        .push_bind(PAGE_SIZE as i64 + 1);
    let mut assets = query.build_query_as::<MediaAsset>().fetch_all(pool).await?;
    let next = if assets.len() > PAGE_SIZE {
        assets.pop();
        assets.last().map(|asset| asset.id)
    } else {
        None
    };
    Ok((assets, next))
}

pub async fn get(pool: &PgPool, id: i32) -> Result<Option<MediaAsset>, sqlx::Error> {
    sqlx::query_as("SELECT * FROM media_assets WHERE id = $1")
        .bind(id)
        .fetch_optional(pool)
        .await
}

pub async fn insert(conn: &mut PgConnection, asset: &NewMediaAsset) -> Result<i32, sqlx::Error> {
    sqlx::query_scalar(
        "INSERT INTO media_assets (filename, mime_type, size_bytes, width, height, duration_ms, captured_at)
         VALUES ($1, $2, $3, $4, $5, $6, $7) RETURNING id",
    )
    .bind(&asset.filename).bind(asset.mime_type).bind(asset.size_bytes)
    .bind(asset.width).bind(asset.height).bind(asset.duration_ms).bind(asset.captured_at)
    .fetch_one(conn).await
}

pub async fn set_favorite(pool: &PgPool, id: i32, favorite: bool) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("UPDATE media_assets SET is_favorite = $2 WHERE id = $1")
        .bind(id)
        .bind(favorite)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn assign(pool: &PgPool, ids: &[i32], album_id: Option<i32>) -> Result<u64, sqlx::Error> {
    let mut tx = pool.begin().await?;
    let count = sqlx::query("UPDATE media_assets SET album_id = $2 WHERE id = ANY($1)")
        .bind(ids)
        .bind(album_id)
        .execute(&mut *tx)
        .await?
        .rows_affected();
    if count == ids.len() as u64 {
        tx.commit().await?;
    }
    Ok(count)
}

pub async fn delete(conn: &mut PgConnection, ids: &[i32]) -> Result<Vec<i32>, sqlx::Error> {
    sqlx::query_scalar("DELETE FROM media_assets WHERE id = ANY($1) RETURNING id")
        .bind(ids)
        .fetch_all(conn)
        .await
}

pub async fn albums(pool: &PgPool) -> Result<Vec<MediaAlbum>, sqlx::Error> {
    sqlx::query_as("SELECT id, name FROM media_albums ORDER BY LOWER(name), id")
        .fetch_all(pool)
        .await
}

pub async fn create_album(pool: &PgPool, name: &str) -> Result<i32, sqlx::Error> {
    sqlx::query_scalar("INSERT INTO media_albums (name) VALUES ($1) RETURNING id")
        .bind(name)
        .fetch_one(pool)
        .await
}

pub async fn rename_album(pool: &PgPool, id: i32, name: &str) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("UPDATE media_albums SET name = $2 WHERE id = $1")
        .bind(id)
        .bind(name)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn delete_album(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("DELETE FROM media_albums WHERE id = $1")
        .bind(id)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() != 0)
}
