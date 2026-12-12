use std::collections::{BTreeMap, HashMap};

use sqlx::{PgConnection, PgPool, Postgres, QueryBuilder};

use crate::models::food::{FoodDetails, FoodIdentity, FoodSummary};

pub async fn list_foods(
    pool: &PgPool,
    query: Option<&str>,
) -> Result<Vec<FoodSummary>, sqlx::Error> {
    sqlx::query_as(
        "WITH matches AS (
             SELECT id, bls_code, name_de
             FROM bls_foods
             WHERE $1::text IS NULL OR strpos(lower(name_de), lower($1)) > 0
             ORDER BY name_de, bls_code
             LIMIT 100
         )
         SELECT food.id, food.name_de AS name, energy.amount_per_100_g AS kilocalories,
                protein.amount_per_100_g AS protein,
                fat.amount_per_100_g AS fat,
                carbohydrates.amount_per_100_g AS carbohydrates
         FROM matches food
         LEFT JOIN bls_food_nutrients energy ON energy.food_id = food.id
             AND energy.nutrient_id = (SELECT id FROM bls_nutrients WHERE code = 'ENERCC')
         LEFT JOIN bls_food_nutrients protein ON protein.food_id = food.id
             AND protein.nutrient_id = (SELECT id FROM bls_nutrients WHERE code = 'PROT625')
         LEFT JOIN bls_food_nutrients fat ON fat.food_id = food.id
             AND fat.nutrient_id = (SELECT id FROM bls_nutrients WHERE code = 'FAT')
         LEFT JOIN bls_food_nutrients carbohydrates ON carbohydrates.food_id = food.id
             AND carbohydrates.nutrient_id = (SELECT id FROM bls_nutrients WHERE code = 'CHO')
         ORDER BY food.name_de, food.bls_code",
    )
    .bind(query)
    .fetch_all(pool)
    .await
}

pub async fn food_details(pool: &PgPool, id: i32) -> Result<Option<FoodDetails>, sqlx::Error> {
    let food = sqlx::query_as::<_, FoodIdentity>(
        "SELECT id, bls_code, name_de, name_en, note FROM bls_foods WHERE id = $1",
    )
    .bind(id)
    .fetch_optional(pool)
    .await?;
    let Some(food) = food else {
        return Ok(None);
    };

    let components = sqlx::query_as(
        "SELECT n.code, n.name_de, n.name_en, n.unit, n.sort_order, n.formula, n.formula_application,
                v.amount_per_100_g, v.value_marker, v.provenance, v.reference,
                COALESCE((
                    SELECT jsonb_agg(jsonb_build_object('name_de', g.name_de, 'name_en', g.name_en)
                                     ORDER BY g.name_de)
                    FROM bls_nutrient_group_memberships m
                    JOIN bls_nutrient_groups g ON g.id = m.nutrient_group_id
                    WHERE m.nutrient_id = n.id
                ), '[]'::jsonb) AS groups
         FROM bls_nutrients n
         LEFT JOIN bls_food_nutrients v ON v.nutrient_id = n.id AND v.food_id = $1
         ORDER BY n.sort_order, n.code",
    )
    .bind(food.id)
    .fetch_all(pool)
    .await?;
    Ok(Some(FoodDetails { food, components }))
}

pub struct Food<'a> {
    pub code: &'a str,
    pub name_de: &'a str,
    pub name_en: &'a str,
    pub note: Option<&'a str>,
}

pub struct Nutrient<'a> {
    pub code: &'a str,
    pub name_de: &'a str,
    pub name_en: &'a str,
    pub unit: &'a str,
    pub sort_order: i32,
    pub formula: Option<&'a str>,
    pub formula_application: Option<&'a str>,
}

#[derive(Clone, Copy)]
pub struct NutrientValue<'a> {
    pub amount_per_100_g: Option<f64>,
    pub value_marker: Option<&'a str>,
    pub provenance: Option<&'a str>,
    pub reference: Option<&'a str>,
}

pub struct FoodNutrient<'a> {
    pub food_id: i32,
    pub nutrient_id: i32,
    pub value: NutrientValue<'a>,
}

