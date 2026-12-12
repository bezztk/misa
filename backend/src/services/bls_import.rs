use std::collections::{BTreeMap, HashMap, HashSet};
use std::ffi::OsString;
use std::path::Path;

use calamine::{Data, Range, Reader, Xlsx, open_workbook};
use sqlx::PgConnection;

use crate::repositories::bls_repository::{self, Food, FoodNutrient, Nutrient, NutrientValue};

const USAGE: &str = "Aufruf: backend import-bls <daten.xlsx> <komponenten.xlsx>";
const IMPORT_LOCK: i64 = i64::from_be_bytes(*b"MISABLS4");
const VALUE_BATCH_SIZE: usize = 5000;
const FOOD_HEADERS: [&str; 3] = ["BLS Code", "Lebensmittelbezeichnung", "Food name"];
const COMPONENT_HEADERS: [&str; 9] = [
    "Index",
    "Nährstoffcode / Component code",
    "Nährstoffbezeichnung",
    "Component name",
    "Einheit / Unit",
    "Nährstoffgruppe",
    "Component group",
    "Formeln / Formula",
    "Formelanwendung / Formula application",
];

type InputResult<T> = Result<T, String>;

struct Sheet<'a> {
    path: &'a Path,
    name: &'static str,
    cells: Range<Data>,
}

struct Components<'a> {
    nutrients: Vec<Nutrient<'a>>,
    groups: BTreeMap<&'a str, &'a str>,
    memberships: Vec<(&'a str, &'a str)>,
}

struct FoodData<'a> {
    foods: Vec<Food<'a>>,
    nutrient_codes: Vec<&'a str>,
    values: Vec<NutrientValue<'a>>,
}

pub async fn run(args: Vec<OsString>) -> Result<(), Box<dyn std::error::Error>> {
    let (data_path, components_path) = match args.as_slice() {
        [help] if help == "--help" || help == "-h" => {
            println!("{USAGE}");
            return Ok(());
        }
        [data, components] => (Path::new(data), Path::new(components)),
        _ => return Err(USAGE.into()),
    };

    let component_sheet = Sheet::open(components_path, "BLS_4_0")?;
    let components = read_components(&component_sheet)?;
    let data_sheet = Sheet::open(data_path, "BLS_4_0_Daten_2025_DE")?;
    let data = read_food_data(&data_sheet, &components.nutrients)?;
    println!(
        "BLS 4.0 eingelesen: {} Lebensmittel, {} Nährstoffe, {} Gruppen, {} Gruppenzuordnungen, {} Nährstoffangaben.",
        data.foods.len(),
        components.nutrients.len(),
        components.groups.len(),
        components.memberships.len(),
        data.values.len()
    );

    let pool = crate::database::connect().await?;
    let mut tx = pool.begin().await?;
    sqlx::query("SELECT pg_advisory_xact_lock($1)")
        .bind(IMPORT_LOCK)
        .execute(&mut *tx)
        .await?;

    let group_ids = bls_repository::upsert_groups(&mut tx, &components.groups).await?;
    let nutrient_ids = bls_repository::upsert_nutrients(&mut tx, &components.nutrients).await?;
    let memberships: Vec<_> = components
        .memberships
        .iter()
        .map(|&(code, group)| (nutrient_ids[code], group_ids[group]))
        .collect();
    bls_repository::insert_memberships(&mut tx, &memberships).await?;
    let food_ids = bls_repository::upsert_foods(&mut tx, &data.foods).await?;
    let written = write_values(&mut tx, &data, &food_ids, &nutrient_ids).await?;
    tx.commit().await?;
    println!("BLS 4.0 importiert. {written} Nährstoffangaben neu gespeichert oder aktualisiert.");
    Ok(())
}

impl<'path> Sheet<'path> {
    fn open(path: &'path Path, name: &'static str) -> InputResult<Self> {
        let mut workbook: Xlsx<_> =
            open_workbook(path).map_err(|error| format!("{}: {error}", path.display()))?;
        let cells = workbook
            .worksheet_range(name)
            .map_err(|error| format!("{} (Blatt {name}): {error}", path.display()))?;
        let sheet = Sheet { path, name, cells };
        if sheet.cells.start() != Some((0, 0)) {
            return Err(sheet.error(0, 0, "Tabellenkopf ab A1 erwartet."));
        }
        Ok(sheet)
    }

    fn error(&self, row: usize, column: usize, message: impl std::fmt::Display) -> String {
        format!(
            "{} (Blatt {}), Zeile {}, Spalte {}: {message}",
            self.path.display(),
            self.name,
            row + 1,
            column + 1
        )
    }

    fn check_headers(&self, header: &[Data], expected: &[&str], start: usize) -> InputResult<()> {
        for (offset, &name) in expected.iter().enumerate() {
            let column = start + offset;
            if !matches!(header.get(column), Some(Data::String(text)) if text == name) {
                return Err(self.error(0, column, format_args!("Spaltenkopf {name:?} erwartet.")));
            }
        }
        Ok(())
    }

