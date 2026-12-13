BEGIN;

INSERT INTO entity_types (id, name) VALUES (22, 'decision_forecast');

DROP TABLE decision_forecasts;

CREATE TABLE decision_forecasts
(
    entity_id            INT PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    decision_id          INT NOT NULL REFERENCES decisions (entity_id) ON DELETE CASCADE,
    expected_development text NOT NULL CHECK (btrim(expected_development) <> '')
);
CREATE INDEX idx_decision_forecasts_decision ON decision_forecasts (decision_id, entity_id);

COMMIT;