pub async fn upsert_foods(
    connection: &mut PgConnection,
    foods: &[Food<'_>],
) -> Result<HashMap<String, i32>, sqlx::Error> {
    for batch in foods.chunks(1000) {
        let mut query = QueryBuilder::<Postgres>::new(
            "INSERT INTO bls_foods (bls_code, name_de, name_en, note) ",
        );
        query.push_values(batch, |mut row, food| {
            row.push_bind(food.code)
                .push_bind(food.name_de)
                .push_bind(food.name_en)
                .push_bind(food.note);
        });
        query.push(
            " ON CONFLICT (bls_code) DO UPDATE
              SET name_de = EXCLUDED.name_de, name_en = EXCLUDED.name_en, note = EXCLUDED.note
              WHERE (bls_foods.name_de, bls_foods.name_en, bls_foods.note)
                    IS DISTINCT FROM (EXCLUDED.name_de, EXCLUDED.name_en, EXCLUDED.note)",
        );
        query.build().execute(&mut *connection).await?;
    }

    let rows = sqlx::query_as("SELECT bls_code, id FROM bls_foods")
        .fetch_all(connection)
        .await?;
    Ok(rows.into_iter().collect())
}

pub async fn upsert_nutrients(
    connection: &mut PgConnection,
    nutrients: &[Nutrient<'_>],
) -> Result<HashMap<String, i32>, sqlx::Error> {
    let mut query = QueryBuilder::<Postgres>::new(
        "INSERT INTO bls_nutrients (code, name_de, name_en, unit, sort_order, formula, formula_application) ",
    );
    query.push_values(nutrients, |mut row, nutrient| {
        row.push_bind(nutrient.code)
            .push_bind(nutrient.name_de)
            .push_bind(nutrient.name_en)
            .push_bind(nutrient.unit)
            .push_bind(nutrient.sort_order)
            .push_bind(nutrient.formula)
            .push_bind(nutrient.formula_application);
    });
    query.push(
        " ON CONFLICT (code) DO UPDATE
          SET name_de = EXCLUDED.name_de, name_en = EXCLUDED.name_en, unit = EXCLUDED.unit,
              sort_order = EXCLUDED.sort_order, formula = EXCLUDED.formula,
              formula_application = EXCLUDED.formula_application
          WHERE (bls_nutrients.name_de, bls_nutrients.name_en, bls_nutrients.unit,
                 bls_nutrients.sort_order, bls_nutrients.formula, bls_nutrients.formula_application)
                IS DISTINCT FROM
                (EXCLUDED.name_de, EXCLUDED.name_en, EXCLUDED.unit, EXCLUDED.sort_order,
                 EXCLUDED.formula, EXCLUDED.formula_application)",
    );
    query.build().execute(&mut *connection).await?;

    let rows = sqlx::query_as("SELECT code, id FROM bls_nutrients")
        .fetch_all(connection)
        .await?;
    Ok(rows.into_iter().collect())
}

pub async fn upsert_groups(
    connection: &mut PgConnection,
    groups: &BTreeMap<&str, &str>,
) -> Result<HashMap<String, i32>, sqlx::Error> {
    let mut query =
        QueryBuilder::<Postgres>::new("INSERT INTO bls_nutrient_groups (name_de, name_en) ");
    query.push_values(groups, |mut row, (&name_de, &name_en)| {
        row.push_bind(name_de).push_bind(name_en);
    });
    query.push(
        " ON CONFLICT (name_de) DO UPDATE SET name_en = EXCLUDED.name_en
          WHERE bls_nutrient_groups.name_en IS DISTINCT FROM EXCLUDED.name_en",
    );
    query.build().execute(&mut *connection).await?;

    let rows = sqlx::query_as("SELECT name_de, id FROM bls_nutrient_groups")
        .fetch_all(connection)
        .await?;
    Ok(rows.into_iter().collect())
}

pub async fn insert_memberships(
    connection: &mut PgConnection,
    memberships: &[(i32, i32)],
) -> Result<(), sqlx::Error> {
    let mut query = QueryBuilder::<Postgres>::new(
        "INSERT INTO bls_nutrient_group_memberships (nutrient_id, nutrient_group_id) ",
    );
    query.push_values(memberships, |mut row, &(nutrient_id, group_id)| {
        row.push_bind(nutrient_id).push_bind(group_id);
    });
    query.push(" ON CONFLICT (nutrient_id, nutrient_group_id) DO NOTHING");
    query.build().execute(connection).await?;
    Ok(())
}

pub async fn upsert_values(
    connection: &mut PgConnection,
    values: &[FoodNutrient<'_>],
) -> Result<u64, sqlx::Error> {
    let mut food_ids = Vec::with_capacity(values.len());
    let mut nutrient_ids = Vec::with_capacity(values.len());
    let mut amounts = Vec::with_capacity(values.len());
    let mut markers = Vec::with_capacity(values.len());
    let mut provenances = Vec::with_capacity(values.len());
    let mut references = Vec::with_capacity(values.len());
    for record in values {
        food_ids.push(record.food_id);
        nutrient_ids.push(record.nutrient_id);
        amounts.push(record.value.amount_per_100_g);
        markers.push(record.value.value_marker);
        provenances.push(record.value.provenance);
        references.push(record.value.reference);
    }

    let result = sqlx::query(
        "INSERT INTO bls_food_nutrients
             (food_id, nutrient_id, amount_per_100_g, value_marker, provenance, reference)
         SELECT * FROM unnest($1::int[], $2::int[], $3::double precision[], $4::text[],
                              $5::text[], $6::text[])
         ON CONFLICT (food_id, nutrient_id) DO UPDATE
         SET amount_per_100_g = EXCLUDED.amount_per_100_g, value_marker = EXCLUDED.value_marker,
             provenance = EXCLUDED.provenance, reference = EXCLUDED.reference
         WHERE (bls_food_nutrients.amount_per_100_g, bls_food_nutrients.value_marker,
                bls_food_nutrients.provenance, bls_food_nutrients.reference)
               IS DISTINCT FROM
               (EXCLUDED.amount_per_100_g, EXCLUDED.value_marker, EXCLUDED.provenance,
                EXCLUDED.reference)",
    )
    .bind(food_ids)
    .bind(nutrient_ids)
    .bind(amounts)
    .bind(markers)
    .bind(provenances)
    .bind(references)
    .execute(connection)
    .await?;
    Ok(result.rows_affected())
}
