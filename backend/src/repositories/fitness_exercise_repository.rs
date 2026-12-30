use std::collections::BTreeMap;

use sqlx::{PgConnection, PgPool, Postgres, QueryBuilder, types::Json};

use crate::models::entity::EntityType;
use crate::models::fitness_exercise::{FitnessCatalog, FitnessExerciseDetails};
use crate::repositories::entity_repository;

pub async fn catalog(pool: &PgPool) -> Result<FitnessCatalog, sqlx::Error> {
    let Json(catalog) = sqlx::query_scalar(
        "WITH cards AS (
             SELECT entity_id, name, body_part_id, equipment_id, target_id, image_media_asset_id,
                    ARRAY(SELECT muscle_id FROM fitness_exercise_secondary_muscles
                          WHERE exercise_id = fitness_exercises.entity_id
                          ORDER BY muscle_id) AS secondary_muscle_ids
             FROM fitness_exercises
         )
         SELECT jsonb_build_object(
             'exercises', (SELECT COALESCE(jsonb_agg(cards ORDER BY name, entity_id), '[]'::jsonb) FROM cards),
             'body_parts', (SELECT COALESCE(jsonb_agg(part ORDER BY name, id), '[]'::jsonb)
                            FROM fitness_body_parts part),
             'equipment', (SELECT COALESCE(jsonb_agg(equipment ORDER BY name, id), '[]'::jsonb)
                           FROM fitness_equipment equipment),
             'muscles', (SELECT COALESCE(jsonb_agg(muscle ORDER BY name, id), '[]'::jsonb)
                         FROM fitness_muscles muscle)
         )",
    )
    .fetch_one(pool)
    .await?;
    Ok(catalog)
}

pub async fn details(
    pool: &PgPool,
    entity_id: i32,
) -> Result<Option<FitnessExerciseDetails>, sqlx::Error> {
    sqlx::query_as(
        "SELECT exercise.entity_id, exercise.name, exercise.muscle_group_id, exercise.gif_media_asset_id,
                exercise.instruction_steps, asset.title AS media_title,
                muscle_group.name AS muscle_group_name, target.name AS target_name,
                ARRAY(SELECT muscle.name FROM fitness_exercise_secondary_muscles secondary
                      JOIN fitness_muscles muscle ON muscle.id = secondary.muscle_id
                      WHERE secondary.exercise_id = exercise.entity_id) AS secondary_muscle_names
         FROM fitness_exercises exercise
         JOIN fitness_muscles muscle_group ON muscle_group.id = exercise.muscle_group_id
         JOIN fitness_muscles target ON target.id = exercise.target_id
         JOIN media_assets asset ON asset.entity_id = exercise.gif_media_asset_id
         WHERE exercise.entity_id = $1",
    )
    .bind(entity_id)
    .fetch_optional(pool)
    .await
}

pub struct NewFitnessExercise<'a> {
    pub name: &'a str,
    pub body_part_id: i32,
    pub equipment_id: i32,
    pub target_id: i32,
    pub muscle_group_id: i32,
    pub secondary_muscle_ids: &'a [i32],
    pub instruction_steps: &'a [String],
    pub image_media_asset_id: i32,
    pub gif_media_asset_id: i32,
    pub media_id: &'a str,
}

pub enum Lookup {
    BodyParts,
    Equipment,
    Muscles,
}

pub async fn upsert_lookup(
    connection: &mut PgConnection,
    lookup: Lookup,
    names: &[&str],
) -> Result<BTreeMap<String, i32>, sqlx::Error> {
    let table = match lookup {
        Lookup::BodyParts => "fitness_body_parts",
        Lookup::Equipment => "fitness_equipment",
        Lookup::Muscles => "fitness_muscles",
    };
    let mut insert = QueryBuilder::<Postgres>::new("INSERT INTO ");
    insert
        .push(table)
        .push(" (name) SELECT name FROM unnest(")
        .push_bind(names)
        .push("::text[]) AS names(name) ORDER BY name ON CONFLICT (name) DO NOTHING");
    insert.build().execute(&mut *connection).await?;

    let mut select = QueryBuilder::<Postgres>::new("SELECT name, id FROM ");
    select
        .push(table)
        .push(" WHERE name = ANY(")
        .push_bind(names)
        .push(")");
    let entries = select.build_query_as().fetch_all(connection).await?;
    Ok(entries.into_iter().collect())
}

pub async fn exists(connection: &mut PgConnection, media_id: &str) -> Result<bool, sqlx::Error> {
    sqlx::query_scalar("SELECT EXISTS (SELECT 1 FROM fitness_exercises WHERE media_id = $1)")
        .bind(media_id)
        .fetch_one(connection)
        .await
}

pub async fn insert(
    connection: &mut PgConnection,
    exercise: NewFitnessExercise<'_>,
) -> Result<(), sqlx::Error> {
    let entity_id =
        entity_repository::create_entity(connection, EntityType::FitnessExercise).await?;
    sqlx::query(
        "INSERT INTO fitness_exercises
             (entity_id, name, body_part_id, equipment_id, target_id, muscle_group_id,
              instruction_steps, image_media_asset_id, gif_media_asset_id, media_id)
         VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10)",
    )
    .bind(entity_id)
    .bind(exercise.name)
    .bind(exercise.body_part_id)
    .bind(exercise.equipment_id)
    .bind(exercise.target_id)
    .bind(exercise.muscle_group_id)
    .bind(exercise.instruction_steps)
    .bind(exercise.image_media_asset_id)
    .bind(exercise.gif_media_asset_id)
    .bind(exercise.media_id)
    .execute(&mut *connection)
    .await?;

    sqlx::query(
        "INSERT INTO fitness_exercise_secondary_muscles (exercise_id, muscle_id)
         SELECT DISTINCT $1::int, muscle_id FROM unnest($2::int[]) AS muscles(muscle_id)",
    )
    .bind(entity_id)
    .bind(exercise.secondary_muscle_ids)
    .execute(connection)
    .await?;
    Ok(())
}
