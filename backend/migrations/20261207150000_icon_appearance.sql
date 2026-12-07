BEGIN;

ALTER TABLE contexts ADD COLUMN icon_color varchar(7);

ALTER TABLE knowledge_domains
    DROP COLUMN icon,
    ADD COLUMN icon_id INT,
    ADD COLUMN icon_color varchar(7),
    ADD CONSTRAINT knowledge_domains_icon_id_fkey
        FOREIGN KEY (icon_id) REFERENCES media_assets (id) ON DELETE RESTRICT;
CREATE INDEX idx_knowledge_domains_icon_id ON knowledge_domains (icon_id) WHERE icon_id IS NOT NULL;

ALTER TABLE journal_prompts
    DROP COLUMN icon,
    ADD COLUMN icon_id INT REFERENCES media_assets (id) ON DELETE RESTRICT,
    ADD COLUMN icon_color varchar(7);
CREATE INDEX idx_journal_prompts_icon_id ON journal_prompts (icon_id) WHERE icon_id IS NOT NULL;

COMMIT;
