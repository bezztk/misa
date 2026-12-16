CREATE TABLE language_contexts
(
    id   INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name text NOT NULL
);

ALTER TABLE meanings
    ADD COLUMN context_id INT REFERENCES language_contexts (id) ON DELETE RESTRICT;

WITH migrated_context AS (
    INSERT INTO language_contexts (name)
    SELECT 'Übernommene Bedeutungen'
    WHERE EXISTS (SELECT 1 FROM meanings)
    RETURNING id
)
UPDATE meanings
SET context_id = migrated_context.id
FROM migrated_context;

ALTER TABLE meanings
    ALTER COLUMN context_id SET NOT NULL;

CREATE INDEX idx_meanings_context_id ON meanings (context_id);
