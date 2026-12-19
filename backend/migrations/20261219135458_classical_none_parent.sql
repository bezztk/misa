-- Add migration script here
update music_genres set is_parent = false where name = 'Classical';