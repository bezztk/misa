use serde::{Deserialize, Serialize};

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct Tag {
    pub id: i32,
    pub name: String,
    pub description: Option<String>,
    pub color: Option<String>,
    pub icon_id: Option<i32>,
    pub sort_order: i32,
    pub system_key: Option<String>,
    pub tag_group_id: Option<i32>,
    pub parent_id: Option<i32>,
}

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct TagGroup {
    pub id: i32,
    pub name: String,
    pub sort_order: i32,
    pub allow_multiple: bool,
}

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct EntityTag {
    pub entity_id: i32,
    pub tag_id: i32,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct TagReference {
    pub tag_id: i32,
    pub entity_id: i32,
    pub entity_type_id: i32,
    pub entity_type: String,
    pub name: String,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct TagListItem {
    pub id: i32,
    pub name: String,
    pub description: Option<String>,
    pub parent_id: Option<i32>,
    pub tag_group_id: Option<i32>,
    pub system_key: Option<String>,
    pub effective_group_id: Option<i32>,
    pub sort_order: i32,
    #[sqlx(flatten)]
    #[serde(flatten)]
    pub appearance: TagAppearance,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct TagGroupListItem {
    pub id: i32,
    pub name: String,
    pub allow_multiple: bool,
    pub is_rating: bool,
}

#[derive(Debug, Clone, PartialEq, Eq, Deserialize, Serialize)]
pub struct AssignedTag {
    pub id: i32,
    pub name: String,
    pub system_key: Option<String>,
    pub is_rating: bool,
    #[serde(flatten)]
    pub appearance: TagAppearance,
}

#[derive(Debug, Clone, PartialEq, Eq, Deserialize, Serialize, sqlx::FromRow)]
pub struct TagAppearance {
    pub color: Option<String>,
    pub icon_id: Option<i32>,
    #[sqlx(skip)]
    #[serde(skip_serializing_if = "Option::is_none")]
    pub icon: Option<String>,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct TagClassification {
    pub entity_type_id: i32,
    pub entity_type: String,
    pub tag_group_id: Option<i32>,
    pub system_reserved: bool,
}

#[derive(Serialize)]
pub struct TagCatalog {
    pub tags: Vec<TagListItem>,
    pub groups: Vec<TagGroupListItem>,
    pub primary_classifications: Vec<TagClassification>,
    pub rating_classifications: Vec<TagClassification>,
}

#[derive(Serialize)]
pub struct EntityTagOptions {
    pub entity_type_id: i32,
    pub tags: Vec<TagListItem>,
    pub groups: Vec<TagGroupListItem>,
    pub assigned_tag_ids: Vec<i32>,
}

#[derive(Deserialize)]
pub struct TagStatisticsRequest {
    pub tag_ids: Vec<i32>,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct TagStatistic {
    pub tag_id: i32,
    pub usage_count: i64,
    pub co_occurrence_count: i64,
}

#[derive(Deserialize)]
pub struct ChangeEntityTagsRequest {
    pub add_tag_ids: Vec<i32>,
    pub remove_tag_ids: Vec<i32>,
}

#[derive(Deserialize)]
pub struct SaveTagRequest {
    pub name: String,
    pub description: Option<String>,
    pub parent_id: Option<i32>,
    pub tag_group_id: Option<i32>,
    pub color: Option<String>,
    pub icon_id: Option<i32>,
}

#[derive(Deserialize)]
pub struct SaveTagGroupRequest {
    pub name: String,
    pub allow_multiple: bool,
}

#[derive(Clone, Copy, PartialEq, Eq, Deserialize)]
#[repr(i32)]
#[serde(rename_all = "snake_case")]
pub enum TagClassificationRole {
    PrimaryClassification = 1,
    Rating = 2,
}

#[derive(Deserialize)]
pub struct SaveTagClassificationRequest {
    pub role: TagClassificationRole,
    pub entity_type_ids: Vec<i32>,
}
