WITH RECURSIVE genre_paths AS (
    SELECT id, ARRAY[name] AS path FROM music_genres WHERE parent_id IS NULL
    UNION ALL
    SELECT child.id, array_append(parent.path, child.name)
    FROM music_genres child JOIN genre_paths parent ON parent.id = child.parent_id
), genre_group AS (
    SELECT id FROM tag_groups WHERE name = 'Musikgenres' ORDER BY id DESC LIMIT 1
), tag_paths AS (
    SELECT tag.id, ARRAY[tag.name] AS path
    FROM tags tag JOIN genre_group ON genre_group.id = tag.tag_group_id
    WHERE tag.parent_id IS NULL
    UNION ALL
    SELECT child.id, array_append(parent.path, child.name)
    FROM tags child JOIN tag_paths parent ON parent.id = child.parent_id
), numbered_genres AS (
    SELECT id, path, row_number() OVER (PARTITION BY path ORDER BY id) AS occurrence
    FROM genre_paths
), numbered_tags AS (
    SELECT id, path, row_number() OVER (PARTITION BY path ORDER BY id) AS occurrence
    FROM tag_paths
)
INSERT INTO entity_tags (entity_id, tag_id)
SELECT assignment.track_id, tag.id
FROM track_genre_assignments assignment
JOIN numbered_genres genre ON genre.id = assignment.genre_id
JOIN numbered_tags tag USING (path, occurrence)
ON CONFLICT (entity_id, tag_id) DO NOTHING;
