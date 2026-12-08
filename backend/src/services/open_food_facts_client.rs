use crate::models::product::{NutritionPreview, ProductImportPreview, ReferenceUnit};
use reqwest::{Client, StatusCode, Url, redirect::Policy};
use serde::Deserialize;
use serde_json::{Number, Value};
use std::time::Duration;

const API_URL: &str = "https://world.openfoodfacts.org/api/v2/product/";
const FIELDS: &str = concat!(
    "code,product_type,product_name,product_name_de,brands,image_front_url,nutriments,quantity,",
    "product_quantity_unit,serving_quantity_unit"
);

#[derive(Debug)]
pub enum LookupError {
    NotFound,
    Upstream,
}

pub async fn lookup(gtin: &str) -> Result<ProductImportPreview, LookupError> {
    let client = Client::builder()
        .user_agent(concat!("Misa/", env!("CARGO_PKG_VERSION")))
        .connect_timeout(Duration::from_secs(5))
        .timeout(Duration::from_secs(20))
        .redirect(Policy::limited(10))
        .build()
        .map_err(|_| LookupError::Upstream)?;
    let mut url = Url::parse(API_URL).expect("valid Open Food Facts URL");
    url.path_segments_mut()
        .expect("Open Food Facts URL with path")
        .pop_if_empty()
        .push(gtin);
    url.query_pairs_mut().extend_pairs([
        ("product_type", "all"),
        ("lc", "de"),
        ("cc", "de"),
        ("fields", FIELDS),
    ]);

    let response = client
        .get(url)
        .send()
        .await
        .map_err(|_| LookupError::Upstream)?;
    let status = response.status();
    if status == StatusCode::NOT_FOUND {
        return Err(LookupError::NotFound);
    }
    if !status.is_success() {
        return Err(LookupError::Upstream);
    }
    let food_domain = response
        .url()
        .domain()
        .is_some_and(|host| host == "openfoodfacts.org" || host.ends_with(".openfoodfacts.org"));
    let bytes = response.bytes().await.map_err(|_| LookupError::Upstream)?;
    let response: LookupResponse =
        serde_json::from_slice(&bytes).map_err(|_| LookupError::Upstream)?;
    match (response.status, response.product) {
        (0, _) => Err(LookupError::NotFound),
        (1, Some(product)) => Ok(product.into_preview(gtin, food_domain)),
        _ => Err(LookupError::Upstream),
    }
}

#[derive(Deserialize)]
struct LookupResponse {
    status: u8,
    product: Option<ExternalProduct>,
}

#[derive(Deserialize)]
struct ExternalProduct {
    code: Option<String>,
    product_type: Option<String>,
    product_name: Option<String>,
    product_name_de: Option<String>,
    brands: Option<String>,
    image_front_url: Option<String>,
    quantity: Option<String>,
    product_quantity_unit: Option<String>,
    serving_quantity_unit: Option<String>,
    #[serde(default)]
    nutriments: Value,
}

impl ExternalProduct {
    fn into_preview(self, gtin: &str, food_domain: bool) -> ProductImportPreview {
        let is_food = self
            .product_type
            .as_deref()
            .map_or(food_domain, |product_type| product_type == "food");
        let nutrition = is_food.then(|| NutritionPreview {
            reference_unit: reference_unit(
                self.product_quantity_unit.as_deref(),
                self.serving_quantity_unit.as_deref(),
            ),
            energy_kcal: nutrient(&self.nutriments, "energy-kcal_100g"),
            fat: nutrient(&self.nutriments, "fat_100g"),
            saturated_fat: nutrient(&self.nutriments, "saturated-fat_100g"),
            carbohydrates: nutrient(&self.nutriments, "carbohydrates_100g"),
            sugars: nutrient(&self.nutriments, "sugars_100g"),
            protein: nutrient(&self.nutriments, "proteins_100g"),
            salt: nutrient(&self.nutriments, "salt_100g"),
            fiber: nutrient(&self.nutriments, "fiber_100g"),
        });
        ProductImportPreview {
            gtin: nonempty(self.code).unwrap_or_else(|| gtin.to_owned()),
            name: nonempty(self.product_name_de).or_else(|| nonempty(self.product_name)),
            brand: nonempty(self.brands),
            image_url: nonempty(self.image_front_url),
            quantity: nonempty(self.quantity),
            nutrition,
        }
    }
}

fn nonempty(value: Option<String>) -> Option<String> {
    value.filter(|value| !value.trim().is_empty())
}

fn reference_unit(
    quantity_unit: Option<&str>,
    serving_unit: Option<&str>,
) -> Option<ReferenceUnit> {
    // Open Food Facts uses the same nutrient keys for values per 100 g and per 100 ml.
    match (quantity_unit, serving_unit) {
        (Some("g"), Some("ml")) | (Some("ml"), Some("g")) => None,
        (Some("g"), _) | (_, Some("g")) => Some(ReferenceUnit::Per100Grams),
        (Some("ml"), _) | (_, Some("ml")) => Some(ReferenceUnit::Per100Milliliters),
        _ => None,
    }
}

fn nutrient(nutriments: &Value, key: &str) -> Option<Number> {
    match nutriments.get(key)? {
        Value::Number(number) => Some(number.clone()),
        Value::String(value) => value.trim().parse().ok(),
        _ => None,
    }
}
