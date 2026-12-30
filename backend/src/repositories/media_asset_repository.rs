use chrono::NaiveDateTime;
use sqlx::{PgConnection, PgExecutor, PgPool, Postgres, QueryBuilder};

use crate::models::entity::EntityType;
use crate::models::media_asset::{
    AssetFilter, FITNESS_EXERCISES_ALBUM, ICONS_ALBUM, MediaAlbum, MediaAsset, MediaAssetCounts,
    MediaAssetFilterCounts, NewMediaAsset,
};
use crate::repositories::{entity_repository, tag_repository};

const PAGE_SIZE: usize = 96;
const ICON_PAGE_SIZE: usize = 16;

const SELECT_ASSET: &str =
    "SELECT media_assets.entity_id AS id, storage_key, media_type, album_id, filename, mime_type, size_bytes, width,
    height, duration_ms, captured_at, added_at, favorite.tag_id IS NOT NULL AS is_favorite,
    media_assets.title, media_assets.source_url,
    COALESCE(captured_at, added_at AT TIME ZONE 'Europe/Berlin') AS progress_at,
    artworks.title AS artwork_title";

const ASSET_FROM: &str =
    " FROM media_assets LEFT JOIN artworks ON artworks.media_asset_id = media_assets.entity_id
    LEFT JOIN entity_tags favorite ON favorite.entity_id = media_assets.entity_id
        AND favorite.tag_id = (
            SELECT tag.id FROM tags AS tag
            JOIN tag_entity_types AS allowed ON allowed.tag_id = tag.id
            JOIN entities AS entity ON entity.type_id = allowed.entity_type_id
            WHERE tag.system_key = 'favorite' AND entity.id = media_assets.entity_id
         )";

const IS_DANCE_VIDEO: &str = "EXISTS (SELECT 1 FROM dance_videos WHERE dance_videos.media_asset_id = media_assets.entity_id)";

const IS_BODY_PROGRESS: &str = "EXISTS (SELECT 1 FROM fitness_body_media WHERE fitness_body_media.media_asset_id = media_assets.entity_id)";

const PROGRESS_AT: &str = "COALESCE(captured_at, added_at AT TIME ZONE 'Europe/Berlin')";

fn push_asset_filter(query: &mut QueryBuilder<Postgres>, filter: &AssetFilter) {
    match filter {
        AssetFilter::All => {
            query
                .push("NOT EXISTS (SELECT 1 FROM media_albums WHERE id = media_assets.album_id AND is_system)")
                .push(" AND NOT ")
                .push(IS_DANCE_VIDEO)
                .push(" AND NOT ")
                .push(IS_BODY_PROGRESS);
        }
        AssetFilter::Favorites => {
            query
                .push("favorite.tag_id IS NOT NULL AND NOT EXISTS (SELECT 1 FROM media_albums WHERE id = media_assets.album_id AND system_key = ")
                .push_bind(FITNESS_EXERCISES_ALBUM)
                .push(")");
        }
        AssetFilter::Unassigned => {
            query
                .push("album_id IS NULL AND NOT ")
                .push(IS_DANCE_VIDEO)
                .push(" AND NOT ")
                .push(IS_BODY_PROGRESS);
        }
        AssetFilter::DanceVideos => {
            query.push(IS_DANCE_VIDEO);
        }
        AssetFilter::BodyProgress => {
            query.push(IS_BODY_PROGRESS);
        }
        AssetFilter::Album(id) => {
            query.push("album_id = ").push_bind(*id);
        }
        AssetFilter::Icons => {
            query
                .push("album_id = (SELECT id FROM media_albums WHERE system_key = ")
                .push_bind(ICONS_ALBUM)
                .push(")");
        }
        AssetFilter::Artworks { person_id } => {
            query.push("artworks.media_asset_id IS NOT NULL");
            if let Some(person_id) = person_id {
                query
                    .push(" AND artworks.person_id = ")
                    .push_bind(*person_id);
            }
        }
    }
}

