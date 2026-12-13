BEGIN;

ALTER TABLE decisions DROP COLUMN assumptions;
ALTER TABLE decision_retrospectives DROP COLUMN assumption_review;
DROP TABLE decision_timeline_entries;

COMMIT;
