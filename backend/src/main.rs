use crate::api::router::create_router;

pub mod api;
mod database;
mod models;
pub mod repositories;
mod services;
mod validation;

#[tokio::main]
async fn main() -> Result<(), Box<dyn std::error::Error>> {
    dotenvy::dotenv().ok();

    let mut args = std::env::args_os().skip(1);
    if let Some(command) = args.next() {
        if command == "import-bls" {
            return services::bls_import::run(args.collect()).await;
        }
        if command == "import-dance" {
            return services::dance_import::run(args.collect()).await;
        }
        if command == "import-fitness-exercises" {
            return services::fitness_exercise_import::run(args.collect()).await;
        }
        return Err(format!("Unbekanntes Kommando: {}", command.to_string_lossy()).into());
    }

    let pool = database::connect().await?;

    let app = create_router(pool.clone())?;

    let listener = tokio::net::TcpListener::bind("127.0.0.1:3000").await?;
    let maintenance = tokio::spawn(services::maintenance_service::run(pool.clone()));

    println!("Server started on http://{}", listener.local_addr()?);

    axum::serve(listener, app).await?;

    maintenance.abort();
    pool.close().await;

    Ok(())
}
