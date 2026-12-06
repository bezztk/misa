use std::collections::HashSet;
use std::fmt::{Display, Formatter};
use std::sync::{LazyLock, Mutex};
use std::time::Duration;

use feed_rs::model::{Entry, Feed};
use reqwest::{Client, Url};
use sqlx::PgPool;

use crate::models::rss::RssFeed;
use crate::models::source::Favicon;
use crate::repositories::rss_repository::{self, FetchedEntry};
use crate::services::favicon_service;

const MAX_FEED_SIZE: usize = 5 * 1024 * 1024;
static ACTIVE_FETCHES: LazyLock<Mutex<HashSet<i32>>> = LazyLock::new(|| Mutex::new(HashSet::new()));

#[derive(Debug)]
pub enum RssFetchError {
    Http(reqwest::Error),
    Parse(feed_rs::parser::ParseFeedError),
    Database(sqlx::Error),
    AlreadyFetching,
    TooLarge,
}

impl Display for RssFetchError {
    fn fmt(&self, formatter: &mut Formatter<'_>) -> std::fmt::Result {
        match self {
            Self::Http(error) => write!(formatter, "HTTP request failed: {error}"),
            Self::Parse(error) => write!(formatter, "Feed could not be parsed: {error}"),
            Self::Database(error) => write!(formatter, "Feed could not be saved: {error}"),
            Self::AlreadyFetching => write!(formatter, "Feed is already being fetched"),
            Self::TooLarge => write!(formatter, "Feed exceeds the 5 MiB size limit"),
        }
    }
}

impl std::error::Error for RssFetchError {}

pub fn create_http_client() -> Result<Client, reqwest::Error> {
    Client::builder()
        .connect_timeout(Duration::from_secs(5))
        .timeout(Duration::from_secs(20))
        .user_agent("Misa RSS/0.2")
        .build()
}

pub async fn fetch_feed(
    pool: &PgPool,
    client: &Client,
    feed: &RssFeed,
) -> Result<(), RssFetchError> {
    let _fetch_guard = FetchGuard::acquire(feed.id).ok_or(RssFetchError::AlreadyFetching)?;
    let mut response = client
        .get(&feed.url)
        .send()
        .await
        .map_err(RssFetchError::Http)?
        .error_for_status()
        .map_err(RssFetchError::Http)?;

    if response
        .content_length()
        .is_some_and(|size| size > MAX_FEED_SIZE as u64)
    {
        return Err(RssFetchError::TooLarge);
    }

    let mut body = Vec::new();
    while let Some(chunk) = response.chunk().await.map_err(RssFetchError::Http)? {
        if body.len() + chunk.len() > MAX_FEED_SIZE {
            return Err(RssFetchError::TooLarge);
        }
        body.extend_from_slice(&chunk);
    }

    let parsed = feed_rs::parser::parse(body.as_slice()).map_err(RssFetchError::Parse)?;
    let title = parsed
        .title
        .as_ref()
        .map(|title| title.content.trim())
        .filter(|title| !title.is_empty())
        .unwrap_or(&feed.url);
    let entries = parsed.entries.iter().map(map_entry).collect::<Vec<_>>();
    let favicon = if feed.favicon.is_none() {
        fetch_feed_favicon(client, response.url(), &parsed).await
    } else {
        None
    };

    rss_repository::save_fetched_feed(
        pool,
        feed.id,
        title,
        favicon.as_ref().map(|icon| icon.data.as_slice()),
        &entries,
    )
    .await
    .map_err(RssFetchError::Database)
}

async fn fetch_feed_favicon(client: &Client, feed_url: &Url, feed: &Feed) -> Option<Favicon> {
    let resolve_url = |href: &str| {
        feed_url
            .join(href)
            .ok()
            .filter(|url| matches!(url.scheme(), "https" | "http"))
    };
    if let Some(icon_url) = feed.icon.as_ref().and_then(|icon| resolve_url(&icon.uri))
        && let Some(icon) = favicon_service::download_icon(client, icon_url).await
    {
        return Some(icon);
    }

    let site_url = feed
        .links
        .iter()
        .filter(|link| link.rel.as_deref().is_none_or(|rel| rel == "alternate"))
        .find_map(|link| resolve_url(&link.href))
        .unwrap_or_else(|| feed_url.clone());
    favicon_service::fetch_favicon(site_url).await
}

struct FetchGuard {
    feed_id: i32,
}

impl FetchGuard {
    fn acquire(feed_id: i32) -> Option<Self> {
        let mut active_fetches = ACTIVE_FETCHES.lock().unwrap();
        if !active_fetches.insert(feed_id) {
            return None;
        }
        Some(Self { feed_id })
    }
}

impl Drop for FetchGuard {
    fn drop(&mut self) {
        ACTIVE_FETCHES.lock().unwrap().remove(&self.feed_id);
    }
}

fn map_entry(entry: &Entry) -> FetchedEntry {
    let url = entry
        .links
        .iter()
        .find(|link| link.rel.as_deref().is_none_or(|rel| rel == "alternate"))
        .or_else(|| entry.links.first())
        .map(|link| link.href.clone());
    let title = entry
        .title
        .as_ref()
        .map(|title| title.content.trim().to_string())
        .filter(|title| !title.is_empty())
        .unwrap_or_else(|| "Ohne Titel".to_string());
    let summary = entry
        .summary
        .as_ref()
        .map(|summary| summary.content.clone())
        .or_else(|| {
            entry
                .content
                .as_ref()
                .and_then(|content| content.body.clone())
        });
    let external_id = if url.is_some() {
        entry.id.clone()
    } else {
        format!(
            "{}|{}",
            title,
            entry
                .published
                .or(entry.updated)
                .map(|date| date.to_rfc3339())
                .unwrap_or_default()
        )
    };

    FetchedEntry {
        external_id,
        title,
        url,
        summary,
        published_at: entry.published.or(entry.updated),
    }
}

pub async fn refresh_active_feeds(pool: &PgPool, client: &Client) -> Result<(), sqlx::Error> {
    let feeds = rss_repository::get_active_feeds(pool).await?;
    for feed in feeds {
        if let Err(error) = fetch_feed(pool, client, &feed).await {
            eprintln!("RSS feed {} failed: {error}", feed.url);
        }
    }
    Ok(())
}
