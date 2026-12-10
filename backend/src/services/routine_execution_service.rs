use crate::api::error::{ApiError, ApiResult};
use crate::models::entity::EntityType;
use crate::models::routine::{CreateRoutineRequest, Routine};
use crate::repositories::entity_repository;
use crate::repositories::routine_repository::{self, ExecutionWindow};
use chrono::{Datelike, Duration, Months, NaiveDate, NaiveDateTime, NaiveTime};
use serde_json::json;
use sqlx::{PgPool, Postgres, Transaction};

const MONTHS_IN_GREGORIAN_CYCLE: u32 = 4_800;
const YEARS_IN_GREGORIAN_CYCLE: u32 = 400;
const PLANNING_HORIZON_DAYS: i64 = 90;

#[derive(Clone, Copy, PartialEq, Eq)]
enum Frequency {
    Daily,
    Weekly,
    Monthly,
    Yearly,
}

struct Rule {
    start_date: NaiveDate,
    frequency: Frequency,
    interval: u32,
    until_date: Option<NaiveDate>,
}

pub fn valid_recurrence_rule(value: &str) -> bool {
    parse_frequency_and_interval(value).is_some()
}

pub async fn generate_executions(pool: &PgPool) -> Result<usize, sqlx::Error> {
    let mut created = 0;
    for id in routine_repository::get_active_routine_ids(pool).await? {
        let mut transaction = pool.begin().await?;
        created += generate_routine_executions(&mut transaction, id).await?;
        transaction.commit().await?;
    }
    Ok(created)
}

pub async fn save_routine(
    pool: &PgPool,
    id: Option<i32>,
    settings: &CreateRoutineRequest,
    name: &str,
) -> ApiResult<i32> {
    let mut transaction = pool.begin().await?;
    let existing = match id {
        Some(id) => Some(
            routine_repository::lock_routine(&mut transaction, id)
                .await?
                .ok_or(ApiError::NotFound)?,
        ),
        None => None,
    };
    let id = routine_repository::save_routine(&mut transaction, existing.as_ref(), settings, name)
        .await
        .map_err(|error| match error.as_database_error() {
            Some(db) if db.is_unique_violation() => ApiError::Conflict,
            Some(db) if db.is_foreign_key_violation() => ApiError::BadRequest,
            _ => error.into(),
        })?
        .ok_or(ApiError::Conflict)?;

    if let Some(before) = existing {
        let changes = [
            (1, json!(before.name), json!(name)),
            (
                2,
                json!(before.recurrence_rule),
                json!(settings.recurrence_rule),
            ),
            (3, json!(before.start_at), json!(settings.start_at)),
            (4, json!(before.end_on), json!(settings.end_on)),
            (
                5,
                json!(before.max_occurrences),
                json!(settings.max_occurrences),
            ),
            (
                6,
                json!(before.estimated_duration_minutes),
                json!(settings.estimated_duration_minutes),
            ),
            (
                7,
                json!(before.is_active),
                json!(settings.is_active.unwrap_or(before.is_active)),
            ),
            (
                9,
                json!(before.flexible_period),
                json!(settings.flexible_period),
            ),
            (
                10,
                json!(before.occurrences_per_period),
                json!(settings.occurrences_per_period),
            ),
            (
                11,
                json!(before.expiration_policy),
                json!(settings.expiration_policy),
            ),
            (
                12,
                json!(before.workout_plan_id),
                json!(settings.workout_plan_id),
            ),
        ];
        if changes
            .iter()
            .any(|(field, old, new)| *field < 11 && old != new)
        {
            routine_repository::delete_untouched_future_executions(&mut transaction, id).await?;
        }
        for (field, old, new) in changes {
            if old != new {
                entity_repository::create_field_version(
                    &mut transaction,
                    before.entity_id,
                    EntityType::Routine,
                    field,
                    old,
                    new,
                )
                .await?;
            }
        }
    }

    generate_routine_executions(&mut transaction, id).await?;
    transaction.commit().await?;
    Ok(id)
}

