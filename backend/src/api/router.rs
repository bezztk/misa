use crate::api::handlers::{
    book_handler, calendar_entry_handler, comment_handler, context_handler, document_handler,
    domain_handler, entity_handler, file_handler, flashcard_handler, goal_handler, idea_handler,
    journal_handler, media_asset_handler, media_handler, metadata_handler, music_handler,
    person_handler, routine_handler, rss_handler, short_term_learning_handler, source_handler,
    task_handler, text_entry_handler,
};
use axum::{
    Router,
    routing::{delete, get, patch, post, put},
};
use sqlx::PgPool;

pub fn create_router(pool: PgPool) -> std::io::Result<Router> {
    let api_routes = Router::new()
        .route(
            "/media-assets",
            get(media_asset_handler::list)
                .post(media_asset_handler::upload)
                .delete(media_asset_handler::delete),
        )
        .route("/media-assets/album", put(media_asset_handler::assign))
        .route(
            "/media-assets/{id}",
            get(media_asset_handler::get).patch(media_asset_handler::set_favorite),
        )
        .route(
            "/media-assets/{id}/original",
            get(media_asset_handler::original),
        )
        .route(
            "/media-assets/{id}/filename",
            patch(media_asset_handler::rename_icon),
        )
        .route(
            "/media-assets/{id}/thumbnail",
            get(media_asset_handler::thumbnail),
        )
        .route(
            "/media-assets/{id}/image-preview",
            get(media_asset_handler::image_preview),
        )
        .route(
            "/media-albums",
            get(media_asset_handler::albums).post(media_asset_handler::create_album),
        )
        .route(
            "/media-albums/{id}",
            patch(media_asset_handler::rename_album).delete(media_asset_handler::delete_album),
        )
        .route("/books", get(book_handler::list).post(book_handler::create))
        .route(
            "/books/{id}",
            get(book_handler::get).patch(book_handler::update_chapter),
        )
        .route(
            "/books/{id}/chapters/{chapter_index}/text-entries",
            get(text_entry_handler::get_chapter_entries),
        )
        .route(
            "/text-entries",
            get(text_entry_handler::get_collection).post(text_entry_handler::create_entry),
        )
        .route(
            "/text-entries/{id}",
            put(text_entry_handler::update_entry).delete(text_entry_handler::delete_entry),
        )
        .route(
            "/text-categories",
            get(text_entry_handler::get_categories).post(text_entry_handler::create_category),
        )
        .route(
            "/text-categories/{id}",
            put(text_entry_handler::update_category).delete(text_entry_handler::delete_category),
        )
        .route("/journal", get(journal_handler::get_journal))
        .route(
            "/journal/prompts/{id}/appearance",
            put(journal_handler::update_prompt_appearance),
        )
        .route("/journal/entries", post(journal_handler::create_entry))
        .route(
            "/journal/entries/{id}",
            patch(journal_handler::update_entry).delete(journal_handler::delete_entry),
        )
        .route(
            "/journal/relation-targets",
            get(journal_handler::get_relation_targets),
        )
        .route(
            "/journal/entries/{id}/relations",
            get(journal_handler::get_entry_relations).post(journal_handler::create_entry_relation),
        )
        .route(
            "/journal/entries/{id}/relations/{relation_id}",
            delete(journal_handler::delete_entry_relation),
        )
        .route(
            "/sources",
            get(source_handler::get_sources).post(source_handler::create_source),
        )
        .route(
            "/sources/documents",
            post(source_handler::create_document_source),
        )
        .route(
            "/sources/{id}",
            patch(source_handler::update_source).delete(source_handler::delete_source),
        )
        .route(
            "/source-categories",
            get(source_handler::get_categories).post(source_handler::create_category),
        )
        .route(
            "/source-categories/{id}",
            put(source_handler::update_category).delete(source_handler::delete_category),
        )
        .route("/media", get(media_handler::get_all))
        .route("/media/import", post(media_handler::import_media))
        .route("/music", get(music_handler::list_tracks))
        .route("/music/ratings", get(music_handler::list_ratings))
        .route("/music/genres", post(music_handler::create_genre))
        .route(
            "/music/genres/parents",
            get(music_handler::list_genre_parents),
        )
        .route("/music/import", post(music_handler::import_track))
        .route(
            "/music/playback/ids/{kind}",
            post(music_handler::reserve_playback_id),
        )
        .route(
            "/music/playback/{session_id}",
            post(music_handler::log_playback),
        )
        .route(
            "/music/{id}",
            get(music_handler::get_track)
                .patch(music_handler::update_track)
                .delete(music_handler::delete_track),
        )
        .route("/music/{id}/audio", get(music_handler::track_audio))
        .route(
            "/music/{id}/genres/statistics",
            post(music_handler::genre_statistics),
        )
        .route(
            "/media/{id}",
            get(media_handler::get_media)
                .patch(media_handler::update_media)
                .delete(media_handler::delete_media),
        )
        .route("/media/{id}/sync", post(media_handler::sync_media))
        .route("/media/{id}/seasons", get(media_handler::get_seasons))
        .route(
            "/media/{id}/progress",
            get(media_handler::get_series_progress),
        )
        .route(
            "/media/{id}/seasons/{season_id}/episodes",
            get(media_handler::get_episodes),
        )
        .route(
            "/media/{id}/seasons/{season_id}/progress",
            get(media_handler::get_season_progress),
        )
        .route(
            "/media/{id}/seasons/{season_id}/mark-watched",
            post(media_handler::mark_season_watched),
        )
        .route(
            "/media/{id}/seasons/{season_id}/episodes/{episode_id}",
            patch(media_handler::update_episode_watched),
        )
        .route(
            "/rss/feeds",
            get(rss_handler::get_feeds).post(rss_handler::create_feed),
        )
        .route(
            "/rss/feeds/{id}",
            patch(rss_handler::update_feed).delete(rss_handler::delete_feed),
        )
        .route("/rss/feeds/refresh", post(rss_handler::refresh_all_feeds))
        .route("/rss/feeds/{id}/refresh", post(rss_handler::refresh_feed))
        .route("/rss/feeds/{id}/read", post(rss_handler::mark_feed_read))
        .route("/rss/entries", get(rss_handler::get_entries))
        .route("/rss/entries/{id}", patch(rss_handler::update_entry))
        .route(
            "/routines",
            get(routine_handler::get_routines).post(routine_handler::create_routine),
        )
        .route(
            "/routines/system-types",
            get(routine_handler::get_system_routine_types),
        )
        .route(
            "/routines/generate-executions",
            post(routine_handler::generate_executions),
        )
        .route(
            "/routines/{id}",
            put(routine_handler::update_routine).delete(routine_handler::delete_routine),
        )
        .route(
            "/routine-executions/{id}/schedule",
            put(routine_handler::schedule_execution),
        )
        .route(
            "/calendar-entries",
            get(calendar_entry_handler::get_calendar_entries)
                .post(calendar_entry_handler::create_calendar_entry),
        )
        .route(
            "/calendar-entries/{id}",
            patch(calendar_entry_handler::update_calendar_entry)
                .delete(calendar_entry_handler::delete_calendar_entry),
        )
        .route(
            "/ideas",
            get(idea_handler::get_ideas).post(idea_handler::create_idea),
        )
        .route("/ideas/{id}", delete(idea_handler::delete_idea))
        .route(
            "/ideas/{id}/fields/{field_id}",
            patch(idea_handler::update_idea_field),
        )
        .route(
            "/ideas/{id}/context",
            put(idea_handler::update_idea_context),
        )
        .route(
            "/entities/{entity_id}/comments",
            post(comment_handler::create_comment),
        )
        .route(
            "/entities/{entity_id}/versions",
            get(entity_handler::get_field_versions),
        )
        .route(
            "/entities/{entity_id}/ratings",
            get(entity_handler::get_ratings).patch(entity_handler::update_ratings),
        )
        .route(
            "/comments/{id}",
            patch(comment_handler::update_comment).delete(comment_handler::delete_comment),
        )
        .route("/domain-tree", get(domain_handler::get_domain_tree))
        .route("/domains/{id}", patch(domain_handler::update_domain))
        .route(
            "/domain-nodes",
            post(domain_handler::create_domain_node_without_domain),
        )
        .route(
            "/domain-nodes/{parent_id}/children",
            post(domain_handler::create_domain_node),
        )
        .route(
            "/domains/{domain_id}/nodes",
            post(domain_handler::create_root_domain_node),
        )
        .route(
            "/domain-nodes/{id}",
            delete(domain_handler::delete_domain_node),
        )
        .route(
            "/domain-nodes/{id}/fields/{field_id}",
            patch(domain_handler::update_domain_node_field),
        )
        .route(
            "/domain-nodes/{id}/context",
            put(domain_handler::update_domain_node_context),
        )
        .route(
            "/domain-nodes/{id}/pursuit",
            put(domain_handler::update_pursuit),
        )
        .route(
            "/domain-nodes/{node_id}/document",
            get(document_handler::get_document)
                .post(document_handler::create_document)
                .put(document_handler::update_document)
                .delete(document_handler::delete_document),
        )
        .route(
            "/domain-nodes/{node_id}/document/versions",
            get(document_handler::get_document_versions),
        )
        .route(
            "/domain-nodes/{node_id}/document/versions/{version}/restore",
            post(document_handler::restore_document_version),
        )
        .route(
            "/flashcards/due",
            get(flashcard_handler::get_due_flashcards),
        )
        .route(
            "/flashcards/{id}",
            delete(flashcard_handler::delete_flashcard),
        )
        .route(
            "/flashcards/{id}/fields/{field_id}",
            patch(flashcard_handler::update_flashcard_field),
        )
        .route(
            "/flashcards/{id}/reviews",
            post(flashcard_handler::review_flashcard),
        )
        .route(
            "/flashcard-sessions",
            get(flashcard_handler::get_finished_sessions).post(flashcard_handler::start_session),
        )
        .route(
            "/flashcard-sessions/{id}/end",
            post(flashcard_handler::end_session),
        )
        .route(
            "/domain-nodes/{node_id}/flashcards",
            get(flashcard_handler::get_flashcards).post(flashcard_handler::create_flashcard),
        )
        .route(
            "/short-term-learning/sets",
            get(short_term_learning_handler::get_sets)
                .post(short_term_learning_handler::create_set),
        )
        .route(
            "/short-term-learning/sets/{id}",
            delete(short_term_learning_handler::delete_set),
        )
        .route(
            "/short-term-learning/sets/{id}/reset",
            post(short_term_learning_handler::reset_set),
        )
        .route(
            "/short-term-learning/sets/{id}/cards",
            get(short_term_learning_handler::get_cards)
                .post(short_term_learning_handler::import_cards),
        )
        .route(
            "/short-term-learning/cards/{id}",
            patch(short_term_learning_handler::update_card)
                .delete(short_term_learning_handler::delete_card),
        )
        .route(
            "/short-term-learning/cards/{id}/rating",
            post(short_term_learning_handler::rate_card),
        )
        .route(
            "/domain-nodes/{node_id}/sources",
            get(source_handler::get_node_sources),
        )
        .route(
            "/domain-nodes/{node_id}/sources/{source_id}",
            put(source_handler::link_node_source).delete(source_handler::unlink_node_source),
        )
        .route("/metadata", get(metadata_handler::get_metadata))
        .route(
            "/persons",
            get(person_handler::list).post(person_handler::create),
        )
        .route(
            "/persons/{id}",
            put(person_handler::update).delete(person_handler::delete),
        )
        .route(
            "/contexts",
            get(context_handler::get_contexts).post(context_handler::create_context),
        )
        .route(
            "/contexts/{id}",
            put(context_handler::update_context).delete(context_handler::delete_context),
        )
        .route("/contexts/{id}/goals", post(goal_handler::create_goal))
        .route("/goals/{id}", put(goal_handler::update_goal))
        .route(
            "/goals/{id}/completion",
            put(goal_handler::set_goal_completion),
        )
        .route(
            "/goals/{id}/entities/{entity_id}",
            put(goal_handler::link_entity).delete(goal_handler::unlink_entity),
        )
        .route("/tasks/{id}", delete(task_handler::delete_task))
        .route(
            "/tasks/{id}/fields/{field_id}",
            patch(task_handler::update_task_field),
        )
        .route(
            "/tasks/{id}/contexts",
            put(task_handler::update_task_contexts),
        )
        .route(
            "/tasks/{id}/relations",
            get(task_handler::get_task_relations).post(task_handler::create_task_relation),
        )
        .route(
            "/tasks/{id}/relations/{relation_id}",
            delete(task_handler::delete_task_relation),
        )
        .route(
            "/tasks",
            get(task_handler::get_tasks).post(task_handler::create_task),
        );

    Ok(Router::new().route("/health", get(health)).nest(
        "/api",
        api_routes.with_state(pool).merge(file_handler::router()?),
    ))
}

async fn health() -> &'static str {
    "OK"
}
