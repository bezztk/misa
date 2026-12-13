ALTER TABLE decision_retrospectives
    ALTER COLUMN reviewed_at SET DEFAULT now(),
    DROP COLUMN unexpected_consequences,
    DROP COLUMN decision_quality,
    DROP COLUMN would_decide_again;
