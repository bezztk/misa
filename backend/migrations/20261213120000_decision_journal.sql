BEGIN;

INSERT INTO entity_types (id, name) VALUES (21, 'decision');

CREATE TABLE decisions
(
    entity_id                  INT PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    title                      text NOT NULL CHECK (btrim(title) <> ''),
    question                   text,
    situation                  text,
    motivation                 text,
    criteria                   text,
    constraints                text,
    assumptions                text,
    uncertainties              text,
    deadline                   date,
    emotional_state            text,
    status                     text NOT NULL DEFAULT 'deliberating' CHECK (
        status IN ('deliberating', 'deferred', 'decided', 'superseded', 'abandoned')
    ),
    selected_alternative_id    INT,
    rationale                  text,
    decisive_factors           text,
    accepted_drawbacks         text,
    remaining_doubts           text,
    confidence                 INT CHECK (confidence BETWEEN 0 AND 100),
    reconsideration_conditions text,
    decided_at                 timestamptz,
    recorded_at                timestamptz
);

CREATE TABLE decision_alternatives
(
    id                       INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    decision_id              INT NOT NULL REFERENCES decisions (entity_id) ON DELETE CASCADE,
    name                     text NOT NULL CHECK (btrim(name) <> ''),
    description              text,
    advantages               text,
    disadvantages            text,
    prerequisites            text,
    risks                    text,
    opportunities            text,
    short_term_consequences   text,
    long_term_consequences    text,
    opportunity_costs        text,
    reversibility            text,
    personal_values          text,
    UNIQUE (decision_id, id)
);

ALTER TABLE decisions ADD CONSTRAINT decisions_selected_alternative_fk
    FOREIGN KEY (entity_id, selected_alternative_id) REFERENCES decision_alternatives (decision_id, id);

CREATE TABLE decision_forecasts
(
    id                   INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    decision_id          INT NOT NULL REFERENCES decisions (entity_id) ON DELETE CASCADE,
    expected_development text NOT NULL CHECK (btrim(expected_development) <> ''),
    rationale            text,
    probability          INT CHECK (probability BETWEEN 0 AND 100),
    time_horizon         text,
    actual_development   text,
    assessment           text,
    evaluated_at         timestamptz,
    created_at           timestamptz NOT NULL DEFAULT clock_timestamp()
);
CREATE INDEX idx_decision_forecasts_decision ON decision_forecasts (decision_id, id);

CREATE TABLE decision_timeline_entries
(
    id          INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    decision_id INT NOT NULL REFERENCES decisions (entity_id) ON DELETE CASCADE,
    kind        text NOT NULL CHECK (kind IN (
        'insight', 'position_change', 'event', 'observation', 'self_reflection', 'unexpected_consequence', 'note'
    )),
    content     text NOT NULL CHECK (btrim(content) <> ''),
    occurred_at timestamptz NOT NULL,
    created_at  timestamptz NOT NULL DEFAULT clock_timestamp()
);
CREATE INDEX idx_decision_timeline_decision ON decision_timeline_entries (decision_id, occurred_at, id);

CREATE TABLE decision_retrospectives
(
    id                      INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    decision_id             INT NOT NULL REFERENCES decisions (entity_id) ON DELETE CASCADE,
    reviewed_at             timestamptz NOT NULL,
    actual_outcome          text,
    assumption_review       text,
    overlooked              text,
    unexpected_consequences text,
    decision_quality        text,
    outcome_satisfaction    text,
    would_decide_again      text,
    lessons                 text
);
CREATE INDEX idx_decision_retrospectives_decision ON decision_retrospectives (decision_id, reviewed_at, id);

COMMIT;
