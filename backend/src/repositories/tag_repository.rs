use crate::models::tag::{
    ChangeEntityTagsRequest, EntityTagOptions, SaveTagClassificationRequest, SaveTagGroupRequest,
    SaveTagRequest, TagCatalog, TagClassification, TagClassificationRole, TagGroupListItem,
    TagListItem, TagReference, TagStatistic,
};
use sqlx::{AssertSqlSafe, PgConnection, PgPool};
use std::collections::HashSet;

const RATING_RELATION_TYPE_ID: i32 = TagClassificationRole::Rating as i32;

pub(super) fn query_with_assigned_tags(
    query: &'static str,
    entity_id: &'static str,
) -> AssertSqlSafe<String> {
    let tags_column = format!(
        "COALESCE((
             SELECT jsonb_agg(
                 jsonb_build_object(
                     'id', tag.id, 'name', tag.name, 'color', tag.color, 'icon_id', tag.icon_id,
                     'system_key', tag.system_key,
                     'is_rating', tag.parent_id IS NULL AND EXISTS (
                         SELECT 1 FROM tag_group_entity_type_relations scope
                         WHERE scope.tag_group_id = tag.tag_group_id
                           AND scope.relation_type_id = {RATING_RELATION_TYPE_ID}
                           AND scope.entity_type_id = entity.type_id
                     )
                 )
                 ORDER BY lower(tag.name), tag.name, tag.id
             )
             FROM entity_tags AS assignment
             JOIN entities AS entity ON entity.id = assignment.entity_id
             JOIN tags AS tag ON tag.id = assignment.tag_id
             WHERE assignment.entity_id = {entity_id}
         ), '[]'::jsonb) AS tags"
    );
    // The query template and SQL expressions are literals at the call sites.
    AssertSqlSafe(query.replace("{assigned_tags}", &tags_column))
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
    let groups = load_groups(&mut transaction).await?;
    let tags = load_tags(&mut transaction).await?;
    let primary_classifications = load_classifications(
        &mut transaction,
        TagClassificationRole::PrimaryClassification,
    )
    .await?;
    let rating_classifications =
        load_classifications(&mut transaction, TagClassificationRole::Rating).await?;
    transaction.commit().await?;

    Ok(TagCatalog {
        tags,
        groups,
        primary_classifications,
        rating_classifications,
    })
}

async fn load_classifications(
    connection: &mut PgConnection,
    role: TagClassificationRole,
) -> Result<Vec<TagClassification>, sqlx::Error> {
    sqlx::query_as(
        "SELECT kind.id AS entity_type_id, kind.name AS entity_type, relation.tag_group_id,
                relation.id IS NOT NULL AND relation.tag_group_id IS NULL AS system_reserved
         FROM entity_types kind
         LEFT JOIN tag_group_entity_type_relations relation
             ON relation.entity_type_id = kind.id AND relation.relation_type_id = $1
         ORDER BY kind.id",
    )
    .bind(role as i32)
    .fetch_all(connection)
    .await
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
                    entity_types.name AS entity_type,
                    COALESCE(NULLIF(btrim(COALESCE(
                        node.name, task.name, card.front, event.name, idea.title,
                        NULLIF(media.title, ''), media.original_title, routine.name, goal.name,
                        track.title, to_char(journal.date, 'DD.MM.YYYY'), dance.name,
                        exercise.name, plan.name, NULLIF(asset.title, ''), artwork.title,
                        asset.filename, NULLIF(source.title, ''), source.url, source.file_path,
                        NULLIF(entry.title, ''), left(entry.content, 120), book.title
                    )), ''), '#' || entity.id::text) AS name
             FROM branch
             JOIN entity_tags assignment ON assignment.tag_id = branch.id
             JOIN entities entity ON entity.id = assignment.entity_id
             JOIN entity_types ON entity_types.id = entity.type_id
             LEFT JOIN knowledge_nodes node ON node.entity_id = entity.id
             LEFT JOIN systemtasks task ON task.entity_id = entity.id
             LEFT JOIN flashcards card ON card.entity_id = entity.id
             LEFT JOIN calendar_entries event ON event.entity_id = entity.id
             LEFT JOIN ideas idea ON idea.id = entity.id
             LEFT JOIN media ON media.entity_id = entity.id
             LEFT JOIN routines routine ON routine.entity_id = entity.id
             LEFT JOIN goals goal ON goal.entity_id = entity.id
             LEFT JOIN tracks track ON track.entity_id = entity.id
             LEFT JOIN journal_entries journal ON journal.id = entity.id
             LEFT JOIN dances dance ON dance.entity_id = entity.id
             LEFT JOIN fitness_exercises exercise ON exercise.entity_id = entity.id
             LEFT JOIN workout_plans plan ON plan.entity_id = entity.id
             LEFT JOIN media_assets asset ON asset.entity_id = entity.id
             LEFT JOIN artworks artwork ON artwork.media_asset_id = asset.entity_id
             LEFT JOIN sources source ON source.entity_id = entity.id
             LEFT JOIN text_entries entry ON entry.entity_id = entity.id
             LEFT JOIN books book ON book.entity_id = entity.id
         )
         SELECT tag_id, entity_id, entity_type_id, entity_type, name FROM tag_references
         ORDER BY tag_id, lower(name), name, entity_id",
    )
    .bind(tag_id)
    .bind(group_id)
    .fetch_all(pool)
    .await
}