pub async fn counts(pool: &PgPool) -> Result<MediaAssetCounts, sqlx::Error> {
    let mut query = QueryBuilder::<Postgres>::new("SELECT ");
    for (index, (name, filter)) in [
        ("all", AssetFilter::All),
        ("favorites", AssetFilter::Favorites),
        ("unassigned", AssetFilter::Unassigned),
        ("dance_videos", AssetFilter::DanceVideos),
        ("body_progress", AssetFilter::BodyProgress),
        ("artworks", AssetFilter::Artworks { person_id: None }),
    ]
    .into_iter()
    .enumerate()
    {
        if index > 0 {
            query.push(", ");
        }
        query.push("COUNT(*) FILTER (WHERE ");
        push_asset_filter(&mut query, &filter);
        query.push(") AS \"").push(name).push("\"");
    }
    query.push(ASSET_FROM);
    let filters = query
        .build_query_as::<MediaAssetFilterCounts>()
        .fetch_one(pool)
        .await?;
    let albums = sqlx::query_as::<_, (i32, i64)>(
        "SELECT album_id, COUNT(*) FROM media_assets WHERE album_id IS NOT NULL GROUP BY album_id",
    )
    .fetch_all(pool)
    .await?;
    Ok(MediaAssetCounts {
        filters,
        albums: albums.into_iter().collect(),
    })
}

pub async fn list(
    pool: &PgPool,
    filter: AssetFilter,
    before: Option<i32>,
    before_at: Option<NaiveDateTime>,
    title: Option<&str>,
) -> Result<(Vec<MediaAsset>, Option<i32>), sqlx::Error> {
    let mut query = QueryBuilder::<Postgres>::new(SELECT_ASSET);
    query.push(ASSET_FROM).push(" WHERE ");
    let icons = matches!(filter, AssetFilter::Icons);
    let body_progress = matches!(filter, AssetFilter::BodyProgress);
    push_asset_filter(&mut query, &filter);
    if let Some(title) = title {
        query
            .push(" AND strpos(lower(COALESCE(media_assets.title, artworks.title, media_assets.filename)), lower(")
            .push_bind(title)
            .push(")) > 0");
    }
    if body_progress {
        if let Some((id, at)) = before.zip(before_at) {
            query
                .push(" AND (")
                .push(PROGRESS_AT)
                .push(", media_assets.entity_id) < (")
                .push_bind(at)
                .push(", ")
                .push_bind(id)
                .push(")");
        }
        query.push(" ORDER BY progress_at DESC, media_assets.entity_id DESC");
    } else {
        if let Some(id) = before {
            query.push(" AND media_assets.entity_id < ").push_bind(id);
        }
        query.push(" ORDER BY media_assets.entity_id DESC");
    }
    let page_size = if icons { ICON_PAGE_SIZE } else { PAGE_SIZE };
    query.push(" LIMIT ").push_bind(page_size as i64 + 1);
    let mut assets = query.build_query_as::<MediaAsset>().fetch_all(pool).await?;
    let next = if assets.len() > page_size {
        assets.pop();
        assets.last().map(|asset| asset.id)
    } else {
        None
    };
    Ok((assets, next))
}

pub async fn get(pool: &PgPool, id: i32) -> Result<Option<MediaAsset>, sqlx::Error> {
    let mut query = QueryBuilder::<Postgres>::new(SELECT_ASSET);
    query
        .push(ASSET_FROM)
        .push(" WHERE media_assets.entity_id = ")
        .push_bind(id);
    query.build_query_as().fetch_optional(pool).await
}

pub async fn thumbnail(pool: &PgPool, id: i32) -> Result<Option<Vec<u8>>, sqlx::Error> {
    sqlx::query_scalar(
        "SELECT thumbnail FROM media_assets WHERE entity_id = $1 AND thumbnail IS NOT NULL",
    )
    .bind(id)
    .fetch_optional(pool)
    .await
}

