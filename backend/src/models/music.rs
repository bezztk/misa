use crate::models::tag::AssignedTag;
use chrono::{DateTime, Utc};
use serde::{Deserialize, Serialize};
use serde_json::Value;
use sqlx::types::Json;

#[derive(Debug, Deserialize)]
pub struct ImportTrackRequest {
    pub url: String,
    #[serde(default)]
    pub use_firefox_cookies: bool,
}

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct TrackListItem {
    pub entity_id: i32,
    pub title: String,
    pub variant_name: Option<String>,
    pub duration: i32,
    pub rating_id: Option<i32>,
    pub genre_classification_rating_id: i32,
    pub has_artist: bool,
    pub has_genres: bool,
    pub has_rating: bool,
    pub find_similar_tracks: bool,
    pub find_original_version: bool,
    pub explore_youtube_channel: bool,
    pub channel_name: Option<String>,
    pub genres: Json<Vec<TrackListGenre>>,
    pub tags: Json<Vec<AssignedTag>>,
    pub thumbnail: Option<Vec<u8>>,
}

#[derive(Debug, Deserialize, Serialize)]
pub struct TrackListGenre {
    pub id: i32,
    pub name: String,
    pub parent_name: Option<String>,
}

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct Track {
    pub entity_id: i32,
    pub title: String,
    pub rating_id: Option<i32>,
    pub genre_classification_rating_id: i32,
    pub has_artist: bool,
    pub has_genres: bool,
    pub has_rating: bool,
    pub language_id: Option<i32>,
    pub variant_id: Option<i32>,
    pub parent_track_id: Option<i32>,
    pub youtube_id: String,
    pub file_path: String,
    /// Track length in whole seconds.
    pub duration: i32,
    pub find_similar_tracks: bool,
    pub find_original_version: bool,
    pub explore_youtube_channel: bool,
    pub metadata: Value,
    pub channel_id: Option<i32>,
    pub view_count: Option<i64>,
    pub like_count: Option<i64>,
}

pub struct NewTrack<'a> {
    pub youtube_id: &'a str,
    pub title: &'a str,
    pub original_title: &'a str,
    pub duration: i32,
    pub file_path: &'a str,
    pub channel_url: Option<&'a str>,
    pub channel_name: Option<&'a str>,
    pub thumbnail: Option<&'a [u8]>,
    pub upload_date: Option<&'a str>,
    pub view_count: Option<i64>,
    pub like_count: Option<i64>,
}

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct TrackDetails {
    pub title: String,
    pub youtube_id: String,
    pub rating_id: Option<i32>,
    pub genre_classification_rating_id: i32,
    pub has_artist: bool,
    pub has_genres: bool,
    pub has_rating: bool,
    pub language_id: Option<i32>,
    pub variant_id: Option<i32>,
    pub parent_track_id: Option<i32>,
    pub find_similar_tracks: bool,
    pub find_original_version: bool,
    pub explore_youtube_channel: bool,
    pub metadata: Value,
    pub channel_name: Option<String>,
    pub channel_url: Option<String>,
    pub view_count: Option<i64>,
    pub like_count: Option<i64>,
    pub genre_ids: Vec<i32>,
    pub play_count: i64,
    pub listening_duration_ms: i64,
}

#[derive(Serialize)]
pub struct TrackEditDetails {
    pub track: TrackDetails,
    pub ratings: Vec<Rating>,
    pub genre_classification_ratings: Vec<Rating>,
    pub languages: Vec<MusicLanguage>,
    pub variants: Vec<TrackVariant>,
    pub parent_tracks: Vec<TrackOption>,
    pub genres: Vec<GenreOption>,
}

#[derive(Deserialize)]
#[serde(deny_unknown_fields)]
pub struct UpdateTrackRequest {
    pub title: String,
    pub rating_id: Option<i32>,
    pub genre_classification_rating_id: i32,
    pub language_id: Option<i32>,
    pub variant_id: Option<i32>,
    pub parent_track_id: Option<i32>,
    pub find_similar_tracks: bool,
    pub find_original_version: bool,
    pub explore_youtube_channel: bool,
    pub genre_ids: Vec<i32>,
}

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct Genre {
    pub id: i32,
    pub name: String,
    pub parent_id: Option<i32>,
    pub is_parent: bool,
}

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct GenreOption {
    #[sqlx(flatten)]
    #[serde(flatten)]
    pub genre: Genre,
    pub usage_count: i64,
    pub co_occurrence_count: i64,
}

#[derive(Deserialize)]
pub struct GenreStatisticsRequest {
    pub genre_ids: Vec<i32>,
}

#[derive(Deserialize)]
#[serde(deny_unknown_fields)]
pub struct CreateGenreRequest {
    pub name: String,
    pub parent_id: Option<i32>,
}

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct Rating {
    pub id: i32,
    pub name: String,
}

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct MusicLanguage {
    pub id: i32,
    pub display_name: String,
}

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct TrackVariant {
    pub id: i32,
    pub name: String,
}

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct TrackOption {
    pub id: i32,
    pub title: String,
}

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct TrackGenreAssignment {
    pub track_id: i32,
    pub genre_id: i32,
}

#[derive(Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum PlaybackIdKind {
    Session,
    Segment,
}

#[derive(Deserialize)]
#[serde(tag = "event", rename_all = "snake_case")]
pub enum PlaybackEvent {
    SessionStarted {
        track_id: i32,
        started_at: DateTime<Utc>,
    },
    SessionEnded {
        ended_at: DateTime<Utc>,
        is_completed: bool,
    },
    SegmentStarted {
        segment_id: i32,
        started_at: DateTime<Utc>,
        start_position_ms: i64,
    },
    SegmentUpdated {
        segment_id: i32,
        observed_at: DateTime<Utc>,
        end_position_ms: i64,
        ended: bool,
    },
}
