CREATE TABLE fitness_body_measurements
(
    id                   INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    measured_at          timestamptz NOT NULL DEFAULT NOW(),
    weight_kg            numeric(10, 2) CHECK (weight_kg > 0),
    height_cm            numeric(10, 2) CHECK (height_cm > 0),
    neck_cm              numeric(10, 2) CHECK (neck_cm > 0),
    shoulder_cm          numeric(10, 2) CHECK (shoulder_cm > 0),
    chest_cm             numeric(10, 2) CHECK (chest_cm > 0),
    waist_cm             numeric(10, 2) CHECK (waist_cm > 0),
    hip_cm               numeric(10, 2) CHECK (hip_cm > 0),
    upper_arm_flexed_cm  numeric(10, 2) CHECK (upper_arm_flexed_cm > 0),
    upper_arm_relaxed_cm numeric(10, 2) CHECK (upper_arm_relaxed_cm > 0),
    forearm_cm           numeric(10, 2) CHECK (forearm_cm > 0),
    thigh_cm             numeric(10, 2) CHECK (thigh_cm > 0),
    calf_cm              numeric(10, 2) CHECK (calf_cm > 0)
);

CREATE TABLE fitness_body_media
(
    media_asset_id INT PRIMARY KEY REFERENCES media_assets (id) ON DELETE CASCADE
);