pub async fn storage_key(pool: &PgPool, id: i32) -> Result<Option<i32>, sqlx::Error> {
    sqlx::query_scalar("SELECT storage_key FROM media_assets WHERE entity_id = $1")
        .bind(id)
        .fetch_optional(pool)
        .await
}

pub async fn insert(
    conn: &mut PgConnection,
    asset: &NewMediaAsset,
    album_id: Option<i32>,
) -> Result<(i32, i32), sqlx::Error> {
    if asset.metadata.is_favorite {
        tag_repository::lock_tag_reads(conn).await?;
    }
    let entity_id = entity_repository::create_entity(conn, EntityType::MediaAsset).await?;
    let storage_key = sqlx::query_scalar(
        "INSERT INTO media_assets (entity_id, media_type, filename, mime_type, size_bytes, width, height,
                                   duration_ms, captured_at, album_id, thumbnail, title, source_url)
         VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11, $12, $13) RETURNING storage_key",
    )
    .bind(entity_id)
    .bind(asset.media_type)
    .bind(&asset.filename)
    .bind(asset.mime_type)
    .bind(asset.size_bytes)
    .bind(asset.width)
    .bind(asset.height)
    .bind(asset.duration_ms)
    .bind(asset.captured_at)
    .bind(album_id)
    .bind(asset.thumbnail.as_deref())
    .bind(&asset.metadata.title)
    .bind(&asset.metadata.source_url)
    .fetch_one(&mut *conn)
    .await?;
    if asset.metadata.is_favorite {
        write_favorite_tag(conn, entity_id, true).await?;
    }
    Ok((entity_id, storage_key))
}

pub async fn add_body_progress(conn: &mut PgConnection, id: i32) -> Result<(), sqlx::Error> {
    sqlx::query("INSERT INTO fitness_body_media (media_asset_id) VALUES ($1)")
        .bind(id)
        .execute(conn)
        .await?;
    Ok(())
}

pub async fn user_album_exists(conn: &mut PgConnection, id: i32) -> Result<bool, sqlx::Error> {
    sqlx::query_scalar("SELECT EXISTS (SELECT 1 FROM media_albums WHERE id = $1 AND NOT is_system)")
        .bind(id)
        .fetch_one(conn)
        .await
}

pub async fn system_album_id<'e>(
    executor: impl PgExecutor<'e>,
    system_key: &str,
) -> Result<i32, sqlx::Error> {
    sqlx::query_scalar("SELECT id FROM media_albums WHERE system_key = $1")
        .bind(system_key)
        .fetch_one(executor)
        .await
}

pub async fn replace_artwork_image(
    connection: &mut PgConnection,
    id: i32,
    asset: &NewMediaAsset,
) -> Result<Option<i32>, sqlx::Error> {
    sqlx::query_scalar(
        "UPDATE media_assets SET filename = $2, mime_type = $3, size_bytes = $4, width = $5,
             height = $6, captured_at = $7, thumbnail = $8
         WHERE entity_id = $1 AND EXISTS (SELECT 1 FROM artworks WHERE media_asset_id = $1)
         RETURNING storage_key",
    )
    .bind(id)
    .bind(&asset.filename)
    .bind(asset.mime_type)
    .bind(asset.size_bytes)
    .bind(asset.width)
    .bind(asset.height)
    .bind(asset.captured_at)
    .bind(asset.thumbnail.as_deref())
    .fetch_optional(connection)
    .await
}

pub async fn image_in_system_album(
    pool: &PgPool,
    id: i32,
    system_key: &str,
) -> Result<bool, sqlx::Error> {
    sqlx::query_scalar(
        "SELECT EXISTS (
            SELECT 1 FROM media_assets AS asset JOIN media_albums AS album ON album.id = asset.album_id
            WHERE asset.entity_id = $1 AND asset.media_type = 'image' AND album.system_key = $2
        )",
    )
    .bind(id)
    .bind(system_key)
    .fetch_one(pool)
    .await
}

