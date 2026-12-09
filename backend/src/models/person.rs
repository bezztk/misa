use crate::models::comment::Comment;
use chrono::NaiveDate;
use serde::{Deserialize, Serialize};
use sqlx::types::Json;

#[derive(Debug, Clone, Deserialize, Serialize)]
pub struct PersonCategory {
    pub id: i32,
    pub name: String,
}

#[derive(Debug, Deserialize, Serialize, sqlx::FromRow)]
pub struct PersonFields {
    pub first_name: Option<String>,
    pub last_name: Option<String>,
    pub display_name: Option<String>,
    pub birth_date: Option<NaiveDate>,
    pub death_date: Option<NaiveDate>,
    pub birth_date_text: Option<String>,
    pub death_date_text: Option<String>,
    pub gender: Option<String>,
    pub birthplace: Option<String>,
    pub deathplace: Option<String>,
    pub nationality: Option<String>,
    pub description: Option<String>,
    pub email: Option<String>,
    pub phone_number: Option<String>,
    pub residence: Option<String>,
    pub address: Option<String>,
    pub website: Option<String>,
    pub category_id: i32,
}

#[derive(Debug, Deserialize, Serialize)]
pub struct SocialAccountFields {
    pub platform: String,
    pub username: Option<String>,
    pub url: Option<String>,
}

#[derive(Debug, Deserialize, Serialize)]
pub struct PersonSocialAccount {
    pub id: Option<i32>,
    #[serde(flatten)]
    pub fields: SocialAccountFields,
}

#[derive(Debug, Deserialize)]
pub struct SavePersonRequest {
    #[serde(flatten)]
    pub fields: PersonFields,
    #[serde(default)]
    pub social_accounts: Vec<PersonSocialAccount>,
}

#[derive(Debug, Serialize, sqlx::FromRow)]
pub struct Person {
    pub entity_id: i32,
    #[serde(flatten)]
    #[sqlx(flatten)]
    pub fields: PersonFields,
    pub social_accounts: Json<Vec<PersonSocialAccount>>,
    #[sqlx(skip)]
    pub comments: Vec<Comment>,
}
