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

#[derive(Debug, Deserialize, Serialize)]
pub struct AssignedTag {
    pub id: i32,
    pub name: String,
    pub system_key: Option<String>,
    pub is_rating: bool,
    #[serde(flatten)]
    pub appearance: TagAppearance,
}

#[derive(Debug, Deserialize, Serialize, sqlx::FromRow)]
pub struct TagAppearance {
    pub color: Option<String>,
    pub icon_id: Option<i32>,
    #[sqlx(skip)]
    #[serde(skip_serializing_if = "Option::is_none")]
    pub icon: Option<String>,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct PrimaryTagClassification {
    pub entity_type_id: i32,
    pub entity_type: String,
    pub tag_group_id: Option<i32>,
    pub system_reserved: bool,
}

#[derive(Serialize)]
pub struct TagCatalog {
    pub tags: Vec<TagListItem>,
    pub groups: Vec<TagGroupListItem>,
    pub primary_classifications: Vec<PrimaryTagClassification>,
}

#[derive(Serialize)]
pub struct EntityTagOptions {
    pub entity_type_id: i32,
    pub tags: Vec<TagListItem>,
    pub groups: Vec<TagGroupListItem>,
    pub assigned_tag_ids: Vec<i32>,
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
    pub primary_classification_entity_type_ids: Vec<i32>,
}
