use reqwest::Url;

pub fn valid_name(name: &str, max_length: usize) -> bool {
    !name.trim().is_empty() && name.chars().count() <= max_length
}

pub fn parse_http_url(value: &str) -> Option<Url> {
    let url = Url::parse(value).ok()?;
    matches!(url.scheme(), "http" | "https").then_some(url)
}
