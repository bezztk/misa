use serde::{Deserialize, Serialize};

#[derive(Deserialize, Serialize, sqlx::FromRow)]
pub struct ArtworkFields {
    pub title: String,
    pub description: Option<String>,
    pub creation_date_text: Option<String>,
    pub location: Option<String>,
    pub collection: Option<String>,
    pub artwork_type: Option<String>,
    pub medium: Option<String>,
    pub source_url: Option<String>,
    pub image_rights: Option<String>,
    pub person_id: Option<i32>,
}
