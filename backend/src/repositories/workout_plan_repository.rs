use sqlx::{PgPool, Postgres, Transaction};

use crate::api::error::{ApiError, ApiResult};
use crate::models::entity::EntityType;
use crate::models::workout_plan::{UpdateWorkoutPlanExercise, WorkoutPlan, WorkoutPlanExercise};
use crate::repositories::entity_repository;

pub async fn list(
    pool: &PgPool,
    exclude_exercise_id: Option<i32>,
) -> Result<Vec<WorkoutPlan>, sqlx::Error> {
    sqlx::query_as(
        "SELECT plan.entity_id, plan.name, routine.id AS routine_id
         FROM workout_plans plan
         LEFT JOIN routines routine ON routine.workout_plan_id = plan.entity_id
         WHERE NOT EXISTS (
             SELECT 1 FROM workout_plan_exercises entry
             WHERE entry.workout_plan_id = plan.entity_id AND entry.exercise_id = $1
         )
         ORDER BY plan.name, plan.entity_id",
    )
    .bind(exclude_exercise_id)
    .fetch_all(pool)
    .await
}

pub async fn create(pool: &PgPool, name: &str) -> Result<i32, sqlx::Error> {
    let mut transaction = pool.begin().await?;
    let id = entity_repository::create_entity(&mut transaction, EntityType::WorkoutPlan).await?;
    sqlx::query("INSERT INTO workout_plans (entity_id, name) VALUES ($1, $2)")
        .bind(id)
        .bind(name)
        .execute(&mut *transaction)
        .await?;
    transaction.commit().await?;
    Ok(id)
}

pub async fn rename(pool: &PgPool, id: i32, name: &str) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("UPDATE workout_plans SET name = $2 WHERE entity_id = $1")
        .bind(id)
        .bind(name)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() != 0)
}

pub async fn delete(pool: &PgPool, id: i32) -> ApiResult<()> {
    match entity_repository::delete_entity(pool, id, EntityType::WorkoutPlan).await {
        Ok(true) => Ok(()),
        Ok(false) => Err(ApiError::NotFound),
        Err(error)
            if error
                .as_database_error()
                .is_some_and(|e| e.is_foreign_key_violation()) =>
        {
            Err(ApiError::Conflict)
        }
        Err(error) => Err(error.into()),
    }
}

pub async fn exercises(pool: &PgPool, id: i32) -> Result<Vec<WorkoutPlanExercise>, sqlx::Error> {
    sqlx::query_as(
        "SELECT entry.exercise_id, exercise.name, exercise.image_media_asset_id, entry.position,
                entry.prescription, entry.weight_kg::double precision AS weight_kg
         FROM workout_plan_exercises entry
         JOIN fitness_exercises exercise ON exercise.entity_id = entry.exercise_id
         WHERE entry.workout_plan_id = $1
         ORDER BY entry.position",
    )
    .bind(id)
    .fetch_all(pool)
    .await
}

async fn lock_plan(transaction: &mut Transaction<'_, Postgres>, id: i32) -> ApiResult<()> {
    sqlx::query_scalar::<_, i32>(
        "SELECT entity_id FROM workout_plans WHERE entity_id = $1 FOR UPDATE",
    )
    .bind(id)
    .fetch_optional(&mut **transaction)
    .await?
    .ok_or(ApiError::NotFound)?;
    Ok(())
}

pub async fn add_exercise(pool: &PgPool, id: i32, exercise_id: i32) -> ApiResult<()> {
    let mut transaction = pool.begin().await?;
    lock_plan(&mut transaction, id).await?;
    let result = sqlx::query(
        "INSERT INTO workout_plan_exercises (workout_plan_id, exercise_id, position)
         SELECT $1, $2, COALESCE(max(position), 0) + 1
         FROM workout_plan_exercises WHERE workout_plan_id = $1
         ON CONFLICT (workout_plan_id, exercise_id) DO NOTHING",
    )
    .bind(id)
    .bind(exercise_id)
    .execute(&mut *transaction)
    .await;
    let inserted = match result {
        Err(error)
            if error
                .as_database_error()
                .is_some_and(|e| e.is_foreign_key_violation()) =>
        {
            return Err(ApiError::NotFound);
        }
        result => result?.rows_affected(),
    };
    if inserted == 0 {
        return Err(ApiError::Conflict);
    }
    transaction.commit().await?;
    Ok(())
}

pub async fn update_exercise(
    pool: &PgPool,
    id: i32,
    exercise_id: i32,
    exercise: &UpdateWorkoutPlanExercise,
) -> ApiResult<()> {
    let mut transaction = pool.begin().await?;
    lock_plan(&mut transaction, id).await?;
    let (previous, last): (i32, i32) = sqlx::query_as(
        "SELECT position, (SELECT max(position) FROM workout_plan_exercises WHERE workout_plan_id = $1)
         FROM workout_plan_exercises WHERE workout_plan_id = $1 AND exercise_id = $2",
    )
    .bind(id)
    .bind(exercise_id)
    .fetch_optional(&mut *transaction)
    .await?
    .ok_or(ApiError::NotFound)?;
    let position = exercise.position.unwrap_or(previous);
    if !(1..=last).contains(&position) {
        return Err(ApiError::BadRequest);
    }

    sqlx::query(
        "UPDATE workout_plan_exercises
         SET position = CASE WHEN exercise_id = $2 THEN new_position
                             WHEN new_position < old_position THEN position + 1 ELSE position - 1 END,
             prescription = CASE WHEN exercise_id = $2 THEN $5 ELSE prescription END,
             weight_kg = CASE WHEN exercise_id = $2 THEN $6::double precision::numeric ELSE weight_kg END
         FROM (SELECT $3::int AS old_position, $4::int AS new_position) move
         WHERE workout_plan_id = $1
           AND position BETWEEN LEAST(old_position, new_position) AND GREATEST(old_position, new_position)",
    )
    .bind(id)
    .bind(exercise_id)
    .bind(previous)
    .bind(position)
    .bind(exercise.prescription.trim())
    .bind(exercise.weight_kg)
    .execute(&mut *transaction)
    .await?;
    transaction.commit().await?;
    Ok(())
}

pub async fn remove_exercise(pool: &PgPool, id: i32, exercise_id: i32) -> ApiResult<()> {
    let mut transaction = pool.begin().await?;
    lock_plan(&mut transaction, id).await?;
    let position: i32 = sqlx::query_scalar(
        "DELETE FROM workout_plan_exercises WHERE workout_plan_id = $1 AND exercise_id = $2
         RETURNING position",
    )
    .bind(id)
    .bind(exercise_id)
    .fetch_optional(&mut *transaction)
    .await?
    .ok_or(ApiError::NotFound)?;
    sqlx::query(
        "UPDATE workout_plan_exercises SET position = position - 1
         WHERE workout_plan_id = $1 AND position > $2",
    )
    .bind(id)
    .bind(position)
    .execute(&mut *transaction)
    .await?;
    transaction.commit().await?;
    Ok(())
}