    fn text<'a>(
        &self,
        row: &'a [Data],
        index: usize,
        column: usize,
    ) -> InputResult<Option<&'a str>> {
        match &row[column] {
            Data::Empty => Ok(None),
            Data::String(text) if text.is_empty() => Ok(None),
            Data::String(text) => Ok(Some(text)),
            _ => Err(self.error(index, column, "Text oder leere Zelle erwartet.")),
        }
    }

    fn required_text<'a>(
        &self,
        row: &'a [Data],
        index: usize,
        column: usize,
    ) -> InputResult<&'a str> {
        self.text(row, index, column)?
            .filter(|text| !text.trim().is_empty())
            .ok_or_else(|| self.error(index, column, "Pflichtfeld ist leer."))
    }
}

fn read_components<'a>(sheet: &'a Sheet<'_>) -> InputResult<Components<'a>> {
    let mut rows = sheet.cells.rows();
    let header = rows
        .next()
        .ok_or_else(|| sheet.error(0, 0, "Tabellenkopf fehlt."))?;
    sheet.check_headers(header, &COMPONENT_HEADERS, 0)?;
    if header.len() != COMPONENT_HEADERS.len() {
        return Err(sheet.error(
            0,
            COMPONENT_HEADERS.len(),
            "Zusätzliche Spalte im Komponentenblatt.",
        ));
    }

    let mut nutrients = Vec::new();
    let mut groups = BTreeMap::new();
    let mut memberships = Vec::new();
    let mut codes = HashSet::new();
    let mut sort_orders = HashSet::new();
    for (offset, row) in rows.enumerate() {
        if row.iter().all(|cell| {
            matches!(cell, Data::Empty)
                || matches!(cell, Data::String(text) if text.trim().is_empty())
        }) {
            continue;
        }

        let index = offset + 1;
        let sort_order = match row[0] {
            Data::Int(value) => i32::try_from(value).ok(),
            Data::Float(value)
                if value.fract() == 0.0 && (1.0..=f64::from(i32::MAX)).contains(&value) =>
            {
                Some(value as i32)
            }
            _ => None,
        }
        .filter(|&value| value > 0)
        .ok_or_else(|| sheet.error(index, 0, "Positive ganzzahlige Sortierposition erwartet."))?;
        if !sort_orders.insert(sort_order) {
            return Err(sheet.error(index, 0, "Doppelte Sortierposition."));
        }
        let code = sheet.required_text(row, index, 1)?;
        if !codes.insert(code) {
            return Err(sheet.error(index, 1, format_args!("Doppelter Nährstoffcode {code:?}.")));
        }

        let names_de: Vec<_> = sheet
            .required_text(row, index, 5)?
            .split(';')
            .map(str::trim)
            .collect();
        let names_en: Vec<_> = sheet
            .required_text(row, index, 6)?
            .split(';')
            .map(str::trim)
            .collect();
        if names_de.len() != names_en.len() {
            return Err(sheet.error(
                index,
                6,
                "Die Anzahl der deutschen und englischen Gruppen weicht ab.",
            ));
        }
        let mut assigned = HashSet::new();
        for (name_de, name_en) in names_de.into_iter().zip(names_en) {
            if name_de.is_empty() || name_en.is_empty() {
                return Err(sheet.error(index, 5, "Leere Gruppenbezeichnung."));
            }
            if !assigned.insert(name_de) {
                return Err(sheet.error(
                    index,
                    5,
                    format_args!("Doppelte Gruppenzuordnung {name_de:?}."),
                ));
            }
            if let Some(previous) = groups.insert(name_de, name_en)
                && previous != name_en
            {
                return Err(sheet.error(
                    index,
                    6,
                    format_args!("Widersprüchliche Übersetzung für Gruppe {name_de:?}."),
                ));
            }
            memberships.push((code, name_de));
        }
        nutrients.push(Nutrient {
            code,
            name_de: sheet.required_text(row, index, 2)?,
            name_en: sheet.required_text(row, index, 3)?,
            unit: sheet.required_text(row, index, 4)?,
            sort_order,
            formula: sheet.text(row, index, 7)?,
            formula_application: sheet.text(row, index, 8)?,
        });
    }
    if nutrients.is_empty() {
        return Err(sheet.error(1, 1, "Das Komponentenblatt enthält keine Nährstoffe."));
    }
    Ok(Components {
        nutrients,
        groups,
        memberships,
    })
}

