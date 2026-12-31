use serde::{Deserialize, Serialize};

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct Tag {
    pub id: i32,
    pub name: String,
    pub color: Option<String>,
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
pub struct TagEntityType {
    pub tag_id: i32,
    pub entity_type_id: i32,
}

#[derive(Debug, sqlx::FromRow, Serialize)]
pub struct TagGroupEntityType {
    pub tag_group_id: i32,
    pub entity_type_id: i32,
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
    pub name: String,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct TagListItem {
    pub id: i32,
    pub name: String,
    pub parent_id: Option<i32>,
    pub tag_group_id: Option<i32>,
    pub is_system: bool,
    pub system_key: Option<String>,
    pub effective_group_id: Option<i32>,
    pub entity_type_ids: Vec<i32>,
    pub is_global: bool,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct TagGroupListItem {
    pub id: i32,
    pub name: String,
    pub allow_multiple: bool,
    pub entity_type_ids: Vec<i32>,
    pub is_global: bool,
}

#[derive(Debug, Deserialize, Serialize)]
pub struct AssignedTag {
    pub name: String,
    pub is_global: bool,
}

#[derive(Serialize, sqlx::FromRow)]
pub struct TagTypeOption {
    pub id: i32,
    pub name: String,
}

#[derive(Serialize)]
pub struct TagCatalog {
    pub entity_types: Vec<TagTypeOption>,
    pub tags: Vec<TagListItem>,
    pub groups: Vec<TagGroupListItem>,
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
pub struct SystemTagTypesRequest {
    pub entity_type_ids: Vec<i32>,
}

#[derive(Deserialize)]
pub struct SaveTagRequest {
    pub name: String,
    pub parent_id: Option<i32>,
    pub tag_group_id: Option<i32>,
    pub entity_type_ids: Vec<i32>,
}

#[derive(Deserialize)]
pub struct SaveTagGroupRequest {
    pub name: String,
    pub allow_multiple: bool,
    pub entity_type_ids: Vec<i32>,
}
