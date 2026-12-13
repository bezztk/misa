BEGIN;

INSERT INTO entity_types (id, name) VALUES (23, 'experiment');

CREATE TABLE experiments
(
    entity_id             INT PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    title                 text NOT NULL CHECK (btrim(title) <> ''),
    motivation            text,
    hypothesis            text,
    initial_situation     text,
    rules                 text,
    observation_criteria  text,
    status                text NOT NULL DEFAULT 'planned',
    planned_start_date    date,
    planned_end_date      date,
    started_at            timestamptz,
    ended_at              timestamptz,
    result                text,
    hypothesis_assessment text CHECK (hypothesis_assessment IN (
        'confirmed', 'partially_confirmed', 'disproved', 'inconclusive'
    )),
    deviations            text,
    insights              text,
    consequences          text,
    evaluated_at          timestamptz,
    CHECK (planned_start_date <= planned_end_date),
    CHECK (started_at <= ended_at AND ended_at <= evaluated_at),
    CHECK (CASE status
        WHEN 'planned' THEN started_at IS NULL AND ended_at IS NULL AND evaluated_at IS NULL
        WHEN 'active' THEN started_at IS NOT NULL AND ended_at IS NULL AND evaluated_at IS NULL
        WHEN 'evaluating' THEN started_at IS NOT NULL AND ended_at IS NOT NULL AND evaluated_at IS NULL
        WHEN 'completed' THEN started_at IS NOT NULL AND ended_at IS NOT NULL AND evaluated_at IS NOT NULL
        WHEN 'cancelled' THEN (started_at IS NULL) = (ended_at IS NULL) AND evaluated_at IS NULL
        ELSE false
    END)
);

COMMIT;
