INSERT INTO entity_types (id, name) VALUES (12, 'goal');

CREATE TABLE goals
(
    entity_id    integer PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    context_id   integer NOT NULL REFERENCES contexts (id),
    name         varchar(150) NOT NULL,
    description  text,
    deadline     date,
    completed_at timestamptz
);
CREATE INDEX idx_goals_context_id ON goals (context_id);

ALTER TABLE context_entities
    DROP CONSTRAINT context_entities_pkey,
    ALTER COLUMN context_id DROP NOT NULL,
    ALTER COLUMN entity_id DROP NOT NULL,
    ADD COLUMN id integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    ADD COLUMN goal_id integer REFERENCES goals (entity_id) ON DELETE CASCADE;

ALTER TABLE context_entities
    ADD COLUMN assignment_id integer REFERENCES context_entities (id) ON DELETE CASCADE,
    ADD UNIQUE (goal_id, assignment_id),
    ADD CONSTRAINT context_entities_link_check CHECK (
        (context_id IS NOT NULL AND entity_id IS NOT NULL AND goal_id IS NULL AND assignment_id IS NULL)
        OR (context_id IS NULL AND entity_id IS NULL AND goal_id IS NOT NULL AND assignment_id IS NOT NULL)
    );
CREATE INDEX idx_context_entities_context_id ON context_entities (context_id);
CREATE INDEX idx_context_entities_assignment_id ON context_entities (assignment_id);
