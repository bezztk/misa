use crate::models::entity::{EntityRelationType, EntityType};
use crate::models::journal::{
    CreateJournalEntry, CreateJournalRelation, JournalEntry, JournalPeriodType, JournalPrompt,
    JournalRelation, JournalRelationTarget, JournalVariant,
};
use crate::models::media_asset::IconAppearance;
use crate::repositories::{entity_relation_repository, entity_repository};
use chrono::NaiveDate;
use sqlx::PgPool;
use std::collections::HashMap;

pub async fn get_prompts(pool: &PgPool) -> Result<Vec<JournalPrompt>, sqlx::Error> {
    sqlx::query_as(
        "SELECT prompt.id, prompt.period_type, prompt.title, prompt.icon_id, prompt.icon_color
         FROM journal_prompts prompt
         ORDER BY prompt.id",
    )
    .fetch_all(pool)
    .await
}

pub async fn get_month_entries(
    pool: &PgPool,
    month: NaiveDate,
) -> Result<Vec<JournalEntry>, sqlx::Error> {
    let mut entries = sqlx::query_as::<_, JournalEntry>(
        "WITH month AS (
             SELECT date_trunc('month', $1::date::timestamp)::date AS first_day
         ), bounds AS (
             SELECT first_day, (first_day + interval '1 month')::date AS next_month,
                    date_trunc('year', first_day::timestamp)::date AS year_start
             FROM month
         )
         SELECT entry.id, entry.prompt_id, entry.content, entry.content_en, entry.content_tr,
                entry.date, entry.created_at, entry.updated_at
         FROM journal_entries entry
         JOIN journal_prompts prompt ON prompt.id = entry.prompt_id
         CROSS JOIN bounds
         WHERE (prompt.period_type IN ($2, $4) AND entry.date >= first_day AND entry.date < next_month)
            OR (prompt.period_type = $3
                AND entry.date >= date_trunc('week', first_day::timestamp)::date
                AND entry.date < date_trunc('week', (next_month - 1)::timestamp)::date + 7)
            OR (prompt.period_type = $5 AND entry.date >= year_start
                AND entry.date < (year_start + interval '1 year')::date)
         ORDER BY entry.date, entry.created_at, entry.id",
    )
    .bind(month)
    .bind(JournalPeriodType::Daily)
    .bind(JournalPeriodType::Weekly)
    .bind(JournalPeriodType::Monthly)
    .bind(JournalPeriodType::Yearly)
    .fetch_all(pool)
    .await?;
    let entry_ids: Vec<_> = entries.iter().map(|entry| entry.id).collect();
    let mut relations = HashMap::<_, Vec<_>>::new();
    for relation in get_entry_relations(pool, &entry_ids).await? {
        relations
            .entry(relation.entry_id)
            .or_default()
            .push(relation);
    }
    for entry in &mut entries {
        entry.relations = relations.remove(&entry.id).unwrap_or_default();
    }
    Ok(entries)
}

pub async fn update_prompt_icon(
    pool: &PgPool,
    id: i32,
    appearance: &IconAppearance,
) -> Result<bool, sqlx::Error> {
    let result =
        sqlx::query("UPDATE journal_prompts SET icon_id = $2, icon_color = $3 WHERE id = $1")
            .bind(id)
            .bind(appearance.icon_id)
            .bind(appearance.icon_color.as_deref())
            .execute(pool)
            .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn create_entry(pool: &PgPool, entry: &CreateJournalEntry) -> Result<(), sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let id = entity_repository::create_entity(&mut transaction, EntityType::JournalEntry).await?;
    sqlx::query(
        "INSERT INTO journal_entries (id, prompt_id, content, date) VALUES ($1, $2, $3, $4)",
    )
    .bind(id)
    .bind(entry.prompt_id)
    .bind(&entry.content)
    .bind(entry.date)
    .execute(&mut *transaction)
    .await?;
    transaction.commit().await
}

