ALTER TABLE rss_feeds
    ADD COLUMN favicon bytea;

ALTER TABLE rss_entries
    ADD COLUMN is_bookmarked boolean NOT NULL DEFAULT FALSE;
