use sqlx::PgPool;

use crate::models::body_measurement::{BodyMeasurement, BodyMeasurementFields};

pub async fn list(pool: &PgPool) -> Result<Vec<BodyMeasurement>, sqlx::Error> {
    sqlx::query_as(
        "SELECT id, measured_at,
                weight_kg::double precision AS weight_kg,
                height_cm::double precision AS height_cm,
                neck_cm::double precision AS neck_cm,
                shoulder_cm::double precision AS shoulder_cm,
                chest_cm::double precision AS chest_cm,
                waist_cm::double precision AS waist_cm,
                hip_cm::double precision AS hip_cm,
                upper_arm_flexed_cm::double precision AS upper_arm_flexed_cm,
                upper_arm_relaxed_cm::double precision AS upper_arm_relaxed_cm,
                forearm_cm::double precision AS forearm_cm,
                thigh_cm::double precision AS thigh_cm,
                calf_cm::double precision AS calf_cm
         FROM fitness_body_measurements ORDER BY measured_at DESC, id DESC",
    )
    .fetch_all(pool)
    .await
}

pub async fn save(
    pool: &PgPool,
    id: Option<i32>,
    fields: &BodyMeasurementFields,
) -> Result<Option<i32>, sqlx::Error> {
    let sql = if id.is_some() {
        "UPDATE fitness_body_measurements SET measured_at = $1,
            weight_kg = $2::double precision, height_cm = $3::double precision,
            neck_cm = $4::double precision, shoulder_cm = $5::double precision,
            chest_cm = $6::double precision, waist_cm = $7::double precision,
            hip_cm = $8::double precision, upper_arm_flexed_cm = $9::double precision,
            upper_arm_relaxed_cm = $10::double precision, forearm_cm = $11::double precision,
            thigh_cm = $12::double precision, calf_cm = $13::double precision
         WHERE id = $14 RETURNING id"
    } else {
        "INSERT INTO fitness_body_measurements
            (measured_at, weight_kg, height_cm, neck_cm, shoulder_cm, chest_cm, waist_cm,
             hip_cm, upper_arm_flexed_cm, upper_arm_relaxed_cm, forearm_cm, thigh_cm, calf_cm)
         VALUES ($1, $2::double precision, $3::double precision, $4::double precision,
                 $5::double precision, $6::double precision, $7::double precision,
                 $8::double precision, $9::double precision, $10::double precision,
                 $11::double precision, $12::double precision, $13::double precision)
         RETURNING id"
    };
    let mut query = sqlx::query_scalar(sql)
        .bind(fields.measured_at)
        .bind(fields.weight_kg)
        .bind(fields.height_cm)
        .bind(fields.neck_cm)
        .bind(fields.shoulder_cm)
        .bind(fields.chest_cm)
        .bind(fields.waist_cm)
        .bind(fields.hip_cm)
        .bind(fields.upper_arm_flexed_cm)
        .bind(fields.upper_arm_relaxed_cm)
        .bind(fields.forearm_cm)
        .bind(fields.thigh_cm)
        .bind(fields.calf_cm);
    if let Some(id) = id {
        query = query.bind(id);
    }
    query.fetch_optional(pool).await
}

pub async fn delete(pool: &PgPool, id: i32) -> Result<bool, sqlx::Error> {
    let result = sqlx::query("DELETE FROM fitness_body_measurements WHERE id = $1")
        .bind(id)
        .execute(pool)
        .await?;
    Ok(result.rows_affected() != 0)
}