pub async fn rename_icon(pool: &PgPool, id: i32, filename: &str) -> Result<bool, sqlx::Error> {
    let result = sqlx::query(
        "UPDATE media_assets SET filename = $2
         WHERE entity_id = $1 AND album_id = (SELECT id FROM media_albums WHERE system_key = $3)",
    )
    .bind(id)
    .bind(filename)
    .bind(ICONS_ALBUM)
    .execute(pool)
    .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn set_title(pool: &PgPool, id: i32, title: Option<&str>) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("UPDATE media_assets SET title = $2 WHERE entity_id = $1")
        .bind(id)
        .bind(title)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn set_favorite(pool: &PgPool, id: i32, favorite: bool) -> Result<bool, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    tag_repository::lock_tag_reads(&mut transaction).await?;
    let entity_id = sqlx::query_scalar(
        "SELECT asset.entity_id FROM media_assets asset JOIN entities entity ON entity.id = asset.entity_id
         WHERE asset.entity_id = $1 AND NOT EXISTS (
             SELECT 1 FROM media_albums WHERE id = asset.album_id AND system_key = $2
         ) FOR UPDATE OF entity",
    )
    .bind(id)
    .bind(ICONS_ALBUM)
    .fetch_optional(&mut *transaction)
    .await?;
    let Some(entity_id) = entity_id else {
        return Ok(false);
    };
    let saved = write_favorite_tag(&mut transaction, entity_id, favorite).await?;
    transaction.commit().await?;
    Ok(saved)
}

async fn write_favorite_tag(
    conn: &mut PgConnection,
    entity_id: i32,
    favorite: bool,
) -> Result<bool, sqlx::Error> {
    let tag_id: Option<i32> = sqlx::query_scalar(
        "SELECT tag.id FROM tags AS tag
         JOIN tag_entity_types AS allowed ON allowed.tag_id = tag.id
         JOIN entities AS entity ON entity.type_id = allowed.entity_type_id
         WHERE tag.system_key = 'favorite' AND entity.id = $1",
    )
    .bind(entity_id)
    .fetch_optional(&mut *conn)
    .await?;
    let Some(tag_id) = tag_id else {
        return Ok(false);
    };
    let statement = if favorite {
        "INSERT INTO entity_tags (entity_id, tag_id) VALUES ($1, $2)
         ON CONFLICT (entity_id, tag_id) DO NOTHING"
    } else {
        "DELETE FROM entity_tags WHERE entity_id = $1 AND tag_id = $2"
    };
    sqlx::query(statement)
        .bind(entity_id)
        .bind(tag_id)
        .execute(conn)
        .await?;
    Ok(true)
}

pub async fn assign(pool: &PgPool, ids: &[i32], album_id: Option<i32>) -> Result<u64, sqlx::Error> {
    let mut tx = pool.begin().await?;
    let count = sqlx::query(
        "UPDATE media_assets SET album_id = $2
         WHERE entity_id = ANY($1) AND NOT EXISTS (
             SELECT 1 FROM media_albums WHERE is_system AND id IN (media_assets.album_id, $2)
         )",
    )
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

pub async fn delete(
    conn: &mut PgConnection,
    ids: &[i32],
) -> Result<Vec<(i32, String, String)>, sqlx::Error> {
    sqlx::query_as(
        "DELETE FROM entities USING media_assets asset
         WHERE entities.id = asset.entity_id AND asset.entity_id = ANY($1)
         RETURNING asset.storage_key, asset.media_type, asset.filename",
    )
    .bind(ids)
    .fetch_all(conn)
    .await
}

pub async fn albums(pool: &PgPool) -> Result<Vec<MediaAlbum>, sqlx::Error> {
    sqlx::query_as(
        "SELECT id, name, is_system, system_key FROM media_albums ORDER BY LOWER(name), id",
    )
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
    let result = sqlx::query("UPDATE media_albums SET name = $2 WHERE id = $1 AND NOT is_system")
        .bind(id)
        .bind(name)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn delete_album(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("DELETE FROM media_albums WHERE id = $1 AND NOT is_system")
        .bind(id)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() != 0)
}