async fn load_groups(connection: &mut PgConnection) -> Result<Vec<TagGroupListItem>, sqlx::Error> {
    sqlx::query_as(
        "SELECT tag_group.id, tag_group.name, tag_group.allow_multiple,
                EXISTS (SELECT 1 FROM tag_group_entity_type_relations scope
                        WHERE scope.tag_group_id = tag_group.id AND scope.relation_type_id = $1) AS is_rating
         FROM tag_groups tag_group ORDER BY tag_group.id",
    )
    .bind(RATING_RELATION_TYPE_ID)
    .fetch_all(connection)
    .await
}

async fn load_tags(connection: &mut PgConnection) -> Result<Vec<TagListItem>, sqlx::Error> {
    sqlx::query_as(
        "WITH RECURSIVE tag_tree AS (
             SELECT id, name, description, parent_id, tag_group_id, system_key, color, icon_id, sort_order,
                    tag_group_id AS effective_group_id
             FROM tags WHERE parent_id IS NULL
             UNION ALL
             SELECT child.id, child.name, child.description, child.parent_id, child.tag_group_id,
                    child.system_key, child.color, child.icon_id, child.sort_order, parent.effective_group_id
             FROM tags child JOIN tag_tree parent ON child.parent_id = parent.id
         )
         SELECT id, name, description, parent_id, tag_group_id, system_key, color, icon_id, sort_order,
                CASE WHEN parent_id IS NOT NULL AND EXISTS (
                    SELECT 1 FROM tag_group_entity_type_relations scope
                    WHERE scope.tag_group_id = tag_tree.effective_group_id AND scope.relation_type_id = $1
                ) THEN NULL ELSE effective_group_id END AS effective_group_id
         FROM tag_tree ORDER BY id",
    )
    .bind(RATING_RELATION_TYPE_ID)
    .fetch_all(connection)
    .await
}

async fn unavailable_rating_groups(
    connection: &mut PgConnection,
    entity_type_id: i32,
) -> Result<Vec<i32>, sqlx::Error> {
    sqlx::query_scalar(
        "SELECT DISTINCT scope.tag_group_id
         FROM tag_group_entity_type_relations scope
         WHERE scope.relation_type_id = $1 AND scope.tag_group_id IS NOT NULL
           AND NOT EXISTS (
               SELECT 1 FROM tag_group_entity_type_relations allowed
               WHERE allowed.tag_group_id = scope.tag_group_id
                 AND allowed.entity_type_id = $2
           )",
    )
    .bind(RATING_RELATION_TYPE_ID)
    .bind(entity_type_id)
    .fetch_all(connection)
    .await
}

async fn is_rating_group(connection: &mut PgConnection, id: i32) -> Result<bool, sqlx::Error> {
    sqlx::query_scalar(
        "SELECT EXISTS (SELECT 1 FROM tag_group_entity_type_relations
                        WHERE tag_group_id = $1 AND relation_type_id = $2)",
    )
    .bind(id)
    .bind(RATING_RELATION_TYPE_ID)
    .fetch_one(connection)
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
    let unavailable = unavailable_rating_groups(&mut transaction, entity_type_id).await?;
    let assigned_tag_ids = assigned_tag_ids(&mut transaction, entity_id).await?;
    let mut tags = load_tags(&mut transaction).await?;
    tags.retain_mut(|tag| {
        if !tag
            .effective_group_id
            .is_some_and(|id| unavailable.contains(&id))
        {
            return true;
        }
        // Previously assigned tags remain removable after a classification is changed.
        tag.effective_group_id = None;
        assigned_tag_ids.contains(&tag.id)
    });
    let mut groups = load_groups(&mut transaction).await?;
    groups.retain(|group| !unavailable.contains(&group.id));
    transaction.commit().await?;
    Ok(EntityTagOptions {
        entity_type_id,
        tags,
        groups,
        assigned_tag_ids,
    })
}