async fn generate_routine_executions(
    transaction: &mut Transaction<'_, Postgres>,
    id: i32,
) -> Result<usize, sqlx::Error> {
    let Some(routine) = routine_repository::lock_routine(transaction, id).await? else {
        return Ok(0);
    };
    if !routine.is_active {
        return Ok(0);
    }
    let now: NaiveDateTime = sqlx::query_scalar("SELECT NOW() AT TIME ZONE 'Europe/Berlin'")
        .fetch_one(&mut **transaction)
        .await?;

    let windows = if let Some(rule) = &routine.recurrence_rule {
        fixed_windows(&routine, rule, now)
    } else {
        flexible_window(&routine, now.date()).into_iter().collect()
    };
    let count =
        routine_repository::create_execution_windows(transaction, &routine, &windows).await?;
    routine_repository::expire_executions(transaction, &routine).await?;
    Ok(count)
}

fn fixed_windows(routine: &Routine, value: &str, now: NaiveDateTime) -> Vec<ExecutionWindow> {
    let Some((frequency, interval)) = parse_frequency_and_interval(value) else {
        return Vec::new();
    };
    let horizon = now.date() + Duration::days(PLANNING_HORIZON_DAYS);
    let start_date = routine.start_at.date();
    let time = routine.start_at.time();
    let rule = Rule {
        start_date,
        frequency,
        interval,
        until_date: routine.end_on,
    };
    let mut date = if routine.max_occurrences.is_some() || start_date >= now.date() {
        Some(start_date)
    } else {
        next_matching_date(&rule, now.date())
    };
    let mut remaining = routine.max_occurrences.unwrap_or(i32::MAX);
    let mut windows = Vec::new();
    while let Some(occurrence) = date {
        if occurrence > horizon || remaining == 0 {
            break;
        }
        remaining -= 1;
        date = if remaining > 0 {
            occurrence
                .succ_opt()
                .and_then(|next| next_matching_date(&rule, next))
        } else {
            None
        };
        let start = occurrence.and_time(time);
        if occurrence >= now.date() {
            if let Some(end) = date.map(|next| next.and_time(time)).or_else(|| {
                occurrence
                    .succ_opt()
                    .map(|next| next.and_time(NaiveTime::MIN))
            }) {
                windows.push(ExecutionWindow {
                    start,
                    end,
                    has_next: date.is_some(),
                    count: None,
                });
            }
        }
    }
    windows
}

fn flexible_window(routine: &Routine, today: NaiveDate) -> Option<ExecutionWindow> {
    let (period_start, next_start) = match routine.flexible_period.as_deref()? {
        "Daily" => (today, today.succ_opt()?),
        "Weekly" => {
            let monday = today - Duration::days(i64::from(today.weekday().num_days_from_monday()));
            (monday, monday + Duration::weeks(1))
        }
        "Monthly" => {
            let first = today.with_day(1)?;
            (first, first.checked_add_months(Months::new(1))?)
        }
        _ => return None,
    };
    let start = period_start.max(routine.start_at.date());
    let end = routine
        .end_on
        .and_then(|day| day.succ_opt())
        .map_or(next_start, |limit| limit.min(next_start));
    (start <= today && today < end).then_some(ExecutionWindow {
        start: start.and_time(NaiveTime::MIN),
        end: end.and_time(NaiveTime::MIN),
        has_next: routine.end_on.is_none_or(|limit| next_start <= limit),
        count: routine.occurrences_per_period,
    })
}

fn next_matching_date(rule: &Rule, from: NaiveDate) -> Option<NaiveDate> {
    let candidate = match rule.frequency {
        Frequency::Daily => next_fixed_interval_date(rule, from, i64::from(rule.interval)),
        Frequency::Weekly => next_fixed_interval_date(rule, from, 7 * i64::from(rule.interval)),
        Frequency::Monthly => next_monthly_date(rule, from),
        Frequency::Yearly => next_yearly_date(rule, from),
    }?;
    (!rule.until_date.is_some_and(|until| candidate > until)).then_some(candidate)
}

