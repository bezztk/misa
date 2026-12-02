use serde::Serialize;

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct Track {
    pub entity_id: i32,
    pub title: String,
    pub rating_id: Option<i32>,
    pub youtube_id: String,
    pub file_path: String,
    /// Track length in whole seconds.
    pub duration: i32,
    pub needs_review: bool,
}

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct Genre {
    pub id: i32,
    pub name: String,
    pub parent_id: Option<i32>,
}

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct Rating {
    pub id: i32,
    pub name: String,
}

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct TrackGenreAssignment {
    pub track_id: i32,
    pub genre_id: i32,
}
