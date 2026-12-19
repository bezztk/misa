use chrono::{DateTime, Utc};
use serde::{Deserialize, Serialize};

#[derive(Deserialize, Serialize, sqlx::FromRow)]
pub struct BodyMeasurementFields {
    pub measured_at: DateTime<Utc>,
    pub weight_kg: Option<f64>,
    pub height_cm: Option<f64>,
    pub neck_cm: Option<f64>,
    pub shoulder_cm: Option<f64>,
    pub chest_cm: Option<f64>,
    pub waist_cm: Option<f64>,
    pub hip_cm: Option<f64>,
    pub upper_arm_flexed_cm: Option<f64>,
    pub upper_arm_relaxed_cm: Option<f64>,
    pub forearm_cm: Option<f64>,
    pub thigh_cm: Option<f64>,
    pub calf_cm: Option<f64>,
}

impl BodyMeasurementFields {
    pub fn valid(&self) -> bool {
        [
            self.weight_kg,
            self.height_cm,
            self.neck_cm,
            self.shoulder_cm,
            self.chest_cm,
            self.waist_cm,
            self.hip_cm,
            self.upper_arm_flexed_cm,
            self.upper_arm_relaxed_cm,
            self.forearm_cm,
            self.thigh_cm,
            self.calf_cm,
        ]
        .into_iter()
        .flatten()
        .all(|value| (0.01..=99_999_999.99).contains(&value))
    }
}

#[derive(Serialize, sqlx::FromRow)]
pub struct BodyMeasurement {
    pub id: i32,
    #[sqlx(flatten)]
    #[serde(flatten)]
    pub fields: BodyMeasurementFields,
}