pub async fn entity_tag_statistics(
    pool: &PgPool,
    entity_id: i32,
    selected_tag_ids: &[i32],
) -> Result<Vec<TagStatistic>, sqlx::Error> {
    sqlx::query_as(
        "WITH selected_tags AS (
             SELECT DISTINCT unnest($2::integer[]) AS tag_id
         ), assignments AS (
             SELECT assignment.entity_id, assignment.tag_id
             FROM entity_tags assignment
             JOIN entities entity ON entity.id = assignment.entity_id
             JOIN entities target ON target.id = $1 AND target.type_id = entity.type_id
         ), matching_entities AS (
             SELECT entity_id
             FROM assignments JOIN selected_tags USING (tag_id)
             WHERE entity_id <> $1
             GROUP BY entity_id
             HAVING count(*) = (SELECT count(*) FROM selected_tags)
         )
         SELECT assignment.tag_id, count(*) AS usage_count,
                count(matching_entities.entity_id) AS co_occurrence_count
         FROM assignments assignment
         LEFT JOIN matching_entities USING (entity_id)
         GROUP BY assignment.tag_id",
    )
    .bind(entity_id)
    .bind(selected_tag_ids)
    .fetch_all(pool)
    .await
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
    let entity_type_id = sqlx::query_scalar::<_, i32>(
        "SELECT type_id FROM entities WHERE id = $1 FOR NO KEY UPDATE",
    )
    .bind(entity_id)
    .fetch_optional(&mut *transaction)
    .await?
    .ok_or(SaveTagError::NotFound)?;
    let tags = load_tags(&mut transaction).await?;
    if !added
        .iter()
        .chain(removed)
        .all(|id| tags.iter().any(|tag| tag.id == *id))
    {
        return Err(SaveTagError::InvalidAssignment);
    }
    let unavailable = unavailable_rating_groups(&mut transaction, entity_type_id).await?;
    if tags.iter().any(|tag| {
        added.contains(&tag.id)
            && tag
                .effective_group_id
                .is_some_and(|id| unavailable.contains(&id))
    }) {
        return Err(SaveTagError::InvalidAssignment);
    }

    let mut selected: HashSet<_> = assigned_tag_ids(&mut transaction, entity_id)
        .await?
        .into_iter()
        .collect();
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

    let previous_group = if let Some(id) = id {
        let (is_system, group_id): (bool, Option<i32>) =
            sqlx::query_as("SELECT system_key IS NOT NULL, tag_group_id FROM tags WHERE id = $1")
                .bind(id)
                .fetch_optional(&mut *transaction)
                .await?
                .ok_or(SaveTagError::NotFound)?;
        if is_system {
            return Err(SaveTagError::SystemTag);
        }
        group_id
    } else {
        None
    };

    if let Some(parent_id) = request.parent_id {
        validate_parent(&mut transaction, id, parent_id).await?;
    }

    let name = request.name.trim();
    let description = request
        .description
        .as_deref()
        .map(str::trim)
        .filter(|value| !value.is_empty());
    let tag_id: i32 = if let Some(id) = id {
        sqlx::query_scalar(
            "UPDATE tags SET name = $2, parent_id = $3, tag_group_id = $4, color = $5, icon_id = $6, description = $7
             WHERE id = $1 RETURNING id",
        )
        .bind(id)
        .bind(name)
        .bind(request.parent_id)
        .bind(request.tag_group_id)
        .bind(request.color.as_deref())
        .bind(request.icon_id)
        .bind(description)
        .fetch_optional(&mut *transaction)
        .await?
        .ok_or(SaveTagError::NotFound)?
    } else {
        sqlx::query_scalar(
            "INSERT INTO tags (name, parent_id, tag_group_id, color, icon_id, description)
             VALUES ($1, $2, $3, $4, $5, $6) RETURNING id",
        )
        .bind(name)
        .bind(request.parent_id)
        .bind(request.tag_group_id)
        .bind(request.color.as_deref())
        .bind(request.icon_id)
        .bind(description)
        .fetch_one(&mut *transaction)
        .await?
    };

    if let Some(group_id) = request.tag_group_id
        && id.is_some()
        && previous_group != Some(group_id)
        && is_rating_group(&mut transaction, group_id).await?
    {
        // Moving a tag directly into the rating group changes its existing assignments.
        let invalid: bool = sqlx::query_scalar(
            "SELECT EXISTS (
                 SELECT 1 FROM entity_tags assignment
                 JOIN entities entity ON entity.id = assignment.entity_id
                 WHERE assignment.tag_id = $1 AND (
                     NOT EXISTS (
                         SELECT 1 FROM tag_group_entity_type_relations scope
                         WHERE scope.tag_group_id = $2 AND scope.entity_type_id = entity.type_id
                     )
                     OR EXISTS (
                         SELECT 1 FROM entity_tags other_assignment
                         JOIN tags tag ON tag.id = other_assignment.tag_id
                         WHERE other_assignment.entity_id = assignment.entity_id
                           AND other_assignment.tag_id <> $1
                           AND tag.tag_group_id = $2 AND tag.parent_id IS NULL
                     )
                 )
             )",
        )
        .bind(tag_id)
        .bind(group_id)
        .fetch_one(&mut *transaction)
        .await?;
        if invalid {
            return Err(SaveTagError::InvalidAssignment);
        }
    }
    transaction.commit().await?;
    Ok(tag_id)
}

