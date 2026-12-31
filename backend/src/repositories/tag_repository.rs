use crate::models::tag::{
    ChangeEntityTagsRequest, EntityTagOptions, SaveTagGroupRequest, SaveTagRequest, TagCatalog,
    TagGroupListItem, TagListItem, TagReference,
};
use sqlx::{AssertSqlSafe, PgConnection, PgPool};
use std::collections::HashSet;

const TAG_TREE: &str = "WITH RECURSIVE tag_tree AS (
         SELECT tag.id, tag.name, tag.parent_id, tag.tag_group_id, tag.system_key,
                tag.tag_group_id AS effective_group_id,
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
                child.system_key, parent.effective_group_id, parent.entity_type_ids
         FROM tags child JOIN tag_tree parent ON child.parent_id = parent.id
     ), tag_display AS (
         SELECT tag_tree.*,
                cardinality(entity_type_ids) > 0 AND
                cardinality(entity_type_ids) = (SELECT count(*) FROM entity_types) AS is_global
         FROM tag_tree
     )";

pub(super) fn query_with_assigned_tags(
    query: &'static str,
    entity_id: &'static str,
    entity_type: &'static str,
) -> AssertSqlSafe<String> {
    let tags_column = format!(
        "COALESCE((
             SELECT jsonb_agg(
                 jsonb_build_object('name', tag.name, 'is_global', tag.is_global)
                 ORDER BY tag.is_global DESC, lower(tag.name), tag.name, tag.id
             )
             FROM entity_tags AS assignment
             JOIN tag_display AS tag ON tag.id = assignment.tag_id
             WHERE assignment.entity_id = {entity_id}
               AND (tag.system_key IS NULL OR {entity_type} = ANY(tag.entity_type_ids))
         ), '[]'::jsonb) AS tags"
    );
    // The query template and SQL expressions are literals at the call sites.
    AssertSqlSafe(format!(
        "{TAG_TREE}\n{}",
        query.replace("{assigned_tags}", &tags_column)
    ))
}

pub enum SaveTagError {
    NotFound,
    InvalidParent,
    InvalidAssignment,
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
    let groups = load_groups(&mut transaction).await?;
    let tags = load_tags(&mut transaction, None).await?;
    transaction.commit().await?;

    Ok(TagCatalog {
        entity_types,
        tags,
        groups,
    })
}

pub async fn list_references(
    pool: &PgPool,
    tag_id: Option<i32>,
    group_id: Option<i32>,
) -> Result<Vec<TagReference>, sqlx::Error> {
    sqlx::query_as(
        "WITH RECURSIVE branch(id) AS (
             SELECT id FROM tags WHERE id = $1 OR tag_group_id = $2
             UNION ALL
             SELECT child.id FROM tags child JOIN branch ON child.parent_id = branch.id
         ), tag_references AS (
             SELECT assignment.tag_id, entity.id AS entity_id, entity.type_id AS entity_type_id,
                    COALESCE(NULLIF(btrim(COALESCE(
                        node.name, task.name, card.front, event.name, idea.title,
                        NULLIF(media.title, ''), media.original_title, routine.name, goal.name,
                        NULLIF(btrim(person.display_name), ''),
                        NULLIF(btrim(concat_ws(' ', person.first_name, person.last_name)), ''),
                        track.title, to_char(journal.date, 'DD.MM.YYYY'), product.name, dance.name,
                        exercise.name, plan.name, NULLIF(asset.title, ''), artwork.title,
                        asset.filename, NULLIF(source.title, ''), source.url, source.file_path,
                        NULLIF(entry.title, ''), left(entry.content, 120), book.title
                    )), ''), '#' || entity.id::text) AS name
             FROM branch
             JOIN entity_tags assignment ON assignment.tag_id = branch.id
             JOIN entities entity ON entity.id = assignment.entity_id
             LEFT JOIN knowledge_nodes node ON node.entity_id = entity.id
             LEFT JOIN systemtasks task ON task.entity_id = entity.id
             LEFT JOIN flashcards card ON card.entity_id = entity.id
             LEFT JOIN calendar_entries event ON event.entity_id = entity.id
             LEFT JOIN ideas idea ON idea.id = entity.id
             LEFT JOIN media ON media.entity_id = entity.id
             LEFT JOIN routines routine ON routine.entity_id = entity.id
             LEFT JOIN goals goal ON goal.entity_id = entity.id
             LEFT JOIN persons person ON person.entity_id = entity.id
             LEFT JOIN tracks track ON track.entity_id = entity.id
             LEFT JOIN journal_entries journal ON journal.id = entity.id
             LEFT JOIN products product ON product.id = entity.id
             LEFT JOIN dances dance ON dance.entity_id = entity.id
             LEFT JOIN fitness_exercises exercise ON exercise.entity_id = entity.id
             LEFT JOIN workout_plans plan ON plan.entity_id = entity.id
             LEFT JOIN media_assets asset ON asset.entity_id = entity.id
             LEFT JOIN artworks artwork ON artwork.media_asset_id = asset.entity_id
             LEFT JOIN sources source ON source.entity_id = entity.id
             LEFT JOIN text_entries entry ON entry.entity_id = entity.id
             LEFT JOIN books book ON book.entity_id = entity.id
         )
         SELECT tag_id, entity_id, entity_type_id, name FROM tag_references
         ORDER BY tag_id, lower(name), name, entity_id",
    )
    .bind(tag_id)
    .bind(group_id)
    .fetch_all(pool)
    .await
}