fn next_fixed_interval_date(rule: &Rule, from: NaiveDate, interval_days: i64) -> Option<NaiveDate> {
    let elapsed = (from - rule.start_date).num_days().max(1);
    let offset = divide_rounding_up(elapsed, interval_days).checked_mul(interval_days)?;
    rule.start_date
        .checked_add_signed(Duration::try_days(offset)?)
}

fn next_monthly_date(rule: &Rule, from: NaiveDate) -> Option<NaiveDate> {
    let start_month = month_number(rule.start_date);
    let elapsed_months = (month_number(from) - start_month).max(0);
    let interval = i64::from(rule.interval);
    let mut month_offset = divide_rounding_up(elapsed_months, interval).checked_mul(interval)?;

    for _ in 0..cycle_steps(MONTHS_IN_GREGORIAN_CYCLE, rule.interval) {
        let (year, month) = year_and_month(start_month.checked_add(month_offset)?)?;
        if let Some(date) = NaiveDate::from_ymd_opt(year, month, rule.start_date.day()) {
            if date >= from && date > rule.start_date {
                return Some(date);
            }
        }
        month_offset = month_offset.checked_add(interval)?;
    }
    None
}

fn next_yearly_date(rule: &Rule, from: NaiveDate) -> Option<NaiveDate> {
    let elapsed_years = (i64::from(from.year()) - i64::from(rule.start_date.year())).max(0);
    let interval = i64::from(rule.interval);
    let mut year_offset = divide_rounding_up(elapsed_years, interval).checked_mul(interval)?;

    for _ in 0..cycle_steps(YEARS_IN_GREGORIAN_CYCLE, rule.interval) {
        let year =
            i32::try_from(i64::from(rule.start_date.year()).checked_add(year_offset)?).ok()?;
        if let Some(date) =
            NaiveDate::from_ymd_opt(year, rule.start_date.month(), rule.start_date.day())
        {
            if date >= from && date > rule.start_date {
                return Some(date);
            }
        }
        year_offset = year_offset.checked_add(interval)?;
    }
    None
}

fn month_number(date: NaiveDate) -> i64 {
    i64::from(date.year()) * 12 + i64::from(date.month0())
}

fn year_and_month(month: i64) -> Option<(i32, u32)> {
    let year = i32::try_from(month.div_euclid(12)).ok()?;
    let month = u32::try_from(month.rem_euclid(12)).ok()? + 1;
    Some((year, month))
}

fn divide_rounding_up(value: i64, divisor: i64) -> i64 {
    if value == 0 {
        0
    } else {
        (value - 1) / divisor + 1
    }
}

fn cycle_steps(cycle: u32, interval: u32) -> u32 {
    cycle / greatest_common_divisor(cycle, interval % cycle)
}

fn greatest_common_divisor(mut left: u32, mut right: u32) -> u32 {
    while right != 0 {
        (left, right) = (right, left % right);
    }
    left
}

fn parse_frequency(value: &str) -> Option<Frequency> {
    match value {
        "DAILY" => Some(Frequency::Daily),
        "WEEKLY" => Some(Frequency::Weekly),
        "MONTHLY" => Some(Frequency::Monthly),
        "YEARLY" => Some(Frequency::Yearly),
        _ => None,
    }
}

fn parse_frequency_and_interval(value: &str) -> Option<(Frequency, u32)> {
    let value = value.strip_prefix("FREQ=")?;
    let (frequency, interval) = match value.split_once(";INTERVAL=") {
        Some((frequency, interval)) => (frequency, interval.parse::<u32>().ok()?),
        None => (value, 1),
    };
    (interval > 0).then_some((parse_frequency(frequency)?, interval))
}