async fn validate_parent(
    connection: &mut PgConnection,
    id: Option<i32>,
    parent_id: i32,
) -> Result<(), SaveTagError> {
    let tags = load_tags(connection).await?;
    let find_tag = |id| tags.iter().find(|tag| tag.id == id);
    let parent = find_tag(parent_id).ok_or(SaveTagError::InvalidParent)?;
    if parent.system_key.is_some() {
        return Err(SaveTagError::SystemTag);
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

pub async fn save_group(
    pool: &PgPool,
    id: Option<i32>,
    request: &SaveTagGroupRequest,
) -> Result<i32, SaveTagError> {
    let mut transaction = pool.begin().await?;
    lock_tag_writes(&mut transaction).await?;

    let name = request.name.trim();
    let group_id: i32 = if let Some(id) = id {
        if request.allow_multiple {
            let has_classification: bool = sqlx::query_scalar(
                "SELECT EXISTS (SELECT 1 FROM tag_group_entity_type_relations WHERE tag_group_id = $1)",
            )
            .bind(id)
            .fetch_one(&mut *transaction)
            .await?;
            if has_classification {
                return Err(SaveTagError::InvalidAssignment);
            }
        }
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

    transaction.commit().await?;
    Ok(group_id)
}

pub async fn save_group_classification(
    pool: &PgPool,
    group_id: i32,
    request: &SaveTagClassificationRequest,
) -> Result<(), SaveTagError> {
    let mut transaction = pool.begin().await?;
    lock_tag_writes(&mut transaction).await?;
    let allow_multiple =
        sqlx::query_scalar::<_, bool>("SELECT allow_multiple FROM tag_groups WHERE id = $1")
            .bind(group_id)
            .fetch_optional(&mut *transaction)
            .await?
            .ok_or(SaveTagError::NotFound)?;
    let entity_type_ids = &request.entity_type_ids;
    if allow_multiple && !entity_type_ids.is_empty() {
        return Err(SaveTagError::InvalidAssignment);
    }

    if request.role == TagClassificationRole::Rating && !entity_type_ids.is_empty() {
        let multiple_ratings: bool = sqlx::query_scalar(
            "SELECT EXISTS (
                 SELECT 1 FROM entity_tags assignment
                 JOIN entities entity ON entity.id = assignment.entity_id
                 JOIN tags tag ON tag.id = assignment.tag_id
                 WHERE entity.type_id = ANY($2::integer[])
                   AND tag.tag_group_id = $1 AND tag.parent_id IS NULL
                 GROUP BY entity.id HAVING count(*) > 1
             )",
        )
        .bind(group_id)
        .bind(entity_type_ids)
        .fetch_one(&mut *transaction)
        .await?;
        if multiple_ratings {
            return Err(SaveTagError::InvalidAssignment);
        }
    }

    let role_id = request.role as i32;
    sqlx::query(
        "DELETE FROM tag_group_entity_type_relations
         WHERE tag_group_id = $1 AND relation_type_id = $2
           AND entity_type_id <> ALL($3::integer[])",
    )
    .bind(group_id)
    .bind(role_id)
    .bind(entity_type_ids)
    .execute(&mut *transaction)
    .await?;
    sqlx::query(
        "INSERT INTO tag_group_entity_type_relations (tag_group_id, entity_type_id, relation_type_id)
         SELECT DISTINCT $1::integer, entity_type_id, $2::integer
         FROM unnest($3::integer[]) AS selected(entity_type_id)
         ON CONFLICT (tag_group_id, entity_type_id, relation_type_id) DO NOTHING",
    )
    .bind(group_id)
    .bind(role_id)
    .bind(entity_type_ids)
    .execute(&mut *transaction)
    .await?;

    transaction.commit().await?;
    Ok(())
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
    if is_rating_group(&mut transaction, id).await? {
        return Err(SaveTagError::SystemTag);
    }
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
    // Keep hierarchy and group rules consistent across tag and group saves.
    sqlx::query("LOCK TABLE tags IN SHARE ROW EXCLUSIVE MODE")
        .execute(connection)
        .await?;
    Ok(())
}
