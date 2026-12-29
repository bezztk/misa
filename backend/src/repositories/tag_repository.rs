use crate::models::tag::{SaveTagGroupRequest, SaveTagRequest, TagCatalog, TagListItem};
use sqlx::{PgConnection, PgPool};

pub enum SaveTagError {
    NotFound,
    InvalidParent,
    SystemTag,
    HasChildren,
    Database(sqlx::Error),
}

impl From<sqlx::Error> for SaveTagError {
    fn from(error: sqlx::Error) -> Self {
        Self::Database(error)
    }
}

pub async fn list(pool: &PgPool) -> Result<TagCatalog, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    sqlx::query("SET TRANSACTION ISOLATION LEVEL REPEATABLE READ, READ ONLY")
        .execute(&mut *transaction)
        .await?;
    let entity_types = sqlx::query_as("SELECT id, name FROM entity_types ORDER BY id")
        .fetch_all(&mut *transaction)
        .await?;
    let groups = sqlx::query_as(
        "SELECT tag_group.id, tag_group.name, tag_group.allow_multiple, ARRAY(
             SELECT entity_type_id FROM tag_group_entity_types
             WHERE tag_group_id = tag_group.id ORDER BY entity_type_id
         ) AS entity_type_ids
         FROM tag_groups tag_group ORDER BY tag_group.id",
    )
    .fetch_all(&mut *transaction)
    .await?;
    let tags = load_tags(&mut *transaction).await?;
    transaction.commit().await?;

    Ok(TagCatalog {
        entity_types,
        tags,
        groups,
    })
}

async fn load_tags(connection: &mut PgConnection) -> Result<Vec<TagListItem>, sqlx::Error> {
    sqlx::query_as(
        "WITH RECURSIVE tag_tree AS (
             SELECT tag.id, tag.name, tag.parent_id, tag.tag_group_id, tag.system_key IS NOT NULL AS is_system,
                    CASE WHEN tag.tag_group_id IS NULL THEN ARRAY(
                        SELECT entity_type_id FROM tag_entity_types
                        WHERE tag_id = tag.id ORDER BY entity_type_id
                    ) ELSE COALESCE(
                        (SELECT array_agg(entity_type_id ORDER BY entity_type_id)
                         FROM tag_group_entity_types WHERE tag_group_id = tag.tag_group_id),
                        ARRAY(SELECT id FROM entity_types ORDER BY id)
                    ) END AS entity_type_ids
             FROM tags tag WHERE tag.parent_id IS NULL
             UNION ALL
             SELECT child.id, child.name, child.parent_id, child.tag_group_id,
                    child.system_key IS NOT NULL, parent.entity_type_ids
             FROM tags child JOIN tag_tree parent ON child.parent_id = parent.id
         )
         SELECT id, name, parent_id, tag_group_id, is_system, entity_type_ids FROM tag_tree ORDER BY id",
    )
    .fetch_all(connection)
    .await
}

pub async fn save(
    pool: &PgPool,
    id: Option<i32>,
    request: &SaveTagRequest,
) -> Result<i32, SaveTagError> {
    if request.parent_id.is_some() && request.tag_group_id.is_some() {
        return Err(SaveTagError::InvalidParent);
    }

    let mut transaction = pool.begin().await?;
    lock_tag_writes(&mut transaction).await?;

    if let Some(id) = id {
        let is_system =
            sqlx::query_scalar::<_, bool>("SELECT system_key IS NOT NULL FROM tags WHERE id = $1")
                .bind(id)
                .fetch_optional(&mut *transaction)
                .await?
                .ok_or(SaveTagError::NotFound)?;
        if is_system {
            return Err(SaveTagError::SystemTag);
        }
    }

    if request.parent_id.is_some() || request.tag_group_id.is_some() {
        validate_parent(&mut transaction, id, request).await?;
    }

    let name = request.name.trim();
    let tag_id: i32 = if let Some(id) = id {
        sqlx::query_scalar(
            "UPDATE tags SET name = $2, parent_id = $3, tag_group_id = $4 WHERE id = $1 RETURNING id",
        )
        .bind(id)
        .bind(name)
        .bind(request.parent_id)
        .bind(request.tag_group_id)
        .fetch_optional(&mut *transaction)
        .await?
        .ok_or(SaveTagError::NotFound)?
    } else {
        sqlx::query_scalar(
            "INSERT INTO tags (name, parent_id, tag_group_id) VALUES ($1, $2, $3) RETURNING id",
        )
        .bind(name)
        .bind(request.parent_id)
        .bind(request.tag_group_id)
        .fetch_one(&mut *transaction)
        .await?
    };

    if id.is_some() {
        sqlx::query("DELETE FROM tag_entity_types WHERE tag_id = $1")
            .bind(tag_id)
            .execute(&mut *transaction)
            .await?;
    }
    if request.parent_id.is_none() && request.tag_group_id.is_none() {
        insert_entity_types(&mut transaction, tag_id, &request.entity_type_ids).await?;
    }
    transaction.commit().await?;
    Ok(tag_id)
}

