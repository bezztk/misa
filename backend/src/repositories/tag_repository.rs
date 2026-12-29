use crate::models::tag::{SaveTagRequest, TagCatalog, TagListItem};
use sqlx::{PgConnection, PgPool};

pub enum SaveTagError {
    NotFound,
    InvalidParent,
    Database(sqlx::Error),
}

impl From<sqlx::Error> for SaveTagError {
    fn from(error: sqlx::Error) -> Self {
        Self::Database(error)
    }
}

pub async fn list(pool: &PgPool) -> Result<TagCatalog, sqlx::Error> {
    let entity_types = sqlx::query_as("SELECT id, name FROM entity_types ORDER BY id")
        .fetch_all(pool)
        .await?;
    let tags = load_tags(pool).await?;

    Ok(TagCatalog { entity_types, tags })
}

async fn load_tags<'e>(
    executor: impl sqlx::Executor<'e, Database = sqlx::Postgres>,
) -> Result<Vec<TagListItem>, sqlx::Error> {
    sqlx::query_as(
        "WITH RECURSIVE tag_tree AS (
             SELECT tag.id, tag.name, tag.parent_id, tag.tag_group_id,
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
             SELECT child.id, child.name, child.parent_id, child.tag_group_id, parent.entity_type_ids
             FROM tags child JOIN tag_tree parent ON child.parent_id = parent.id
         )
         SELECT id, name, parent_id, tag_group_id, entity_type_ids FROM tag_tree ORDER BY id",
    )
    .fetch_all(executor)
    .await
}

pub async fn save(
    pool: &PgPool,
    id: Option<i32>,
    request: &SaveTagRequest,
) -> Result<i32, SaveTagError> {
    let mut transaction = pool.begin().await?;
    // Keep parent checks and scope changes consistent across concurrent tag saves.
    sqlx::query("LOCK TABLE tags IN SHARE ROW EXCLUSIVE MODE")
        .execute(&mut *transaction)
        .await?;

    if let Some(parent_id) = request.parent_id {
        let tags = load_tags(&mut *transaction).await?;
        validate_parent(&tags, id, parent_id, &request.entity_type_ids)?;
    }

    let name = request.name.trim();
    let (tag_id, group_id): (i32, Option<i32>) = if let Some(id) = id {
        sqlx::query_as(
            "UPDATE tags SET name = $2, parent_id = $3 WHERE id = $1 RETURNING id, tag_group_id",
        )
        .bind(id)
        .bind(name)
        .bind(request.parent_id)
        .fetch_optional(&mut *transaction)
        .await?
        .ok_or(SaveTagError::NotFound)?
    } else {
        sqlx::query_as(
            "INSERT INTO tags (name, parent_id) VALUES ($1, $2) RETURNING id, tag_group_id",
        )
        .bind(name)
        .bind(request.parent_id)
        .fetch_one(&mut *transaction)
        .await?
    };

    if id.is_some() {
        sqlx::query("DELETE FROM tag_entity_types WHERE tag_id = $1")
            .bind(tag_id)
            .execute(&mut *transaction)
            .await?;
    }
    if request.parent_id.is_none() && group_id.is_none() {
        insert_entity_types(&mut transaction, tag_id, &request.entity_type_ids).await?;
    }
    transaction.commit().await?;
    Ok(tag_id)
}

fn validate_parent(
    tags: &[TagListItem],
    id: Option<i32>,
    parent_id: i32,
    requested_types: &[i32],
) -> Result<(), SaveTagError> {
    let find_tag = |id| tags.iter().find(|tag| tag.id == id);
    let parent = find_tag(parent_id).ok_or(SaveTagError::InvalidParent)?;
    let types = id
        .and_then(find_tag)
        .filter(|tag| tag.parent_id.is_some() || tag.tag_group_id.is_some())
        .map_or(requested_types, |tag| tag.entity_type_ids.as_slice());

    if !types.iter().all(|id| parent.entity_type_ids.contains(id)) {
        return Err(SaveTagError::InvalidParent);
    }

    let mut ancestor = Some(parent);
    while let Some(tag) = ancestor {
        if Some(tag.id) == id {
            return Err(SaveTagError::InvalidParent);
        }
        ancestor = tag.parent_id.and_then(find_tag);
    }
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