fn read_food_data<'a>(
    sheet: &'a Sheet<'_>,
    nutrients: &[Nutrient<'_>],
) -> InputResult<FoodData<'a>> {
    let mut rows = sheet.cells.rows();
    let header = rows
        .next()
        .ok_or_else(|| sheet.error(0, 0, "Tabellenkopf fehlt."))?;
    let nutrient_codes = read_value_headers(sheet, header, nutrients)?;
    let note_column = header.len() - 1;
    let mut foods = Vec::with_capacity(rows.len());
    let mut values = Vec::with_capacity(rows.len() * nutrient_codes.len());
    let mut codes = HashSet::new();
    for (offset, row) in rows.enumerate() {
        let index = offset + 1;
        let code = sheet.required_text(row, index, 0)?;
        if !codes.insert(code) {
            return Err(sheet.error(index, 0, format_args!("Doppelter BLS-Code {code:?}.")));
        }
        foods.push(Food {
            code,
            name_de: sheet.required_text(row, index, 1)?,
            name_en: sheet.required_text(row, index, 2)?,
            note: sheet.text(row, index, note_column)?,
        });
        for column in (FOOD_HEADERS.len()..note_column).step_by(3) {
            let (amount_per_100_g, value_marker) = match &row[column] {
                Data::Int(amount) => (Some(*amount as f64), None),
                Data::Float(amount) if amount.is_finite() => (Some(*amount), None),
                Data::Empty => (None, None),
                Data::String(marker) if marker.is_empty() => (None, None),
                Data::String(marker)
                    if matches!(
                        marker.as_str(),
                        "-" | "TR" | "<LOD" | "<LOQ" | "<LOD or <LOQ"
                    ) =>
                {
                    (None, Some(marker.as_str()))
                }
                cell => {
                    return Err(sheet.error(
                        index,
                        column,
                        format_args!("Ungültiger Nährstoffwert {cell:?}."),
                    ));
                }
            };
            values.push(NutrientValue {
                amount_per_100_g,
                value_marker,
                provenance: sheet.text(row, index, column + 1)?,
                reference: sheet.text(row, index, column + 2)?,
            });
        }
    }
    if foods.is_empty() {
        return Err(sheet.error(1, 0, "Das Datenblatt enthält keine Lebensmittel."));
    }
    Ok(FoodData {
        foods,
        nutrient_codes,
        values,
    })
}

fn read_value_headers<'a>(
    sheet: &Sheet<'_>,
    header: &'a [Data],
    nutrients: &[Nutrient<'_>],
) -> InputResult<Vec<&'a str>> {
    sheet.check_headers(header, &FOOD_HEADERS, 0)?;
    let note_column = FOOD_HEADERS.len() + nutrients.len() * 3;
    if header.len() != note_column + 1 {
        return Err(sheet.error(
            0,
            0,
            format_args!(
                "{} Spalten erwartet, {} gefunden.",
                note_column + 1,
                header.len()
            ),
        ));
    }
    sheet.check_headers(header, &["Hinweis"], note_column)?;
    let mut units: HashMap<_, _> = nutrients
        .iter()
        .map(|nutrient| (nutrient.code, nutrient.unit))
        .collect();
    let mut codes = Vec::with_capacity(nutrients.len());
    for column in (FOOD_HEADERS.len()..note_column).step_by(3) {
        let value_header = sheet.required_text(header, 0, column)?;
        let (code, label) = value_header
            .split_once(' ')
            .ok_or_else(|| sheet.error(0, column, "Nährstoffcode und Bezeichnung erwartet."))?;
        let unit = units.remove(code).ok_or_else(|| {
            sheet.error(
                0,
                column,
                format_args!("Unbekannter oder doppelter Nährstoffcode {code:?}."),
            )
        })?;
        if !label.ends_with(&format!(" [{unit}/100g]")) {
            return Err(sheet.error(
                0,
                column,
                format_args!("Einheit [{unit}/100g] für {code} erwartet."),
            ));
        }
        sheet.check_headers(
            header,
            &[
                &format!("{code} Datenherkunft"),
                &format!("{code} Referenz"),
            ],
            column + 1,
        )?;
        codes.push(code);
    }
    Ok(codes)
}

async fn write_values(
    connection: &mut PgConnection,
    data: &FoodData<'_>,
    food_ids: &HashMap<String, i32>,
    nutrient_ids: &HashMap<String, i32>,
) -> Result<u64, sqlx::Error> {
    let column_ids: Vec<_> = data
        .nutrient_codes
        .iter()
        .map(|&code| nutrient_ids[code])
        .collect();
    let mut batch = Vec::with_capacity(VALUE_BATCH_SIZE);
    let mut written = 0;
    for (food, values) in data
        .foods
        .iter()
        .zip(data.values.chunks_exact(column_ids.len()))
    {
        let food_id = food_ids[food.code];
        for (&nutrient_id, &value) in column_ids.iter().zip(values) {
            batch.push(FoodNutrient {
                food_id,
                nutrient_id,
                value,
            });
            if batch.len() == VALUE_BATCH_SIZE {
                written += bls_repository::upsert_values(connection, &batch).await?;
                batch.clear();
            }
        }
    }
    if !batch.is_empty() {
        written += bls_repository::upsert_values(connection, &batch).await?;
    }
    Ok(written)
}