async fn load_groups(connection: &mut PgConnection) -> Result<Vec<TagGroupListItem>, sqlx::Error> {
    sqlx::query_as(
        "SELECT tag_group_types.*,
                cardinality(entity_type_ids) IN (0, (SELECT count(*) FROM entity_types)) AS is_global
         FROM (
             SELECT tag_group.id, tag_group.name, tag_group.allow_multiple, ARRAY(
                 SELECT entity_type_id FROM tag_group_entity_types
                 WHERE tag_group_id = tag_group.id ORDER BY entity_type_id
             ) AS entity_type_ids
             FROM tag_groups tag_group
         ) AS tag_group_types ORDER BY id",
    )
    .fetch_all(connection)
    .await
}

async fn load_tags(
    connection: &mut PgConnection,
    entity_type_id: Option<i32>,
) -> Result<Vec<TagListItem>, sqlx::Error> {
    let query = format!(
        "{TAG_TREE}
         SELECT tag_display.*, system_key IS NOT NULL AS is_system FROM tag_display
         WHERE $1::integer IS NULL OR $1 = ANY(entity_type_ids) ORDER BY id"
    );
    sqlx::query_as(AssertSqlSafe(query))
        .bind(entity_type_id)
        .fetch_all(connection)
        .await
}

async fn assigned_tag_ids(
    connection: &mut PgConnection,
    entity_id: i32,
) -> Result<Vec<i32>, sqlx::Error> {
    sqlx::query_scalar("SELECT tag_id FROM entity_tags WHERE entity_id = $1 ORDER BY tag_id")
        .bind(entity_id)
        .fetch_all(connection)
        .await
}

pub async fn entity_tag_options(
    pool: &PgPool,
    entity_id: i32,
) -> Result<EntityTagOptions, SaveTagError> {
    let mut transaction = pool.begin().await?;
    sqlx::query("SET TRANSACTION ISOLATION LEVEL REPEATABLE READ, READ ONLY")
        .execute(&mut *transaction)
        .await?;
    let entity_type_id = sqlx::query_scalar("SELECT type_id FROM entities WHERE id = $1")
        .bind(entity_id)
        .fetch_optional(&mut *transaction)
        .await?
        .ok_or(SaveTagError::NotFound)?;
    let tags = load_tags(&mut transaction, Some(entity_type_id)).await?;
    let mut groups = load_groups(&mut transaction).await?;
    groups.retain(|group| {
        tags.iter()
            .any(|tag| tag.effective_group_id == Some(group.id))
    });
    let assigned_tag_ids = assigned_tag_ids(&mut transaction, entity_id).await?;
    transaction.commit().await?;
    Ok(EntityTagOptions {
        entity_type_id,
        tags,
        groups,
        assigned_tag_ids,
    })
}

