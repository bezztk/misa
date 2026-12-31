WITH genre_group AS (
    INSERT INTO tag_groups (name)
    VALUES ('Musikgenres')
    RETURNING id
), genre_tags AS MATERIALIZED (
    SELECT id AS genre_id, name, parent_id,
           nextval(pg_get_serial_sequence('tags', 'id'))::INT AS tag_id
    FROM music_genres
)
INSERT INTO tags (id, name, tag_group_id, parent_id) OVERRIDING SYSTEM VALUE
SELECT genre.tag_id, genre.name,
       CASE WHEN genre.parent_id IS NULL THEN genre_group.id END,
       parent.tag_id
FROM genre_tags genre
CROSS JOIN genre_group
LEFT JOIN genre_tags parent ON parent.genre_id = genre.parent_id;
