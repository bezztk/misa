use crate::models::entity::EntityType;
use crate::models::person::{Person, PersonSocialAccount, SavePersonRequest};
use crate::repositories::{comment_repository, entity_repository};
use serde_json::json;
use sqlx::PgPool;
use std::collections::{HashMap, HashSet};

const PERSON_QUERY: &str =
    "SELECT person.*,
            COALESCE((
                SELECT jsonb_agg(
                    jsonb_build_object('id', id, 'platform', platform, 'username', username, 'url', url)
                    ORDER BY id
                )
                FROM person_social_accounts WHERE person_id = person.entity_id
            ), '[]'::jsonb) AS social_accounts,
            ARRAY(
                SELECT tag.name FROM entity_tags AS assignment
                JOIN tags AS tag ON tag.id = assignment.tag_id
                WHERE assignment.entity_id = person.entity_id AND (
                    tag.system_key IS NULL OR EXISTS (
                        SELECT 1 FROM tag_entity_types AS allowed
                        WHERE allowed.tag_id = tag.id AND allowed.entity_type_id = entity.type_id
                    )
                )
                ORDER BY lower(tag.name), tag.name, tag.id
            ) AS tags
     FROM persons person
     JOIN entities entity ON entity.id = person.entity_id
     WHERE $1::integer IS NULL OR person.entity_id = $1
     ORDER BY person.entity_id";

const HISTORY_FIELDS: [(i32, &str); 17] = [
    (1, "first_name"),
    (2, "last_name"),
    (3, "display_name"),
    (4, "birth_date"),
    (5, "death_date"),
    (6, "gender"),
    (7, "birthplace"),
    (8, "nationality"),
    (9, "description"),
    (10, "email"),
    (11, "phone_number"),
    (12, "residence"),
    (13, "address"),
    (14, "website"),
    (17, "birth_date_text"),
    (18, "death_date_text"),
    (19, "deathplace"),
];
const SOCIAL_ACCOUNTS_FIELD: i32 = 16;

pub enum SavePersonOutcome {
    Saved(i32),
    NotFound,
    InvalidAccount,
}

pub async fn list(pool: &PgPool) -> Result<Vec<Person>, sqlx::Error> {
    let mut persons = sqlx::query_as::<_, Person>(PERSON_QUERY)
        .bind(None::<i32>)
        .fetch_all(pool)
        .await?;
    let ids = persons
        .iter()
        .map(|person| person.entity_id)
        .collect::<Vec<_>>();
    let mut comments_by_id = HashMap::<_, Vec<_>>::new();
    for comment in comment_repository::get_comments_for_entities(pool, &ids).await? {
        comments_by_id
            .entry(comment.entity_id)
            .or_default()
            .push(comment);
    }
    for person in &mut persons {
        person.comments = comments_by_id.remove(&person.entity_id).unwrap_or_default();
    }
    Ok(persons)
}

