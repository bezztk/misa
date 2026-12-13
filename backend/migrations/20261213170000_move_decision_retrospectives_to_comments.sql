BEGIN;

INSERT INTO comments (entity_id, content, created_at, updated_at)
SELECT decision_id,
       concat_ws(E'\n\n', 'Retrospektive',
           CASE WHEN NULLIF(btrim(actual_outcome), '') IS NOT NULL
                THEN 'Was ist tatsächlich eingetreten?' || E'\n' || actual_outcome END,
           CASE WHEN NULLIF(btrim(overlooked), '') IS NOT NULL
                THEN 'Was habe ich übersehen?' || E'\n' || overlooked END,
           CASE WHEN NULLIF(btrim(outcome_satisfaction), '') IS NOT NULL
                THEN 'Wie zufrieden bin ich mit dem Ergebnis?' || E'\n' || outcome_satisfaction END,
           CASE WHEN NULLIF(btrim(lessons), '') IS NOT NULL
                THEN 'Was habe ich daraus gelernt?' || E'\n' || lessons END),
       reviewed_at, reviewed_at
FROM decision_retrospectives
ORDER BY reviewed_at, id;

DROP TABLE decision_retrospectives;

COMMIT;
