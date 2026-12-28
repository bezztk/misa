BEGIN;

ALTER TABLE expressions
    DROP COLUMN expression_type_id,
    DROP COLUMN part_of_speech_id,
    DROP COLUMN explanation,
    DROP COLUMN de_example_sentence,
    DROP COLUMN de_no_direct_translation,
    DROP COLUMN de_is_favorite,
    DROP COLUMN en_example_sentence,
    DROP COLUMN en_no_direct_translation,
    DROP COLUMN en_usage_goal_id,
    DROP COLUMN en_is_favorite,
    DROP COLUMN tr_content,
    DROP COLUMN tr_example_sentence,
    DROP COLUMN tr_no_direct_translation,
    DROP COLUMN tr_usage_goal_id,
    DROP COLUMN tr_is_favorite;

ALTER TABLE expressions RENAME COLUMN de_content TO content;
ALTER TABLE expressions RENAME COLUMN en_content TO english_variant;
ALTER TABLE expressions RENAME COLUMN de_usage_goal_id TO usage_goal_id;
ALTER TABLE expressions RENAME CONSTRAINT expressions_de_usage_goal_id_fkey TO expressions_usage_goal_id_fkey;

ALTER TABLE expressions
    ALTER COLUMN content SET NOT NULL,
    ADD CONSTRAINT expressions_content_check CHECK (btrim(content) <> ''),
    ADD CONSTRAINT expressions_english_variant_check CHECK (btrim(english_variant) <> '');

DROP TABLE expression_types;
DROP TABLE parts_of_speech;

CREATE TABLE expression_replacements
(
    id                     INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    source_expression      text NOT NULL,
    replacement_expression text NOT NULL,
    is_done                boolean NOT NULL DEFAULT false,
    created_at             timestamptz NOT NULL DEFAULT now()
);

COMMIT;