pub async fn save(
    pool: &PgPool,
    id: Option<i32>,
    person: &SavePersonRequest,
) -> Result<SavePersonOutcome, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let (id, previous) = if let Some(id) = id {
        let entity = sqlx::query_scalar::<_, i32>(
            "SELECT id FROM entities WHERE id = $1 AND type_id = $2 FOR UPDATE",
        )
        .bind(id)
        .bind(EntityType::Person as i32)
        .fetch_optional(&mut *transaction)
        .await?;
        if entity.is_none() {
            return Ok(SavePersonOutcome::NotFound);
        }
        let previous = sqlx::query_as::<_, Person>(PERSON_QUERY)
            .bind(id)
            .fetch_one(&mut *transaction)
            .await?;
        (id, Some(previous))
    } else {
        let id = entity_repository::create_entity(&mut transaction, EntityType::Person).await?;
        (id, None)
    };

    let mut removed_accounts = previous
        .iter()
        .flat_map(|person| &person.social_accounts.0)
        .filter_map(|account| account.id)
        .collect::<HashSet<_>>();
    for account in &person.social_accounts {
        if let Some(account_id) = account.id
            && !removed_accounts.remove(&account_id)
        {
            return Ok(SavePersonOutcome::InvalidAccount);
        }
    }

    let fields = &person.fields;
    sqlx::query(
        "INSERT INTO persons
             (entity_id, first_name, last_name, display_name, birth_date, death_date, gender,
              birthplace, nationality, description, email, phone_number, residence, address,
              website, birth_date_text, death_date_text, deathplace)
         VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11, $12, $13, $14, $15, $16, $17, $18)
         ON CONFLICT (entity_id) DO UPDATE SET
             first_name = EXCLUDED.first_name, last_name = EXCLUDED.last_name,
             display_name = EXCLUDED.display_name, birth_date = EXCLUDED.birth_date,
             death_date = EXCLUDED.death_date, gender = EXCLUDED.gender,
             birthplace = EXCLUDED.birthplace, nationality = EXCLUDED.nationality,
             description = EXCLUDED.description, email = EXCLUDED.email,
             phone_number = EXCLUDED.phone_number, residence = EXCLUDED.residence,
             address = EXCLUDED.address, website = EXCLUDED.website,
             birth_date_text = EXCLUDED.birth_date_text, death_date_text = EXCLUDED.death_date_text,
             deathplace = EXCLUDED.deathplace",
    )
    .bind(id)
    .bind(&fields.first_name)
    .bind(&fields.last_name)
    .bind(&fields.display_name)
    .bind(fields.birth_date)
    .bind(fields.death_date)
    .bind(&fields.gender)
    .bind(&fields.birthplace)
    .bind(&fields.nationality)
    .bind(&fields.description)
    .bind(&fields.email)
    .bind(&fields.phone_number)
    .bind(&fields.residence)
    .bind(&fields.address)
    .bind(&fields.website)
    .bind(&fields.birth_date_text)
    .bind(&fields.death_date_text)
    .bind(&fields.deathplace)
    .execute(&mut *transaction)
    .await?;

    if !removed_accounts.is_empty() {
        let removed_ids = removed_accounts.into_iter().collect::<Vec<_>>();
        sqlx::query("DELETE FROM person_social_accounts WHERE person_id = $1 AND id = ANY($2)")
            .bind(id)
            .bind(removed_ids)
            .execute(&mut *transaction)
            .await?;
    }
    for account in &person.social_accounts {
        let fields = &account.fields;
        let query = if let Some(account_id) = account.id {
            sqlx::query(
                "UPDATE person_social_accounts SET platform = $2, username = $3, url = $4
                 WHERE person_id = $1 AND id = $5",
            )
            .bind(id)
            .bind(&fields.platform)
            .bind(&fields.username)
            .bind(&fields.url)
            .bind(account_id)
        } else {
            sqlx::query(
                "INSERT INTO person_social_accounts (person_id, platform, username, url)
                 VALUES ($1, $2, $3, $4)",
            )
            .bind(id)
            .bind(&fields.platform)
            .bind(&fields.username)
            .bind(&fields.url)
        };
        query.execute(&mut *transaction).await?;
    }

    if let Some(previous) = previous {
        let old = json!(previous.fields);
        let new = json!(fields);
        for (field_id, field) in HISTORY_FIELDS {
            if old[field] != new[field] {
                entity_repository::create_field_version(
                    &mut transaction,
                    id,
                    EntityType::Person,
                    field_id,
                    old[field].clone(),
                    new[field].clone(),
                )
                .await?;
            }
        }

        let saved = sqlx::query_as::<_, Person>(PERSON_QUERY)
            .bind(id)
            .fetch_one(&mut *transaction)
            .await?;
        let old_accounts = account_values(&previous.social_accounts.0);
        let new_accounts = account_values(&saved.social_accounts.0);
        if old_accounts != new_accounts {
            entity_repository::create_field_version(
                &mut transaction,
                id,
                EntityType::Person,
                SOCIAL_ACCOUNTS_FIELD,
                old_accounts,
                new_accounts,
            )
            .await?;
        }
    }
    transaction.commit().await?;
    Ok(SavePersonOutcome::Saved(id))
}

fn account_values(accounts: &[PersonSocialAccount]) -> serde_json::Value {
    json!(
        accounts
            .iter()
            .map(|account| &account.fields)
            .collect::<Vec<_>>()
    )
}