pub async fn change_entity_tags(
    pool: &PgPool,
    entity_id: i32,
    request: &ChangeEntityTagsRequest,
) -> Result<(), SaveTagError> {
    let added = &request.add_tag_ids;
    let removed = &request.remove_tag_ids;
    if added.iter().any(|id| removed.contains(id)) {
        return Err(SaveTagError::InvalidAssignment);
    }

    let mut transaction = pool.begin().await?;
    // Keep the catalog stable while validating changes to this entity.
    lock_tag_reads(&mut transaction).await?;
    let entity_type_id =
        sqlx::query_scalar("SELECT type_id FROM entities WHERE id = $1 FOR NO KEY UPDATE")
            .bind(entity_id)
            .fetch_optional(&mut *transaction)
            .await?
            .ok_or(SaveTagError::NotFound)?;
    let tags = load_tags(&mut transaction, Some(entity_type_id)).await?;
    let mut selected: HashSet<_> = assigned_tag_ids(&mut transaction, entity_id)
        .await?
        .into_iter()
        .collect();
    let is_allowed = |id: &i32| tags.iter().any(|tag| tag.id == *id);
    if added.iter().any(|id| !is_allowed(id))
        || removed
            .iter()
            .any(|id| !is_allowed(id) && !selected.contains(id))
    {
        return Err(SaveTagError::InvalidAssignment);
    }

    selected.retain(|id| !removed.contains(id));
    selected.extend(added.iter().copied());
    let groups = load_groups(&mut transaction).await?;
    for group in groups.iter().filter(|group| !group.allow_multiple) {
        let group_tags = || {
            tags.iter()
                .filter(|tag| tag.effective_group_id == Some(group.id))
        };
        if group_tags().any(|tag| added.contains(&tag.id))
            && group_tags()
                .filter(|tag| selected.contains(&tag.id))
                .count()
                > 1
        {
            return Err(SaveTagError::InvalidAssignment);
        }
    }

    sqlx::query("DELETE FROM entity_tags WHERE entity_id = $1 AND tag_id = ANY($2::integer[])")
        .bind(entity_id)
        .bind(removed.as_slice())
        .execute(&mut *transaction)
        .await?;
    sqlx::query(
        "INSERT INTO entity_tags (entity_id, tag_id)
         SELECT $1, tag_id FROM unnest($2::integer[]) AS selected(tag_id)
         ON CONFLICT (entity_id, tag_id) DO NOTHING",
    )
    .bind(entity_id)
    .bind(added.as_slice())
    .execute(&mut *transaction)
    .await?;
    transaction.commit().await?;
    Ok(())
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

pub async fn set_system_tag_types(
    pool: &PgPool,
    tag_id: i32,
    type_ids: &[i32],
) -> Result<(), SaveTagError> {
    let mut transaction = pool.begin().await?;
    lock_tag_writes(&mut transaction).await?;
    let is_system: bool =
        sqlx::query_scalar("SELECT system_key IS NOT NULL FROM tags WHERE id = $1")
            .bind(tag_id)
            .fetch_optional(&mut *transaction)
            .await?
            .ok_or(SaveTagError::NotFound)?;
    if !is_system {
        return Err(SaveTagError::InvalidAssignment);
    }
    sqlx::query("DELETE FROM tag_entity_types WHERE tag_id = $1")
        .bind(tag_id)
        .execute(&mut *transaction)
        .await?;
    insert_entity_types(&mut transaction, tag_id, type_ids).await?;
    transaction.commit().await?;
    Ok(())
}

async fn validate_parent(
    connection: &mut PgConnection,
    id: Option<i32>,
    request: &SaveTagRequest,
) -> Result<(), SaveTagError> {
    let tags = load_tags(&mut *connection, None).await?;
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

pub async fn lock_tag_reads(connection: &mut PgConnection) -> Result<(), sqlx::Error> {
    sqlx::query("LOCK TABLE tags IN SHARE MODE")
        .execute(connection)
        .await?;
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