pub async fn update_entry(pool: &PgPool, id: i32, content: &str) -> Result<bool, sqlx::Error> {
    let result =
        sqlx::query("UPDATE journal_entries SET content = $2, updated_at = now() WHERE id = $1")
            .bind(id)
            .bind(content)
            .execute(pool)
            .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn delete_entry(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    entity_repository::delete_entity(pool, id, EntityType::JournalEntry).await
}

pub async fn set_entry_variant(
    pool: &PgPool,
    id: i32,
    variant: JournalVariant,
    content: Option<&str>,
) -> Result<bool, sqlx::Error> {
    let query = match variant {
        JournalVariant::English => {
            "UPDATE journal_entries entry SET content_en = $2, updated_at = now()
             FROM journal_prompts prompt
             WHERE entry.id = $1 AND prompt.id = entry.prompt_id AND prompt.period_type = $3"
        }
        JournalVariant::Turkish => {
            "UPDATE journal_entries entry SET content_tr = $2, updated_at = now()
             FROM journal_prompts prompt
             WHERE entry.id = $1 AND prompt.id = entry.prompt_id AND prompt.period_type = $3"
        }
    };
    let result = sqlx::query(query)
        .bind(id)
        .bind(content)
        .bind(JournalPeriodType::Daily)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn get_entry_relations(
    pool: &PgPool,
    entry_ids: &[i32],
) -> Result<Vec<JournalRelation>, sqlx::Error> {
    sqlx::query_as(
        "SELECT relation.id, entry.id AS entry_id, other.id AS target_id,
                COALESCE(task.name, node.name, idea.title, calendar.name,
                         NULLIF(BTRIM(person.display_name), ''),
                         NULLIF(BTRIM(CONCAT_WS(' ', NULLIF(BTRIM(person.first_name), ''),
                                                    NULLIF(BTRIM(person.last_name), ''))), ''),
                         'Unbenannte Person') AS target_name,
                other.type_id AS target_kind, relation.relation_type_id
         FROM journal_entries entry
         JOIN entity_relations relation
             ON entry.id IN (relation.source_entity_id, relation.target_entity_id)
         JOIN entities other ON other.id = CASE
             WHEN relation.source_entity_id = entry.id THEN relation.target_entity_id
             ELSE relation.source_entity_id
         END
         LEFT JOIN systemtasks task ON task.entity_id = other.id
         LEFT JOIN persons person ON person.entity_id = other.id
         LEFT JOIN knowledge_nodes node ON node.entity_id = other.id
         LEFT JOIN ideas idea ON idea.id = other.id
         LEFT JOIN calendar_entries calendar ON calendar.entity_id = other.id
         WHERE entry.id = ANY($1) AND relation.relation_type_id = $2
           AND COALESCE(task.entity_id, person.entity_id, node.entity_id, idea.id, calendar.entity_id) IS NOT NULL
         ORDER BY entry.id, target_name, other.id",
    )
    .bind(entry_ids)
    .bind(EntityRelationType::RelatesTo as i32)
    .fetch_all(pool)
    .await
}

pub async fn get_additional_relation_targets(
    pool: &PgPool,
) -> Result<Vec<JournalRelationTarget>, sqlx::Error> {
    sqlx::query_as(
        "SELECT entity_id AS target_id, name AS target_name, $1::integer AS target_kind FROM knowledge_nodes
         UNION ALL SELECT id, title, $2 FROM ideas
         UNION ALL SELECT entity_id, name, $3 FROM calendar_entries
         ORDER BY target_name, target_id",
    )
    .bind(EntityType::DomainNode as i32)
    .bind(EntityType::Idea as i32)
    .bind(EntityType::CalendarEntry as i32)
    .fetch_all(pool)
    .await
}

pub async fn create_entry_relation(
    pool: &PgPool,
    entry_id: i32,
    target: CreateJournalRelation,
) -> Result<Option<bool>, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let entities: Vec<i32> = sqlx::query_scalar(
        "SELECT id FROM entities
         WHERE (id = $1 AND type_id = $2) OR (id = $3 AND type_id = $4)
         ORDER BY id FOR KEY SHARE",
    )
    .bind(entry_id)
    .bind(EntityType::JournalEntry as i32)
    .bind(target.target_id)
    .bind(target.target_kind as i32)
    .fetch_all(&mut *transaction)
    .await?;
    let [source_id, target_id] = entities.as_slice() else {
        return Ok(None);
    };
    let created = entity_relation_repository::link(
        &mut transaction,
        *source_id,
        *target_id,
        EntityRelationType::RelatesTo,
    )
    .await?;
    transaction.commit().await?;
    Ok(Some(created))
}

pub async fn delete_entry_relation(
    pool: &PgPool,
    entry_id: i32,
    relation_id: i32,
) -> Result<bool, sqlx::Error> {
    let result = sqlx::query(
        "DELETE FROM entity_relations relation USING journal_entries entry
         WHERE entry.id = $1 AND relation.id = $2 AND relation.relation_type_id = $3
           AND entry.id IN (relation.source_entity_id, relation.target_entity_id)",
    )
    .bind(entry_id)
    .bind(relation_id)
    .bind(EntityRelationType::RelatesTo as i32)
    .execute(pool)
    .await?;
    Ok(result.rows_affected() != 0)
}