async fn validate_parent(
    connection: &mut PgConnection,
    id: Option<i32>,
    request: &SaveTagRequest,
) -> Result<(), SaveTagError> {
    let tags = load_tags(&mut *connection).await?;
    let find_tag = |id| tags.iter().find(|tag| tag.id == id);
    let types = id
        .and_then(find_tag)
        .filter(|tag| tag.parent_id.is_some() || tag.tag_group_id.is_some())
        .map_or(request.entity_type_ids.as_slice(), |tag| {
            tag.entity_type_ids.as_slice()
        });

    let parent_types = if let Some(parent_id) = request.parent_id {
        let parent = find_tag(parent_id).ok_or(SaveTagError::InvalidParent)?;
        if parent.is_system {
            return Err(SaveTagError::SystemTag);
        }
        let mut ancestor = Some(parent);
        while let Some(tag) = ancestor {
            if Some(tag.id) == id {
                return Err(SaveTagError::InvalidParent);
            }
            ancestor = tag.parent_id.and_then(find_tag);
        }
        parent.entity_type_ids.clone()
    } else {
        sqlx::query_scalar(
            "SELECT COALESCE(
                 (SELECT array_agg(entity_type_id) FROM tag_group_entity_types WHERE tag_group_id = tag_group.id),
                 ARRAY(SELECT id FROM entity_types)
             ) FROM tag_groups tag_group WHERE tag_group.id = $1",
        )
        .bind(request.tag_group_id)
        .fetch_optional(connection)
        .await?
        .ok_or(SaveTagError::InvalidParent)?
    };

    if !types.iter().all(|id| parent_types.contains(id)) {
        return Err(SaveTagError::InvalidParent);
    }
    Ok(())
}

pub async fn save_group(
    pool: &PgPool,
    id: Option<i32>,
    request: &SaveTagGroupRequest,
) -> Result<i32, SaveTagError> {
    let mut transaction = pool.begin().await?;
    lock_tag_writes(&mut transaction).await?;

    let name = request.name.trim();
    let group_id: i32 = if let Some(id) = id {
        sqlx::query_scalar(
            "UPDATE tag_groups SET name = $2, allow_multiple = $3 WHERE id = $1 RETURNING id",
        )
        .bind(id)
        .bind(name)
        .bind(request.allow_multiple)
        .fetch_optional(&mut *transaction)
        .await?
        .ok_or(SaveTagError::NotFound)?
    } else {
        sqlx::query_scalar(
            "INSERT INTO tag_groups (name, allow_multiple) VALUES ($1, $2) RETURNING id",
        )
        .bind(name)
        .bind(request.allow_multiple)
        .fetch_one(&mut *transaction)
        .await?
    };

    if id.is_some() {
        sqlx::query("DELETE FROM tag_group_entity_types WHERE tag_group_id = $1")
            .bind(group_id)
            .execute(&mut *transaction)
            .await?;
    }
    sqlx::query(
        "INSERT INTO tag_group_entity_types (tag_group_id, entity_type_id)
         SELECT $1, entity_type_id FROM unnest($2::integer[]) AS selected(entity_type_id)
         ON CONFLICT (tag_group_id, entity_type_id) DO NOTHING",
    )
    .bind(group_id)
    .bind(&request.entity_type_ids[..])
    .execute(&mut *transaction)
    .await?;
    transaction.commit().await?;
    Ok(group_id)
}

pub async fn delete(pool: &PgPool, id: i32) -> Result<(), SaveTagError> {
    let mut transaction = pool.begin().await?;
    lock_tag_writes(&mut transaction).await?;
    let (is_system, has_children): (bool, bool) = sqlx::query_as(
        "SELECT system_key IS NOT NULL, EXISTS (SELECT 1 FROM tags child WHERE child.parent_id = tag.id)
         FROM tags tag WHERE tag.id = $1",
    )
    .bind(id)
    .fetch_optional(&mut *transaction)
    .await?
    .ok_or(SaveTagError::NotFound)?;
    if is_system {
        return Err(SaveTagError::SystemTag);
    }
    if has_children {
        return Err(SaveTagError::HasChildren);
    }

    sqlx::query("DELETE FROM tags WHERE id = $1")
        .bind(id)
        .execute(&mut *transaction)
        .await?;
    transaction.commit().await?;
    Ok(())
}

pub async fn delete_group(pool: &PgPool, id: i32) -> Result<(), SaveTagError> {
    let mut transaction = pool.begin().await?;
    lock_tag_writes(&mut transaction).await?;
    let has_children: bool = sqlx::query_scalar(
        "SELECT EXISTS (SELECT 1 FROM tags WHERE tag_group_id = $1)
         FROM tag_groups WHERE id = $1",
    )
    .bind(id)
    .fetch_optional(&mut *transaction)
    .await?
    .ok_or(SaveTagError::NotFound)?;
    if has_children {
        return Err(SaveTagError::HasChildren);
    }

    sqlx::query("DELETE FROM tag_groups WHERE id = $1")
        .bind(id)
        .execute(&mut *transaction)
        .await?;
    transaction.commit().await?;
    Ok(())
}

async fn lock_tag_writes(connection: &mut PgConnection) -> Result<(), sqlx::Error> {
    // Keep parent checks and scope changes consistent across tag and group saves.
    sqlx::query("LOCK TABLE tags IN SHARE ROW EXCLUSIVE MODE")
        .execute(connection)
        .await?;
    Ok(())
}

async fn insert_entity_types(
    connection: &mut PgConnection,
    tag_id: i32,
    entity_type_ids: &[i32],
) -> Result<(), sqlx::Error> {
    sqlx::query(
        "INSERT INTO tag_entity_types (tag_id, entity_type_id)
         SELECT $1, entity_type_id FROM unnest($2::integer[]) AS selected(entity_type_id)
         ON CONFLICT (tag_id, entity_type_id) DO NOTHING",
    )
    .bind(tag_id)
    .bind(entity_type_ids)
    .execute(connection)
    .await?;
    Ok(())
}
