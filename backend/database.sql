--region Zentrale Entitaeten
CREATE TABLE entity_types
(
    id   integer PRIMARY KEY,
    name varchar(50) NOT NULL UNIQUE
);
INSERT INTO entity_types (id, name)
VALUES (1, 'domain_node'),
       (2, 'systemtask'),
       (6, 'flashcard'),
       (7, 'calendar_entry'),
       (9, 'ideas'),
       (10, 'media'),
       (11, 'routine'),
       (12, 'goal'),
       (13, 'person'),
       (14, 'track'),
       (15, 'journal_entry'),
       (17, 'product'),
       (18, 'dance'),
       (19, 'fitness_exercise'),
       (20, 'workout_plan'),
       (21, 'decision'),
       (22, 'decision_forecast'),
       (23, 'experiment'),
       (24, 'principle'),
       (25, 'personal_rule'),
       (26, 'personal_boundary'),
       (27, 'self_image_entry'),
       (28, 'character_trait');

CREATE TABLE importance_levels
(
    id           INT PRIMARY KEY,
    name         varchar(50) NOT NULL UNIQUE,
    display_name varchar(50) NOT NULL,
    description  text        NOT NULL
);
INSERT INTO importance_levels (id, name, display_name, description)
VALUES (1, 'Trivial', 'Triviale Wichtigkeit', 'Hat kaum nennenswerte Auswirkungen'),
       (2, 'Low', 'Niedrige Wichtigkeit', 'Bringt einen geringfügigen persönlichen Nutzen'),
       (3, 'Medium', 'Mittlere Wichtigkeit', 'Ist sinnvoll, aber nicht wesentlich'),
       (4, 'High', 'Hohe Wichtigkeit', 'Leistet einen bedeutenden Beitrag'),
       (5, 'VeryHigh', 'Sehr hohe Wichtigkeit', 'Hat wesentliche langfristige Auswirkungen'),
       (6, 'Critical', 'Kritische Wichtigkeit', 'Hat entscheidende oder schwerwiegende Konsequenzen');

CREATE TABLE urgency_levels
(
    id           INT PRIMARY KEY,
    name         varchar(50) NOT NULL UNIQUE,
    display_name varchar(50) NOT NULL,
    description  text        NOT NULL
);
INSERT INTO urgency_levels (id, name, display_name, description)
VALUES (1, 'None', 'Keine Dringlichkeit', 'Unterliegt keinem zeitlichen Handlungsdruck'),
       (2, 'Low', 'Niedrige Dringlichkeit', 'Kann weitgehend flexibel erledigt werden'),
       (3, 'Medium', 'Mittlere Dringlichkeit', 'Sollte in absehbarer Zeit erfolgen'),
       (4, 'High', 'Hohe Dringlichkeit', 'Sollte zeitnah erledigt werden'),
       (5, 'VeryHigh', 'Sehr hohe Dringlichkeit', 'Sollte schnellstmöglich erledigt werden'),
       (6, 'Critical', 'Kritische Dringlichkeit', 'Erfordert unmittelbares Handeln');

CREATE TABLE entities
(
    id            integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    type_id       integer     NOT NULL REFERENCES entity_types (id),
    version       integer     NOT NULL DEFAULT 1,
    created_at    timestamptz NOT NULL DEFAULT NOW(),
    updated_at    timestamptz NOT NULL DEFAULT NOW(),
    importance_id INT REFERENCES importance_levels (id),
    urgency_id    INT REFERENCES urgency_levels (id),
    archived_at   timestamptz
);

CREATE TABLE entity_relation_types
(
    id   integer PRIMARY KEY,
    name varchar(50) NOT NULL UNIQUE
);
INSERT INTO entity_relation_types (id, name)
VALUES (1, 'contains'),
       (2, 'depends_on'),
       (3, 'should_follow'),
       (4, 'relates_to'),
       (5, 'contributes_to');

CREATE TABLE entity_relations
(
    id               integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    source_entity_id integer NOT NULL REFERENCES entities (id) ON DELETE CASCADE,
    target_entity_id integer NOT NULL REFERENCES entities (id) ON DELETE CASCADE,
    relation_type_id integer NOT NULL REFERENCES entity_relation_types (id),

    UNIQUE (source_entity_id, target_entity_id, relation_type_id),
    CONSTRAINT entity_relations_distinct_entities CHECK (source_entity_id <> target_entity_id),
    CONSTRAINT entity_relations_relates_to_order CHECK (
        relation_type_id <> 4 OR source_entity_id < target_entity_id
        )
);
CREATE INDEX idx_entity_relations_target_entity_id ON entity_relations (target_entity_id);

CREATE TABLE contexts
(
    id    integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    title varchar(150) NOT NULL,
    icon_id INT,
    icon_color varchar(7)
);

CREATE TABLE goals
(
    entity_id    integer PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    context_id   integer      NOT NULL REFERENCES contexts (id),
    name         varchar(150) NOT NULL,
    description  text,
    deadline     date,
    completed_at timestamptz
);
CREATE INDEX idx_goals_context_id ON goals (context_id);

CREATE TABLE context_entities
(
    id         integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    context_id integer NOT NULL REFERENCES contexts (id) ON DELETE CASCADE,
    entity_id  integer NOT NULL UNIQUE REFERENCES entities (id) ON DELETE CASCADE
);
CREATE INDEX idx_context_entities_context_id ON context_entities (context_id);

CREATE TABLE entity_fields
(
    id             integer PRIMARY KEY,
    entity_type_id integer     NOT NULL REFERENCES entity_types (id),
    field_type_id  integer     NOT NULL,
    name           varchar(50) NOT NULL,

    UNIQUE (entity_type_id, field_type_id),
    UNIQUE (entity_type_id, name)
);
INSERT INTO entity_fields (id, entity_type_id, field_type_id, name)
VALUES (1, 1, 1, 'name'),
       (2, 1, 2, 'knowledge_level_id'),
       (3, 1, 3, 'completeness_level_id'),
       (4, 1, 4, 'flashcard_status_id'),
       (5, 1, 5, 'verification_status_id'),
       (6, 1, 6, 'verification_level_id'),
       (7, 2, 1, 'name'),
       (8, 2, 2, 'state_id'),
       (12, 6, 1, 'front'),
       (13, 6, 2, 'back'),
       (17, 9, 1, 'title'),
       (18, 9, 2, 'content'),
       (19, 9, 3, 'phase_id'),
       (20, 9, 4, 'state_id'),
       (21, 2, 4, 'due_at'),
       (22, 11, 1, 'name'),
       (23, 11, 2, 'recurrence_rule'),
       (24, 11, 3, 'start_at'),
       (25, 11, 4, 'end_on'),
       (26, 11, 5, 'max_occurrences'),
       (27, 11, 6, 'estimated_duration_minutes'),
       (28, 11, 7, 'is_active'),
       (29, 11, 8, 'system_routine_type_key'),
       (30, 1, 7, 'pursuit_knowledge_level_id'),
       (31, 1, 8, 'pursuit_completeness_level_id'),
       (32, 1, 9, 'pursuit_flashcard_status_id'),
       (33, 1, 10, 'pursuit_verification_status_id'),
       (34, 1, 11, 'pursuit_verification_level_id'),
       (35, 13, 1, 'first_name'),
       (36, 13, 2, 'last_name'),
       (37, 13, 3, 'display_name'),
       (38, 13, 4, 'birth_date'),
       (39, 13, 5, 'death_date'),
       (40, 13, 6, 'gender'),
       (41, 13, 7, 'birthplace'),
       (42, 13, 8, 'nationality'),
       (43, 13, 9, 'description'),
       (44, 13, 10, 'email'),
       (45, 13, 11, 'phone_number'),
       (46, 13, 12, 'residence'),
       (47, 13, 13, 'address'),
       (48, 13, 14, 'website'),
       (49, 13, 15, 'category_id'),
       (50, 13, 16, 'social_accounts'),
       (51, 11, 9, 'flexible_period'),
       (52, 11, 10, 'occurrences_per_period'),
       (53, 11, 11, 'expiration_policy'),
       (64, 17, 2, 'rating'),
       (65, 17, 3, 'rating_reason'),
       (66, 13, 17, 'birth_date_text'),
       (67, 13, 18, 'death_date_text'),
       (68, 13, 19, 'deathplace'),
       (69, 18, 1, 'name'),
       (70, 18, 2, 'is_favorite'),
       (71, 18, 3, 'current_level_id'),
       (72, 18, 4, 'target_level_id'),
       (73, 18, 5, 'notes'),
       (74, 19, 1, 'name'),
       (75, 11, 12, 'workout_plan_id'),
       (76, 24, 1, 'name'),
       (77, 24, 2, 'description'),
       (78, 25, 1, 'statement'),
       (79, 25, 2, 'principle_id'),
       (80, 26, 1, 'statement'),
       (81, 26, 2, 'principle_id'),
       (82, 26, 3, 'initial_response'),
       (83, 26, 4, 'repeated_response'),
       (84, 27, 1, 'content'),
       (85, 27, 2, 'type'),
       (86, 28, 1, 'name'),
       (87, 28, 2, 'description'),
       (88, 28, 3, 'status');

CREATE TABLE entity_field_versions
(
    entity_id  integer     NOT NULL REFERENCES entities (id) ON DELETE CASCADE,
    version    integer     NOT NULL,
    field_id   integer     NOT NULL REFERENCES entity_fields (id),
    old_value  jsonb       NOT NULL,
    new_value  jsonb       NOT NULL,
    changed_at timestamptz NOT NULL DEFAULT NOW(),

    PRIMARY KEY (entity_id, version)
);

CREATE TABLE comments
(
    id         integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    entity_id  integer     NOT NULL REFERENCES entities (id) ON DELETE CASCADE,
    content    text        NOT NULL,
    created_at timestamptz NOT NULL DEFAULT NOW(),
    updated_at timestamptz NOT NULL DEFAULT NOW()
);
CREATE INDEX idx_comments_entity_id ON comments (entity_id);
--endregion

--region Personen
CREATE TABLE person_categories
(
    id   integer PRIMARY KEY,
    name varchar(50) NOT NULL UNIQUE
);
INSERT INTO person_categories (id, name)
VALUES (1, 'Privat'),
       (2, 'Musiker'),
       (3, 'Künstler');

CREATE TABLE persons
(
    entity_id    integer PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    first_name   text,
    last_name    text,
    display_name text,
    birth_date   date,
    death_date   date,
    birth_date_text text CHECK (birth_date IS NULL OR birth_date_text IS NULL),
    death_date_text text CHECK (death_date IS NULL OR death_date_text IS NULL),
    gender       text,
    birthplace   text,
    deathplace   text,
    nationality  text,
    description  text,
    email        text,
    phone_number text,
    residence    text,
    address      text,
    website      text,
    category_id  integer NOT NULL REFERENCES person_categories (id)
);

CREATE TABLE person_social_accounts
(
    id        integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    person_id integer NOT NULL REFERENCES persons (entity_id) ON DELETE CASCADE,
    platform  text    NOT NULL,
    username  text,
    url       text
);
CREATE INDEX idx_person_social_accounts_person_id ON person_social_accounts (person_id);
--endregion

--region Ideen
CREATE TABLE idea_phases
(
    id   integer PRIMARY KEY,
    name varchar(50) NOT NULL UNIQUE
);
INSERT INTO idea_phases (id, name)
VALUES (1, 'Vormerkung'),
       (2, 'Reifung'),
       (3, 'Ausarbeitung'),
       (5, 'Überprüfung');

CREATE TABLE idea_states
(
    id           integer PRIMARY KEY,
    name         varchar(50) NOT NULL UNIQUE,
    display_name varchar(50) NOT NULL UNIQUE,
    description  text        NOT NULL
);
INSERT INTO idea_states (id, name, display_name, description)
VALUES (1, 'active', 'Aktiv', 'Die Idee ist weiterhin relevant und kann jederzeit weiterentwickelt werden.'),
       (2, 'done', 'Abgeschlossen',
        'Die Idee wurde ausreichend ausgearbeitet, umgesetzt oder anderweitig abgeschlossen.'),
       (3, 'canceled', 'Verworfen', 'Die Idee wird nicht weiterverfolgt, bleibt aber zur Dokumentation erhalten.');

CREATE TABLE ideas
(
    id           integer PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    title        varchar(150) NOT NULL,
    content      text         NOT NULL,
    phase_id     integer      NOT NULL DEFAULT 1 REFERENCES idea_phases (id),
    state_id     integer      NOT NULL DEFAULT 1 REFERENCES idea_states (id),
    completed_at timestamptz
);
--endregion

--region Verwirklichung

--region Knowledge Level
CREATE TABLE knowledge_levels
(
    id           integer PRIMARY KEY,
    name         varchar(50) NOT NULL UNIQUE,
    display_name varchar(50) NOT NULL UNIQUE,
    description  text        NOT NULL
);
INSERT INTO knowledge_levels (id, name, display_name, description)
VALUES (0, 'none', 'Keine Kenntnisse', 'Kein relevantes Wissen vorhanden.'),
       (1, 'elementary', 'Elementar', 'Grundlegendes Allgemeinwissen.'),
       (2, 'basic', 'Grundlegend', 'Grundlegendes fachbezogenes Wissen.'),
       (3, 'sound', 'Fundiert', 'Kenntnisse von Fakten, Prinzipien, Verfahren und allgemeinen Begriffen.'),
       (4, 'advanced', 'Fortgeschritten', 'Breites theoretisches und praktisches Wissen.'),
       (5, 'comprehensive', 'Umfassend', 'Umfassendes, spezialisiertes Fachwissen und Bewusstsein für dessen Grenzen.'),
       (6, 'in_depth', 'Vertieft', 'Fortgeschrittenes Wissen und kritisches Verständnis von Theorien und Prinzipien.'),
       (7, 'highly_specialized', 'Hoch spezialisiert',
        'Hoch spezialisiertes Wissen und kritisches Bewusstsein für Wissensgrenzen und fachübergreifende Zusammenhänge.'),
       (8, 'research_frontier', 'Wissenschaftlich führend',
        'Wissen an den äußersten Grenzen eines Fachgebietes und an Schnittstellen zwischen Fachgebieten.');
--endregion

--region Metadaten des Dokumentes
CREATE TABLE document_completeness_levels
(
    id           integer PRIMARY KEY,
    name         varchar(50) NOT NULL UNIQUE,
    display_name varchar(50) NOT NULL UNIQUE
);
INSERT INTO document_completeness_levels (id, name, display_name)
VALUES (1, 'none', 'Nicht vorhanden'),
       (2, 'partial', 'Teilweise'),
       (3, 'substantial', 'Weitgehend'),
       (4, 'complete', 'Vollständig');

CREATE TABLE document_flashcard_statuses
(
    id           integer PRIMARY KEY,
    name         varchar(50) NOT NULL UNIQUE,
    display_name varchar(50) NOT NULL UNIQUE
);
INSERT INTO document_flashcard_statuses (id, name, display_name)
VALUES (1, 'pending', 'Ausstehend'),
       (2, 'partially_completed', 'Teilweise abgeschlossen'),
       (3, 'completed', 'Abgeschlossen');

CREATE TABLE document_verification_statuses
(
    id           integer PRIMARY KEY,
    name         varchar(50) NOT NULL UNIQUE,
    display_name varchar(50) NOT NULL UNIQUE
);
INSERT INTO document_verification_statuses (id, name, display_name)
VALUES (1, 'unverified', 'Nicht verifiziert'),
       (2, 'partially_verified', 'Teilweise verifiziert'),
       (3, 'verified', 'Verifiziert');

CREATE TABLE document_verification_levels
(
    id           integer PRIMARY KEY,
    name         varchar(50) NOT NULL UNIQUE,
    display_name varchar(50) NOT NULL UNIQUE
);
INSERT INTO document_verification_levels (id, name, display_name)
VALUES (1, 'self_reviewed', 'Selbst überprüft'),
       (2, 'cross_checked', 'Quellenabgleich'),
       (3, 'validated', 'Validiert');
--endregion

--region Knotenpunkte
CREATE TABLE knowledge_domains
(
    id    integer GENERATED BY DEFAULT AS IDENTITY PRIMARY KEY,
    name  varchar(50) NOT NULL UNIQUE,
    color varchar(7),
    icon_id INT,
    icon_color varchar(7)
);

CREATE TABLE knowledge_nodes
(
    entity_id                      integer PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    domain_id                      integer REFERENCES knowledge_domains (id),
    parent_id                      integer REFERENCES knowledge_nodes (entity_id) DEFERRABLE,
    knowledge_level_id             integer REFERENCES knowledge_levels (id),

    name                           varchar(150) NOT NULL,
    is_system_value                boolean      NOT NULL,
    last_reviewed_at               timestamptz  NOT NULL DEFAULT NOW(),

    pursuit_knowledge_level_id     integer REFERENCES knowledge_levels (id),
    pursuit_completeness_level_id  integer REFERENCES document_completeness_levels (id),
    pursuit_flashcard_status_id    integer REFERENCES document_flashcard_statuses (id),
    pursuit_verification_status_id integer REFERENCES document_verification_statuses (id),
    pursuit_verification_level_id  integer REFERENCES document_verification_levels (id),

    CHECK (entity_id <> parent_id),
    UNIQUE NULLS NOT DISTINCT (domain_id, parent_id, name)
);
CREATE INDEX idx_knowledge_nodes_domain_parent
    ON knowledge_nodes (domain_id, parent_id);
CREATE TABLE documents
(
    domain_node_id         integer PRIMARY KEY REFERENCES knowledge_nodes (entity_id) ON DELETE CASCADE,

    content                text NOT NULL DEFAULT '',
    completeness_level_id  integer REFERENCES document_completeness_levels (id),
    flashcard_status_id    integer REFERENCES document_flashcard_statuses (id),
    verification_status_id integer REFERENCES document_verification_statuses (id),
    verification_level_id  integer REFERENCES document_verification_levels (id)
);
CREATE TABLE document_versions
(
    domain_node_id    integer     NOT NULL REFERENCES documents (domain_node_id) ON DELETE CASCADE,
    version           integer     NOT NULL,
    content           text        NOT NULL,
    window_started_at timestamptz NOT NULL DEFAULT NOW(),
    captured_at       timestamptz NOT NULL DEFAULT NOW(),

    PRIMARY KEY (domain_node_id, version)
);
--endregion

--region Lernkarten
CREATE TABLE flashcard_retention_classes
(
    id                integer PRIMARY KEY,
    name              varchar(50)   NOT NULL UNIQUE,
    display_name      varchar(50)   NOT NULL UNIQUE,
    desired_retention numeric(4, 3) NOT NULL,

    CHECK (desired_retention BETWEEN 0 AND 1)
);
INSERT INTO flashcard_retention_classes (id, name, display_name, desired_retention)
VALUES (1, 'supplementary', 'Zusatzwissen', 0.800),
       (2, 'general', 'Allgemeinwissen', 0.850),
       (3, 'specialized', 'Fachwissen', 0.900),
       (4, 'fundamental', 'Kernwissen', 0.930),
       (5, 'essential', 'Unverzichtbares Wissen', 0.950);

CREATE TABLE flashcard_review_states
(
    id   integer PRIMARY KEY,
    name varchar(30) NOT NULL UNIQUE
);

INSERT INTO flashcard_review_states (id, name)
VALUES (1, 'new'),
       (2, 'learning'),
       (3, 'review'),
       (4, 'relearning');

CREATE TABLE flashcards
(
    entity_id          integer PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    domain_node_id     integer REFERENCES knowledge_nodes (entity_id),

    front              text    NOT NULL,
    back               text    NOT NULL,
    hint               text,
    explanation        text,

    review_state_id    integer NOT NULL DEFAULT 1 REFERENCES flashcard_review_states (id),
    retention_class_id integer NOT NULL REFERENCES flashcard_retention_classes (id),

    stability          real,
    difficulty         real,

    last_reviewed_at   timestamptz,
    due_at             timestamptz,

    CHECK (stability > 0),

    CHECK (difficulty BETWEEN 1 AND 10)
);
CREATE INDEX idx_flashcards_due_at
    ON flashcards (due_at);

CREATE TABLE flashcard_sessions
(
    id         integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    started_at timestamptz NOT NULL DEFAULT now(),
    ended_at   timestamptz
);

CREATE TABLE flashcard_reviews
(
    id                     integer GENERATED BY DEFAULT AS IDENTITY PRIMARY KEY,
    flashcard_id           integer     NOT NULL REFERENCES flashcards (entity_id) ON DELETE CASCADE,
    session_id             integer     REFERENCES flashcard_sessions (id) ON DELETE SET NULL,

    rating                 smallint    NOT NULL,
    stability              real        NOT NULL,
    difficulty             real        NOT NULL,
    review_state_before_id integer     NOT NULL REFERENCES flashcard_review_states (id),
    review_state_after_id  integer     NOT NULL REFERENCES flashcard_review_states (id),

    reviewed_at            timestamptz NOT NULL DEFAULT now(),
    duration_ms            integer     NOT NULL,
    next_due_at            timestamptz NOT NULL,

    CHECK (rating BETWEEN 1 AND 4),

    CHECK (stability > 0),

    CHECK (difficulty BETWEEN 1 AND 10),

    CHECK (duration_ms >= 0),

    CHECK (next_due_at > reviewed_at)
);
CREATE INDEX idx_flashcard_reviews_card_time
    ON flashcard_reviews (flashcard_id, reviewed_at DESC, id DESC);
CREATE INDEX idx_flashcard_reviews_session_time
    ON flashcard_reviews (session_id, reviewed_at DESC);
--endregion

--region Kurzzeitlernen
CREATE TABLE short_term_learning_sets
(
    id            integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    title         text        NOT NULL,
    bidirectional boolean     NOT NULL,
    created_at    timestamptz NOT NULL DEFAULT NOW()
);

CREATE TABLE short_term_learning_card_states
(
    id   integer PRIMARY KEY,
    name varchar(30) NOT NULL UNIQUE
);

INSERT INTO short_term_learning_card_states (id, name)
VALUES (1, 'new'),
       (2, 'learning'),
       (3, 'completed');

CREATE TABLE short_term_learning_card_ratings
(
    id               integer PRIMARY KEY,
    name             varchar(30) NOT NULL UNIQUE,
    display_name     text        NOT NULL,
    interval_minutes integer
);

INSERT INTO short_term_learning_card_ratings (id, name, display_name, interval_minutes)
VALUES (1, 'again', 'Nochmal', 1),
       (2, 'hard', 'Schwer', 4),
       (3, 'good', 'Gut', 10),
       (4, 'easy', 'Einfach', NULL);

CREATE TABLE short_term_learning_cards
(
    id                           integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    set_id                       integer NOT NULL REFERENCES short_term_learning_sets (id) ON DELETE CASCADE,
    front                        text    NOT NULL,
    hint                         text,
    back                         text    NOT NULL,
    front_to_back_state_id       integer NOT NULL DEFAULT 1 REFERENCES short_term_learning_card_states (id),
    back_to_front_state_id       integer REFERENCES short_term_learning_card_states (id),
    front_to_back_last_rating_id integer REFERENCES short_term_learning_card_ratings (id),
    front_to_back_due_at         timestamptz,
    back_to_front_last_rating_id integer REFERENCES short_term_learning_card_ratings (id),
    back_to_front_due_at         timestamptz
);

CREATE INDEX idx_short_term_learning_cards_set_id
    ON short_term_learning_cards (set_id, id);
--endregion Kurzzeitlernen

--endregion Verwirklichung

--region Systemaufgaben

--region Metadaten der Systemtaufgaben
CREATE TABLE systemtask_states
(
    id           integer PRIMARY KEY,
    name         varchar(50) NOT NULL UNIQUE,
    display_name varchar(50)
);
INSERT INTO systemtask_states (id, name, display_name)
VALUES (1, 'open', 'Offen'),
       (2, 'in_progress', 'In Bearbeitung'),
       (3, 'completed', 'Abgeschlossen'),
       (4, 'cancelled', 'Abgebrochen'),
       (5, 'expired', 'Abgelaufen');

--endregion

CREATE TABLE system_routine_types
(
    key  text PRIMARY KEY,
    name varchar(150) NOT NULL
);

INSERT INTO system_routine_types (key, name)
VALUES ('rss', 'RSS-Feeds lesen'),
       ('ideas', 'Gedanken prüfen'),
       ('learning', 'Mit Lernkarten lernen'),
       ('media', 'Filme und Serien schauen'),
       ('workout', 'Workout');

CREATE TABLE routines
(
    id                         integer GENERATED BY DEFAULT AS IDENTITY PRIMARY KEY,
    name                       varchar(150)   NOT NULL,
    recurrence_rule            text,
    flexible_period            text,
    occurrences_per_period     INT,
    expiration_policy          text           NOT NULL DEFAULT 'Never',
    start_at                   timestamp      NOT NULL,
    end_on                     date,
    max_occurrences            integer CHECK (max_occurrences > 0),
    estimated_duration_minutes integer CHECK (estimated_duration_minutes > 0),
    is_active                  boolean        NOT NULL DEFAULT true,
    system_routine_type_key    text REFERENCES system_routine_types (key),
    entity_id                  integer UNIQUE NOT NULL REFERENCES entities (id) ON DELETE CASCADE,
    CHECK (end_on IS NULL OR end_on >= start_at:: date
) ,
    CHECK (expiration_policy IN ('OnNextOccurrence', 'OnWindowEnd', 'Never')),
    CHECK ((recurrence_rule IS NOT NULL AND flexible_period IS NULL AND occurrences_per_period IS NULL)
        OR (recurrence_rule IS NULL AND flexible_period IS NOT NULL
            AND flexible_period IN ('Daily', 'Weekly', 'Monthly')
            AND occurrences_per_period IS NOT NULL AND occurrences_per_period > 0
            AND estimated_duration_minutes IS NOT NULL AND max_occurrences IS NULL))
);

CREATE UNIQUE INDEX idx_routines_single_system_type
    ON routines (system_routine_type_key) WHERE system_routine_type_key <> 'workout';

CREATE TABLE routine_executions
(
    id                  integer GENERATED BY DEFAULT AS IDENTITY PRIMARY KEY,
    routine_id          integer     NOT NULL REFERENCES routines (id) ON DELETE CASCADE,
    scheduled_at        timestamptz,
    window_start        timestamptz NOT NULL,
    window_end          timestamptz NOT NULL,
    slot                INT         NOT NULL,
    has_next_occurrence boolean     NOT NULL,
    UNIQUE (routine_id, window_start, slot),
    CHECK (window_start < window_end),
    CHECK (slot >= 0 AND (slot > 0 OR scheduled_at IS NOT NULL)),
    CHECK (scheduled_at IS NULL OR (scheduled_at >= window_start AND scheduled_at < window_end))
);

CREATE TABLE systemtasks
(
    entity_id                integer PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    domain_node_id           integer REFERENCES knowledge_nodes (entity_id),
    routine_execution_id     integer UNIQUE REFERENCES routine_executions (id),
    name                     varchar(150) NOT NULL,
    description              text,
    motivation               text,
    desired_outcome          text,

    state_id                 integer      NOT NULL REFERENCES systemtask_states (id),

    estimated_effort_minutes integer,

    due_at                   timestamptz,

    CHECK (estimated_effort_minutes > 0)
);
CREATE INDEX idx_systemtasks_domain_node
    ON systemtasks (domain_node_id);

DELETE
FROM context_entities assignment USING systemtasks task
WHERE assignment.entity_id = task.entity_id AND task.domain_node_id IS NOT NULL;

--region Kalender
CREATE TABLE calendar_entries
(
    entity_id     integer PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    systemtask_id integer REFERENCES systemtasks (entity_id),

    name          varchar(150) NOT NULL,
    note          text,

    start_at      timestamptz  NOT NULL,
    end_at        timestamptz,
    is_locked     boolean      NOT NULL,
    CHECK (end_at IS NULL OR end_at > start_at)
);
--endregion

--region Sessions der Systemaufgaben
CREATE TABLE systemtask_session_presets
(
    id                       integer GENERATED BY DEFAULT AS IDENTITY PRIMARY KEY,
    name                     varchar(100) NOT NULL UNIQUE,
    planned_duration_minutes integer      NOT NULL,

    CHECK (planned_duration_minutes > 0)
);
INSERT INTO systemtask_session_presets (name, planned_duration_minutes)
VALUES ('Kurzfokus', 15),
       ('Pomodoro', 25),
       ('Standard', 45),
       ('Fokus', 60),
       ('Deep Work', 90),
       ('Intensivarbeit', 120);

CREATE TABLE systemtask_session_states
(
    id           integer PRIMARY KEY,
    name         varchar(50) NOT NULL UNIQUE,
    display_name varchar(50) NOT NULL UNIQUE
);
INSERT INTO systemtask_session_states (id, name, display_name)
VALUES (1, 'in_progress', 'In Bearbeitung'),
       (2, 'paused', 'Pausiert'),
       (3, 'completed', 'Abgeschlossen'),
       (4, 'cancelled', 'Abgebrochen');

CREATE TABLE systemtask_sessions
(
    id                       integer GENERATED BY DEFAULT AS IDENTITY PRIMARY KEY,
    systemtask_id            integer     NOT NULL REFERENCES systemtasks (entity_id) ON DELETE CASCADE,
    calendar_entry_id        integer     REFERENCES calendar_entries (entity_id) ON DELETE SET NULL,

    note                     text,
    state_id                 integer     NOT NULL REFERENCES systemtask_session_states (id),

    planned_duration_minutes integer,
    started_at               timestamptz NOT NULL DEFAULT NOW(),
    ended_at                 timestamptz,

    CHECK (planned_duration_minutes IS NULL OR planned_duration_minutes > 0),
    CHECK (ended_at IS NULL OR ended_at > started_at)
);
CREATE TABLE systemtask_session_segments
(
    id         integer GENERATED BY DEFAULT AS IDENTITY PRIMARY KEY,
    session_id integer     NOT NULL REFERENCES systemtask_sessions (id) ON DELETE CASCADE,

    started_at timestamptz NOT NULL DEFAULT NOW(),
    ended_at   timestamptz,

    CHECK (ended_at IS NULL OR ended_at > started_at)
);
CREATE UNIQUE INDEX unique_active_session_segment
    ON systemtask_session_segments (session_id) WHERE ended_at IS NULL;
--endregion Sessions

--endregion Systemaufgaben

--region RSS
CREATE TABLE rss_feeds
(
    id              integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    url             text        NOT NULL UNIQUE,
    title           text        NOT NULL,
    title_is_custom boolean     NOT NULL DEFAULT FALSE,
    favicon         bytea,
    last_fetched_at timestamptz,
    enabled         boolean     NOT NULL DEFAULT TRUE,
    is_hidden       boolean     NOT NULL DEFAULT FALSE,
    created_at      timestamptz NOT NULL DEFAULT NOW()
);

CREATE TABLE rss_entries
(
    id            integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    feed_id       integer     NOT NULL REFERENCES rss_feeds (id),
    external_id   text        NOT NULL,
    title         text        NOT NULL,
    url           text,
    summary       text,
    published_at  timestamptz,
    is_read       boolean     NOT NULL DEFAULT FALSE,
    is_bookmarked boolean     NOT NULL DEFAULT FALSE,
    created_at    timestamptz NOT NULL DEFAULT NOW(),

    UNIQUE (feed_id, external_id)
);
CREATE INDEX idx_rss_entries_feed_published
    ON rss_entries (feed_id, published_at DESC);
--endregion RSS

--region Media assets
CREATE TABLE media_albums
(
    id         INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name       varchar(200) NOT NULL,
    is_system  boolean NOT NULL DEFAULT FALSE,
    system_key text UNIQUE,
    CONSTRAINT media_albums_system_key_check CHECK (is_system = (system_key IS NOT NULL))
);

INSERT INTO media_albums (name, is_system, system_key)
VALUES ('Icons', TRUE, 'icons'), ('Produktbilder', TRUE, 'products'),
       ('Fitnessübungen', TRUE, 'fitness_exercises');

CREATE TABLE media_assets
(
    id          INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    media_type  text NOT NULL CONSTRAINT media_assets_media_type_check
        CHECK (media_type IN ('image', 'video')),
    album_id    INT REFERENCES media_albums (id) ON DELETE SET NULL,
    filename    text NOT NULL,
    mime_type   text NOT NULL,
    title       text,
    source_url  text,
    size_bytes  bigint NOT NULL CHECK (size_bytes > 0),
    width       INT NOT NULL CHECK (width > 0),
    height      INT NOT NULL CHECK (height > 0),
    duration_ms bigint CHECK (duration_ms > 0),
    captured_at timestamp,
    added_at    timestamptz NOT NULL DEFAULT NOW(),
    is_favorite boolean NOT NULL DEFAULT FALSE,
    thumbnail   bytea
);
CREATE INDEX idx_media_assets_album_id ON media_assets (album_id, id DESC);
CREATE INDEX idx_media_assets_favorites ON media_assets (id DESC) WHERE is_favorite;

CREATE TABLE artworks
(
    media_asset_id     INT PRIMARY KEY REFERENCES media_assets (id) ON DELETE CASCADE,
    person_id          INT REFERENCES persons (entity_id) ON DELETE SET NULL,
    title              text NOT NULL CHECK (btrim(title) <> ''),
    description        text,
    creation_date_text text,
    location           text,
    collection         text,
    artwork_type       text,
    medium             text,
    image_rights       text
);
CREATE INDEX idx_artworks_person_id ON artworks (person_id) WHERE person_id IS NOT NULL;

ALTER TABLE contexts ADD CONSTRAINT contexts_icon_id_fkey
    FOREIGN KEY (icon_id) REFERENCES media_assets (id) ON DELETE RESTRICT;
CREATE INDEX idx_contexts_icon_id ON contexts (icon_id) WHERE icon_id IS NOT NULL;
ALTER TABLE knowledge_domains ADD CONSTRAINT knowledge_domains_icon_id_fkey
    FOREIGN KEY (icon_id) REFERENCES media_assets (id) ON DELETE RESTRICT;
CREATE INDEX idx_knowledge_domains_icon_id ON knowledge_domains (icon_id) WHERE icon_id IS NOT NULL;
--endregion Media assets

--region Produktverwaltung
CREATE TABLE product_categories
(
    id        INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    parent_id INT REFERENCES product_categories (id) ON DELETE RESTRICT,
    name      text NOT NULL,
    CONSTRAINT product_categories_parent_not_self CHECK (parent_id <> id)
);
CREATE INDEX idx_product_categories_parent_id ON product_categories (parent_id) WHERE parent_id IS NOT NULL;

CREATE TABLE products
(
    id            INT PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    category_id   INT REFERENCES product_categories (id) ON DELETE RESTRICT,
    name          text NOT NULL,
    image_id      INT REFERENCES media_assets (id) ON DELETE SET NULL,
    rating        INT CHECK (rating BETWEEN 1 AND 5),
    rating_reason text
);
CREATE INDEX idx_products_category_id ON products (category_id) WHERE category_id IS NOT NULL;
CREATE INDEX idx_products_image_id ON products (image_id) WHERE image_id IS NOT NULL;

CREATE TABLE product_sources
(
    id         INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    product_id INT NOT NULL REFERENCES products (id) ON DELETE CASCADE,
    name       text,
    url        text,
    price      numeric,
    CHECK (NULLIF(btrim(name), '') IS NOT NULL OR NULLIF(btrim(url), '') IS NOT NULL)
);
CREATE INDEX idx_product_sources_product_id ON product_sources (product_id);

CREATE TABLE shopping_list_items
(
    id            INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    product_id    INT REFERENCES products (id) ON DELETE RESTRICT,
    bls_food_id   INT,
    status        INT NOT NULL DEFAULT 0 CHECK (status IN (0, 1, 2)),
    quantity      INT,
    quantity_unit text,
    CONSTRAINT shopping_list_items_reference_check CHECK (num_nonnulls(product_id, bls_food_id) = 1),
    CONSTRAINT shopping_list_items_quantity_check CHECK (
        (quantity IS NULL AND quantity_unit IS NULL)
        OR (quantity IS NOT NULL AND quantity > 0 AND quantity_unit IS NOT NULL
            AND quantity_unit IN ('piece', 'g', 'ml'))
    )
);
CREATE INDEX idx_shopping_list_items_product_id ON shopping_list_items (product_id);
CREATE INDEX idx_shopping_list_items_active ON shopping_list_items (id DESC) WHERE status = 0;
CREATE UNIQUE INDEX idx_shopping_list_items_active_product ON shopping_list_items (product_id) WHERE status = 0;
CREATE UNIQUE INDEX idx_shopping_list_items_active_bls_food ON shopping_list_items (bls_food_id) WHERE status = 0;

CREATE TABLE purchase_decisions
(
    id          INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name        text NOT NULL,
    description text,
    budget      numeric(12, 2) CONSTRAINT purchase_decisions_budget_check CHECK (budget >= 0),
    status      INT NOT NULL DEFAULT 0 CHECK (status IN (0, 1, 2))
);

CREATE TABLE purchase_decision_products
(
    purchase_decision_id INT NOT NULL REFERENCES purchase_decisions (id) ON DELETE CASCADE,
    product_id           INT NOT NULL REFERENCES products (id) ON DELETE CASCADE,
    note                 text,
    PRIMARY KEY (purchase_decision_id, product_id)
);
CREATE INDEX idx_purchase_decision_products_product_id ON purchase_decision_products (product_id);
--endregion Produktverwaltung

--region Bundeslebensmittelschlüssel 4.0 (Max Rubner-Institut, 2025)
CREATE TABLE bls_foods
(
    id       INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    bls_code text NOT NULL UNIQUE,
    name_de  text NOT NULL,
    name_en  text NOT NULL,
    note     text
);

ALTER TABLE shopping_list_items
    ADD CONSTRAINT shopping_list_items_bls_food_id_fkey
        FOREIGN KEY (bls_food_id) REFERENCES bls_foods (id) ON DELETE RESTRICT;

CREATE TABLE bls_nutrients
(
    id                  INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    code                text NOT NULL UNIQUE,
    name_de             text NOT NULL,
    name_en             text NOT NULL,
    unit                text NOT NULL,
    sort_order          INT NOT NULL CHECK (sort_order > 0),
    formula             text,
    formula_application text
);

CREATE TABLE bls_nutrient_groups
(
    id      INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name_de text NOT NULL UNIQUE,
    name_en text NOT NULL
);

CREATE TABLE bls_nutrient_group_memberships
(
    nutrient_id       INT NOT NULL REFERENCES bls_nutrients (id) ON DELETE CASCADE,
    nutrient_group_id INT NOT NULL REFERENCES bls_nutrient_groups (id) ON DELETE CASCADE,
    PRIMARY KEY (nutrient_id, nutrient_group_id)
);

CREATE TABLE bls_food_nutrients
(
    food_id          INT NOT NULL REFERENCES bls_foods (id) ON DELETE CASCADE,
    nutrient_id      INT NOT NULL REFERENCES bls_nutrients (id) ON DELETE CASCADE,
    amount_per_100_g double precision,
    value_marker     text CHECK (value_marker IN ('-', 'TR', '<LOD', '<LOQ', '<LOD or <LOQ')),
    provenance       text,
    reference        text,
    PRIMARY KEY (food_id, nutrient_id),
    CHECK (amount_per_100_g IS NULL OR value_marker IS NULL)
);
CREATE INDEX idx_bls_food_nutrients_nutrient_amount
    ON bls_food_nutrients (nutrient_id, amount_per_100_g);

COMMENT ON TABLE bls_foods IS 'Bundeslebensmittelschlüssel (BLS), Version 4.0. Max Rubner-Institut, Karlsruhe, 2025.';
COMMENT ON COLUMN bls_food_nutrients.amount_per_100_g IS 'Menge pro 100 g essbarer Anteil. Die Einheit steht in bls_nutrients.unit.';
--endregion Bundeslebensmittelschlüssel

--region Rezeptverwaltung
CREATE TABLE recipes
(
    id             INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name           text NOT NULL CHECK (btrim(name) <> ''),
    media_asset_id INT REFERENCES media_assets (id) ON DELETE SET NULL,
    servings       INT NOT NULL CHECK (servings >= 1)
);
CREATE INDEX idx_recipes_media_asset_id ON recipes (media_asset_id) WHERE media_asset_id IS NOT NULL;

CREATE TABLE recipe_ingredients
(
    id          INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    recipe_id   INT NOT NULL REFERENCES recipes (id) ON DELETE CASCADE,
    bls_food_id INT NOT NULL REFERENCES bls_foods (id) ON DELETE RESTRICT,
    weight_g    double precision NOT NULL CHECK (weight_g > 0 AND weight_g < 'Infinity'::double precision)
);
CREATE INDEX idx_recipe_ingredients_recipe_id ON recipe_ingredients (recipe_id, id);
CREATE INDEX idx_recipe_ingredients_bls_food_id ON recipe_ingredients (bls_food_id);
--endregion Rezeptverwaltung

--region Media
CREATE TABLE media_types
(
    id   integer PRIMARY KEY,
    name varchar(50) NOT NULL UNIQUE
);
INSERT INTO media_types (id, name)
VALUES (1, 'movie'),
       (2, 'tv');

CREATE TABLE media_watch_statuses
(
    id   integer PRIMARY KEY,
    name varchar(50) NOT NULL UNIQUE
);
INSERT INTO media_watch_statuses (id, name)
VALUES (1, 'planned'),
       (2, 'watching'),
       (3, 'completed'),
       (4, 'paused'),
       (5, 'dropped');

CREATE TABLE media_ratings
(
    id           integer PRIMARY KEY,
    name         varchar(50) NOT NULL UNIQUE,
    display_name varchar(50) NOT NULL UNIQUE
);
INSERT INTO media_ratings (id, name, display_name)
VALUES (1, 'disappointing', 'Enttäuschend'),
       (2, 'average', 'Durchschnittlich'),
       (3, 'worth_watching', 'Sehenswert'),
       (4, 'outstanding', 'Herausragend');

CREATE TABLE media
(
    entity_id                 integer PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    tmdb_id                   integer     NOT NULL CHECK (tmdb_id > 0),
    media_type_id             integer     NOT NULL REFERENCES media_types (id),
    title                     text,
    original_title            text,
    original_language         text,
    production_countries      text[] NOT NULL DEFAULT '{}',
    production_companies      text[] NOT NULL DEFAULT '{}',
    networks                  text[] NOT NULL DEFAULT '{}',
    description               text,
    poster_path               text,
    backdrop_path             text,
    trailer_url               text,
    additional_backdrop_paths text[] NOT NULL DEFAULT '{}'
        CHECK (cardinality(additional_backdrop_paths) <= 4),
    release_date              date,
    runtime_minutes           integer CHECK (runtime_minutes > 0),
    production_status         text,
    tmdb_vote_average         double precision CHECK (tmdb_vote_average BETWEEN 0 AND 10),
    tmdb_vote_count           integer CHECK (tmdb_vote_count >= 0),
    personal_rating           integer REFERENCES media_ratings (id),
    personal_notes            text,
    watch_status_id           integer     NOT NULL DEFAULT 1 REFERENCES media_watch_statuses (id),
    watch_count               integer     NOT NULL DEFAULT 0 CHECK (watch_count >= 0),
    completed_at              timestamptz,
    last_synced_at            timestamptz NOT NULL DEFAULT NOW(),

    UNIQUE (tmdb_id, media_type_id),
    CHECK (runtime_minutes IS NULL OR media_type_id = 1),
    CHECK ((watch_status_id = 3) = (completed_at IS NOT NULL))
);

CREATE TABLE media_seasons
(
    id            integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    media_id      integer NOT NULL REFERENCES media (entity_id) ON DELETE CASCADE,
    tmdb_id       integer NOT NULL UNIQUE CHECK (tmdb_id > 0),
    season_number integer NOT NULL CHECK (season_number >= 0),
    title         text,
    description   text,
    poster_path   text,
    release_date  date
);
CREATE INDEX idx_media_seasons_media_number ON media_seasons (media_id, season_number);

CREATE TABLE media_episodes
(
    id              integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    season_id       integer NOT NULL REFERENCES media_seasons (id) ON DELETE CASCADE,
    tmdb_id         integer NOT NULL UNIQUE CHECK (tmdb_id > 0),
    episode_number  integer NOT NULL CHECK (episode_number >= 0),
    title           text,
    description     text,
    still_path      text,
    runtime_minutes integer CHECK (runtime_minutes > 0),
    release_date    date,
    is_watched      boolean NOT NULL DEFAULT FALSE,
    watched_at      timestamptz,

    CONSTRAINT media_episodes_watched_at_check CHECK (is_watched = (watched_at IS NOT NULL))
);
CREATE INDEX idx_media_episodes_season_number ON media_episodes (season_id, episode_number);

CREATE TABLE media_genres
(
    id   integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name text NOT NULL UNIQUE
);

CREATE TABLE media_genre_assignments
(
    media_id integer NOT NULL REFERENCES media (entity_id) ON DELETE CASCADE,
    genre_id integer NOT NULL REFERENCES media_genres (id),

    PRIMARY KEY (media_id, genre_id)
);
CREATE INDEX idx_media_genre_assignments_genre_id ON media_genre_assignments (genre_id);

CREATE TABLE media_keywords
(
    id   integer PRIMARY KEY CHECK (id > 0),
    name text NOT NULL
);

CREATE TABLE media_keyword_assignments
(
    media_id   integer NOT NULL REFERENCES media (entity_id) ON DELETE CASCADE,
    keyword_id integer NOT NULL REFERENCES media_keywords (id),

    PRIMARY KEY (media_id, keyword_id)
);
CREATE INDEX idx_media_keyword_assignments_keyword_id ON media_keyword_assignments (keyword_id);
--endregion Media

--region Musik
CREATE TABLE music_ratings
(
    id   integer PRIMARY KEY,
    name text NOT NULL UNIQUE
);
INSERT INTO music_ratings (id, name)
VALUES (1, 'Durchschnittlich'),
       (2, 'Hörenswert'),
       (3, 'Herausragend');

CREATE TABLE music_genres
(
    id        integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name      text    NOT NULL,
    parent_id integer REFERENCES music_genres (id),
    is_parent boolean NOT NULL DEFAULT FALSE,

    CHECK (id <> parent_id)
);
CREATE INDEX idx_music_genres_parent_id ON music_genres (parent_id);

INSERT INTO music_genres (name, is_parent)
VALUES ('Folk', FALSE),
       ('Soundtrack', FALSE),
       ('Jazz', FALSE),
       ('Latin', FALSE),
       ('Contemporary R&B', FALSE),
       ('Soul', FALSE),
       ('Funk', FALSE),
       ('Disco', FALSE),
       ('Classical', FALSE),
       ('Electronic', TRUE),
       ('Hip Hop', TRUE),
       ('Pop', TRUE),
       ('Rock', TRUE);

CREATE TABLE music_channels
(
    id          integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    youtube_url text NOT NULL UNIQUE,
    name        text
);

CREATE TABLE music_languages
(
    id           integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    code         text NOT NULL UNIQUE,
    display_name text NOT NULL
);
INSERT INTO music_languages (code, display_name)
VALUES ('OTHER', 'Andere Sprache'),
       ('AR', 'Arabisch'),
       ('ZH', 'Chinesisch'),
       ('DE', 'Deutsch'),
       ('EN', 'Englisch'),
       ('FR', 'Französisch'),
       ('JA', 'Japanisch'),
       ('KO', 'Koreanisch'),
       ('MUL', 'Mehrsprachig'),
       ('FA', 'Persisch'),
       ('RU', 'Russisch'),
       ('ES', 'Spanisch'),
       ('TR', 'Türkisch');

CREATE TABLE track_variants
(
    id   integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name text NOT NULL UNIQUE
);
INSERT INTO track_variants (name)
VALUES ('Remix'),
       ('Verlangsamt'),
       ('Beschleunigt'),
       ('Nightcore'),
       ('Orchesterversion'),
       ('Instrumentalversion'),
       ('Cover'),
       ('Live'),
       ('Langfassung'),
       ('Remastered'),
       ('Mashup');

CREATE TABLE genre_classification_ratings
(
    id   INT PRIMARY KEY,
    name text NOT NULL UNIQUE
);
INSERT INTO genre_classification_ratings (id, name)
VALUES (0, 'Nicht klassifiziert'),
       (1, 'Unsicher'),
       (2, 'Teilweise sicher'),
       (3, 'Sicher');

CREATE TABLE tracks
(
    entity_id                      integer PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    title                          text    NOT NULL,
    rating_id                      integer REFERENCES music_ratings (id),
    language_id                    integer REFERENCES music_languages (id),
    youtube_id                     text    NOT NULL UNIQUE,
    file_path                      text    NOT NULL,
    duration                       integer NOT NULL CHECK (duration > 0), -- Whole seconds.
    metadata                       jsonb   NOT NULL DEFAULT '{}'::jsonb,
    channel_id                     integer REFERENCES music_channels (id),
    view_count                     bigint CHECK (view_count >= 0),
    like_count                     bigint CHECK (like_count >= 0),
    thumbnail                      bytea,
    variant_id                     integer REFERENCES track_variants (id),
    parent_track_id                integer REFERENCES tracks (entity_id) ON DELETE SET NULL,
    genre_classification_rating_id INT     NOT NULL DEFAULT 0 REFERENCES genre_classification_ratings (id),
    find_similar_tracks            BOOLEAN NOT NULL DEFAULT FALSE,
    find_original_version          BOOLEAN NOT NULL DEFAULT FALSE,
    explore_youtube_channel        BOOLEAN NOT NULL DEFAULT FALSE,

    CHECK (parent_track_id IS NULL OR variant_id IS NOT NULL),
    CHECK (entity_id <> parent_track_id)
);
CREATE INDEX idx_tracks_parent_track_id ON tracks (parent_track_id);

CREATE TABLE track_genre_assignments
(
    track_id integer NOT NULL REFERENCES tracks (entity_id) ON DELETE CASCADE,
    genre_id integer NOT NULL REFERENCES music_genres (id),

    PRIMARY KEY (track_id, genre_id)
);
CREATE INDEX idx_track_genre_assignments_genre_id ON track_genre_assignments (genre_id);

CREATE TABLE playback_sessions
(
    id           integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    track_id     integer     NOT NULL REFERENCES tracks (entity_id) ON DELETE CASCADE,
    started_at   timestamptz NOT NULL,
    ended_at     timestamptz,
    is_completed boolean     NOT NULL DEFAULT false,

    CHECK (NOT is_completed OR ended_at IS NOT NULL),
    CHECK (ended_at >= started_at)
);
CREATE INDEX idx_playback_sessions_track_id ON playback_sessions (track_id);

CREATE TABLE playback_segments
(
    id                integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    session_id        integer     NOT NULL REFERENCES playback_sessions (id) ON DELETE CASCADE,
    started_at        timestamptz NOT NULL,
    ended_at          timestamptz,
    last_synced_at    timestamptz NOT NULL,
    start_position_ms bigint      NOT NULL CHECK (start_position_ms >= 0),
    end_position_ms   bigint      NOT NULL CHECK (end_position_ms >= start_position_ms),

    CHECK (last_synced_at >= started_at),
    CHECK (ended_at = last_synced_at)
);
CREATE INDEX idx_playback_segments_session_id ON playback_segments (session_id);
CREATE UNIQUE INDEX unique_open_playback_segment
    ON playback_segments (session_id) WHERE ended_at IS NULL;
--endregion Musik

--region Tanz
CREATE TABLE dance_genres
(
    id   INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    code text NOT NULL UNIQUE,
    name text NOT NULL
);

INSERT INTO dance_genres (code, name)
VALUES ('gBR', 'Breaking'),
       ('gPO', 'Popping'),
       ('gLO', 'Locking'),
       ('gMH', 'Middle Hip-Hop'),
       ('gLH', 'LA-Style Hip-Hop'),
       ('gHO', 'House'),
       ('gWA', 'Waacking'),
       ('gKR', 'Krump'),
       ('gJS', 'Street Jazz'),
       ('gJB', 'Ballet Jazz');

CREATE TABLE dance_types
(
    id   INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    code text NOT NULL UNIQUE,
    name text NOT NULL
);

INSERT INTO dance_types (code, name)
VALUES ('sBM', 'Basic'),
       ('sFM', 'Advanced');

CREATE TABLE dance_mastery_levels
(
    id          INT PRIMARY KEY,
    name        text NOT NULL UNIQUE,
    description text NOT NULL
);

INSERT INTO dance_mastery_levels (id, name, description)
VALUES (0, 'Ungeübt', 'Bewegung noch nicht erlernt.'),
       (1, 'Nachahmend', 'Ausführung mithilfe einer visuellen Vorlage.'),
       (2, 'Selbstständig', 'Ausführung ohne Vorlage, aber noch unsicher.'),
       (3, 'Sicher', 'Kontrollierte, präzise und rhythmische Ausführung.'),
       (4, 'Routiniert', 'Flüssige, weitgehend automatisierte Ausführung.'),
       (5, 'Intuitiv', 'Freie Variation, Anpassung und Kombination mit anderen Bewegungen.');

CREATE TABLE dances
(
    entity_id         INT     PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    genre_id          INT     NOT NULL REFERENCES dance_genres (id),
    dance_type_id     INT     NOT NULL REFERENCES dance_types (id),
    name              text    NOT NULL,
    choreography_code text    NOT NULL,
    is_favorite       BOOLEAN NOT NULL DEFAULT FALSE,
    current_level_id  INT     REFERENCES dance_mastery_levels (id),
    target_level_id   INT     REFERENCES dance_mastery_levels (id),
    notes             text,
    thumbnail_path    text,
    UNIQUE (genre_id, dance_type_id, choreography_code)
);

WITH catalog_seed (genre_code, choreography_code, name) AS (
     VALUES ('gBR', 'ch01', 'indian step'),
             ('gBR', 'ch02', 'twist'),
             ('gBR', 'ch03', 'two step'),
             ('gBR', 'ch04', 'roll two step'),
             ('gBR', 'ch05', 'up rock'),
             ('gBR', 'ch06', 'battle rock'),
             ('gBR', 'ch07', '6 step'),
             ('gBR', 'ch08', '3 step'),
             ('gBR', 'ch09', 'cc'),
             ('gBR', 'ch10', 'back cc'),
             ('gPO', 'ch01', 'fresno'),
             ('gPO', 'ch02', 'walk out'),
             ('gPO', 'ch03', 'loft'),
             ('gPO', 'ch04', 'hand wave'),
             ('gPO', 'ch05', 'body wave'),
             ('gPO', 'ch06', 'neck-o-flex'),
             ('gPO', 'ch07', 'flex'),
             ('gPO', 'ch08', 'walk'),
             ('gPO', 'ch09', 'old man'),
             ('gPO', 'ch10', 'roll'),
             ('gLO', 'ch01', 'lock'),
             ('gLO', 'ch02', 'twirl'),
             ('gLO', 'ch03', 'point'),
             ('gLO', 'ch04', 'crap'),
             ('gLO', 'ch05', 'pacing'),
             ('gLO', 'ch06', 'stop and go'),
             ('gLO', 'ch07', 'rock steady'),
             ('gLO', 'ch08', 'skeeter rabbit'),
             ('gLO', 'ch09', 'scooby doo'),
             ('gLO', 'ch10', 'cross hand'),
             ('gMH', 'ch01', 'roger rabbit'),
             ('gMH', 'ch02', 'rock the board'),
             ('gMH', 'ch03', 'charleston'),
             ('gMH', 'ch04', 'club'),
             ('gMH', 'ch05', 'brooklyn'),
             ('gMH', 'ch06', 'slide'),
             ('gMH', 'ch07', 'box'),
             ('gMH', 'ch08', 'broolklyn bounce'),
             ('gMH', 'ch09', 'running man'),
             ('gMH', 'ch10', 'popcorn'),
             ('gLH', 'ch01', 'slide'),
             ('gLH', 'ch02', 'paddbre'),
             ('gLH', 'ch03', 'ball change'),
             ('gLH', 'ch04', 'shamrock'),
             ('gLH', 'ch05', 'babysitter'),
             ('gLH', 'ch06', 'break down'),
             ('gLH', 'ch07', 'roger rabbit'),
             ('gLH', 'ch08', 'club'),
             ('gLH', 'ch09', 'box'),
             ('gLH', 'ch10', 'walk'),
             ('gHO', 'ch01', 'loose legs'),
             ('gHO', 'ch02', 'paddbre'),
             ('gHO', 'ch03', 'side kick'),
             ('gHO', 'ch04', 'swirl'),
             ('gHO', 'ch05', 'train'),
             ('gHO', 'ch06', 'farmer'),
             ('gHO', 'ch07', 'chase'),
             ('gHO', 'ch08', 'shuffle'),
             ('gHO', 'ch09', 'heel step'),
             ('gHO', 'ch10', 'back skip'),
             ('gWA', 'ch01', 'twirl'),
             ('gWA', 'ch02', 'open'),
             ('gWA', 'ch03', 'pose'),
             ('gWA', 'ch04', 'walk'),
             ('gWA', 'ch05', 'shake'),
             ('gWA', 'ch06', 'four corner'),
             ('gWA', 'ch07', 'swap'),
             ('gWA', 'ch08', 'punk'),
             ('gWA', 'ch09', 'grab'),
             ('gWA', 'ch10', 'turn'),
             ('gKR', 'ch01', 'stomp'),
             ('gKR', 'ch02', 'chest pops'),
             ('gKR', 'ch03', 'arm swing'),
             ('gKR', 'ch04', 'jabs'),
             ('gKR', 'ch05', 'bang outs'),
             ('gKR', 'ch06', 'kick back'),
             ('gKR', 'ch07', 'buck hop'),
             ('gKR', 'ch08', 'whip'),
             ('gKR', 'ch09', 'Tick'),
             ('gKR', 'ch10', 'focus'),
             ('gJS', 'ch01', 'positions des bras'),
             ('gJS', 'ch02', 'positions des pieds'),
             ('gJS', 'ch03', 'plie'),
             ('gJS', 'ch04', 'jump'),
             ('gJS', 'ch05', 'tendu'),
             ('gJS', 'ch06', 'chaines'),
             ('gJS', 'ch07', 'passe balance'),
             ('gJS', 'ch08', 'paddbre'),
             ('gJS', 'ch09', 'chasse'),
             ('gJS', 'ch10', 'contraction'),
             ('gJB', 'ch01', 'chaines'),
             ('gJB', 'ch02', 'pique'),
             ('gJB', 'ch03', 'Fouette'),
             ('gJB', 'ch04', 'paddbre'),
             ('gJB', 'ch05', 'pas de chat'),
             ('gJB', 'ch06', 'grand pas de chat'),
             ('gJB', 'ch07', 'grand jete'),
             ('gJB', 'ch08', 'passe'),
             ('gJB', 'ch09', 'entrelace'),
             ('gJB', 'ch10', 'airplane')
), dance_seed AS (
    SELECT nextval(pg_get_serial_sequence('entities', 'id'))::INT AS entity_id,
           genre.id AS genre_id, dance_type.id AS dance_type_id, seed.name, seed.choreography_code
    FROM catalog_seed seed
    JOIN dance_genres genre ON genre.code = seed.genre_code
    CROSS JOIN dance_types dance_type
    WHERE dance_type.code = 'sBM'
), new_entities AS (
    INSERT INTO entities (id, type_id) OVERRIDING SYSTEM VALUE
    SELECT dance_seed.entity_id, entity_types.id
    FROM dance_seed CROSS JOIN entity_types
    WHERE entity_types.name = 'dance'
    RETURNING id
)
INSERT INTO dances (entity_id, genre_id, dance_type_id, name, choreography_code)
SELECT seed.entity_id, seed.genre_id, seed.dance_type_id, seed.name, seed.choreography_code
FROM dance_seed seed JOIN new_entities ON new_entities.id = seed.entity_id;

CREATE TABLE dance_cameras
(
    id   INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    code text NOT NULL UNIQUE,
    name text NOT NULL
);

INSERT INTO dance_cameras (code, name)
VALUES ('c01', 'Kamera 01'),
       ('c02', 'Kamera 02');

CREATE TABLE dance_recordings
(
    id          INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    dance_id    INT NOT NULL REFERENCES dances (entity_id) ON DELETE CASCADE,
    dancer_code text NOT NULL,
    music_code  text NOT NULL,
    bpm         INT NOT NULL CHECK (bpm > 0),
    UNIQUE (dance_id, dancer_code, music_code)
);

CREATE TABLE dance_videos
(
    recording_id   INT NOT NULL REFERENCES dance_recordings (id) ON DELETE CASCADE,
    camera_id      INT NOT NULL REFERENCES dance_cameras (id),
    media_asset_id INT NOT NULL UNIQUE REFERENCES media_assets (id) ON DELETE CASCADE,
    PRIMARY KEY (recording_id, camera_id)
);
--endregion Tanz

--region Fitnessübungen
CREATE TABLE fitness_body_parts
(
    id   INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name text NOT NULL UNIQUE
);

CREATE TABLE fitness_equipment
(
    id   INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name text NOT NULL UNIQUE
);

CREATE TABLE fitness_muscles
(
    id   INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name text NOT NULL UNIQUE
);

CREATE TABLE fitness_exercises
(
    entity_id            INT PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    name                 text NOT NULL,
    body_part_id         INT NOT NULL REFERENCES fitness_body_parts (id),
    equipment_id         INT NOT NULL REFERENCES fitness_equipment (id),
    target_id            INT NOT NULL REFERENCES fitness_muscles (id),
    muscle_group_id      INT NOT NULL REFERENCES fitness_muscles (id),
    instruction_steps    TEXT[] NOT NULL,
    image_media_asset_id INT NOT NULL REFERENCES media_assets (id) ON DELETE RESTRICT,
    gif_media_asset_id   INT NOT NULL REFERENCES media_assets (id) ON DELETE RESTRICT,
    media_id             text NOT NULL UNIQUE
);

CREATE TABLE fitness_exercise_secondary_muscles
(
    exercise_id INT NOT NULL REFERENCES fitness_exercises (entity_id) ON DELETE CASCADE,
    muscle_id   INT NOT NULL REFERENCES fitness_muscles (id),
    PRIMARY KEY (exercise_id, muscle_id)
);
CREATE INDEX idx_fitness_exercise_secondary_muscles_muscle_id
    ON fitness_exercise_secondary_muscles (muscle_id);
--endregion Fitnessübungen

CREATE TABLE fitness_body_measurements
(
    id                   INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    measured_at          timestamptz NOT NULL DEFAULT NOW(),
    weight_kg            numeric(10, 2) CHECK (weight_kg > 0),
    height_cm            numeric(10, 2) CHECK (height_cm > 0),
    neck_cm              numeric(10, 2) CHECK (neck_cm > 0),
    shoulder_cm          numeric(10, 2) CHECK (shoulder_cm > 0),
    chest_cm             numeric(10, 2) CHECK (chest_cm > 0),
    waist_cm             numeric(10, 2) CHECK (waist_cm > 0),
    hip_cm               numeric(10, 2) CHECK (hip_cm > 0),
    upper_arm_flexed_cm  numeric(10, 2) CHECK (upper_arm_flexed_cm > 0),
    upper_arm_relaxed_cm numeric(10, 2) CHECK (upper_arm_relaxed_cm > 0),
    forearm_cm           numeric(10, 2) CHECK (forearm_cm > 0),
    thigh_cm             numeric(10, 2) CHECK (thigh_cm > 0),
    calf_cm              numeric(10, 2) CHECK (calf_cm > 0)
);

CREATE TABLE fitness_body_media
(
    media_asset_id INT PRIMARY KEY REFERENCES media_assets (id) ON DELETE CASCADE
);

CREATE TABLE workout_plans
(
    entity_id INT PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    name      varchar(150) NOT NULL
);

CREATE TABLE workout_plan_exercises
(
    workout_plan_id  INT NOT NULL REFERENCES workout_plans (entity_id) ON DELETE CASCADE,
    exercise_id      INT NOT NULL REFERENCES fitness_exercises (entity_id) ON DELETE RESTRICT,
    position         INT NOT NULL CHECK (position > 0),
    prescription     varchar(150) NOT NULL DEFAULT '',
    weight_kg        numeric(10, 2) CHECK (weight_kg >= 0),
    PRIMARY KEY (workout_plan_id, exercise_id),
    UNIQUE (workout_plan_id, position) DEFERRABLE INITIALLY IMMEDIATE
);

CREATE INDEX idx_workout_plan_exercises_exercise_id
    ON workout_plan_exercises (exercise_id);

ALTER TABLE routines
    ADD COLUMN workout_plan_id INT UNIQUE REFERENCES workout_plans (entity_id) ON DELETE RESTRICT,
    ADD CONSTRAINT routines_workout_plan_required
        CHECK ((system_routine_type_key IS NOT DISTINCT FROM 'workout') = (workout_plan_id IS NOT NULL));

--region Sources
CREATE TABLE source_categories
(
    id   INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name text NOT NULL
);

CREATE TABLE sources
(
    id          INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    title       text,
    url         text,
    file_path   text,
    category_id INT REFERENCES source_categories (id) ON DELETE SET NULL,
    created_at  timestamptz NOT NULL DEFAULT now(),
    favicon     bytea,
    CONSTRAINT sources_location_check CHECK ((url IS NULL) <> (file_path IS NULL))
);

CREATE TABLE domain_node_sources
(
    domain_node_id integer NOT NULL REFERENCES knowledge_nodes (entity_id) ON DELETE CASCADE,
    source_id      INT     NOT NULL REFERENCES sources (id) ON DELETE CASCADE,
    PRIMARY KEY (domain_node_id, source_id)
);
--endregion Sources

CREATE TABLE text_categories
(
    id   integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name text NOT NULL
);

CREATE TABLE books
(
    id               INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    title            text        NOT NULL,
    author           text        NOT NULL,
    epub_file_path   text        NOT NULL UNIQUE,
    cover_file_path  text,
    description      text,
    language         text,
    publication_year integer     CHECK (publication_year BETWEEN 1 AND 9999),
    word_count       integer     CHECK (word_count >= 0),
    chapter_index    integer     NOT NULL DEFAULT 0 CHECK (chapter_index >= 0),
    progress_words   integer     NOT NULL DEFAULT 0 CHECK (progress_words >= 0 AND progress_words <= word_count),
    is_read          boolean     NOT NULL DEFAULT false,
    added_at         timestamptz NOT NULL DEFAULT now(),
    last_read_at     timestamptz
);

CREATE TABLE text_entry_kinds
(
    name         text PRIMARY KEY,
    display_name text NOT NULL
);

INSERT INTO text_entry_kinds (name, display_name)
VALUES ('highlight', 'Markierung'),
       ('quote', 'Zitat'),
       ('poem', 'Gedicht');

CREATE TABLE text_entries
(
    id            integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    kind          text        NOT NULL REFERENCES text_entry_kinds (name),
    category_id   integer     REFERENCES text_categories (id) ON DELETE SET NULL,
    title         text,
    content       text        NOT NULL,
    author        text,
    book_id       INT         REFERENCES books (id) ON DELETE SET NULL,
    chapter_index integer CHECK (chapter_index >= 0),
    start_offset  integer CHECK (start_offset >= 0),
    end_offset    integer CHECK (end_offset > start_offset),
    created_at    timestamptz NOT NULL DEFAULT now(),
    updated_at    timestamptz NOT NULL DEFAULT now(),
    CHECK (author IS NULL OR (book_id IS NULL AND chapter_index IS NULL)),
    CHECK ((start_offset IS NULL AND end_offset IS NULL)
        OR (chapter_index IS NOT NULL AND start_offset IS NOT NULL AND end_offset IS NOT NULL)),
    UNIQUE (book_id, chapter_index, start_offset, end_offset)
);

CREATE TABLE journal_prompts
(
    id          int GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    period_type integer NOT NULL CHECK (period_type BETWEEN 0 AND 3),
    title       text    NOT NULL,
    icon_id     INT REFERENCES media_assets (id) ON DELETE RESTRICT,
    icon_color  varchar(7)
);
CREATE INDEX idx_journal_prompts_icon_id ON journal_prompts (icon_id) WHERE icon_id IS NOT NULL;

INSERT INTO journal_prompts (period_type, title)
VALUES (0, 'Was ist gut gelaufen?'),
       (0, 'Was habe ich dazugelernt?'),
       (0, 'Was hat mich beschäftigt?'),
       (1, 'Welche Fortschritte habe ich gemacht?'),
       (1, 'Welche Schwierigkeiten sind aufgetreten?'),
       (2, 'Welche Veränderungen habe ich an mir wahrgenommen?'),
       (2, 'Wie zufrieden bin ich?'),
       (3, 'Welche Ereignisse und Entscheidungen haben mich besonders geprägt?'),
       (3, 'Was waren meine bedeutendsten Errungenschaften?'),
       (3, 'Wie habe ich mich verändert?'),
       (3, 'Wie wars?'),
       (3, 'Was erhoffe ich mir vom kommenden Jahr?');

CREATE TABLE journal_entries
(
    id         INT PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    prompt_id  int REFERENCES journal_prompts (id),
    content    text        NOT NULL,
    content_en text,
    content_tr text,
    date       date        NOT NULL,
    created_at timestamptz NOT NULL DEFAULT now(),
    updated_at timestamptz NOT NULL DEFAULT now(),
    UNIQUE (prompt_id, date)
);

CREATE INDEX journal_entries_date_idx ON journal_entries (date);

--region Entscheidungsjournal
CREATE TABLE decisions
(
    entity_id                  INT PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    title                      text NOT NULL CHECK (btrim(title) <> ''),
    situation                  text,
    motivation                 text,
    criteria                   text,
    constraints                text,
    uncertainties              text,
    deadline                   date,
    emotional_state            text,
    status                     text NOT NULL DEFAULT 'deliberating' CHECK (
        status IN ('deliberating', 'deferred', 'decided', 'superseded', 'abandoned')
    ),
    selected_alternative_id    INT,
    rationale                  text,
    accepted_drawbacks         text,
    remaining_doubts           text,
    decided_at                 timestamptz,
    recorded_at                timestamptz
);

CREATE TABLE decision_alternatives
(
    id                       INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    decision_id              INT NOT NULL REFERENCES decisions (entity_id) ON DELETE CASCADE,
    name                     text NOT NULL CHECK (btrim(name) <> ''),
    description              text,
    advantages               text,
    disadvantages            text,
    prerequisites            text,
    risks                    text,
    opportunities            text,
    short_term_consequences   text,
    long_term_consequences    text,
    opportunity_costs        text,
    reversibility            text,
    personal_values          text,
    UNIQUE (decision_id, id)
);

ALTER TABLE decisions ADD CONSTRAINT decisions_selected_alternative_fk
    FOREIGN KEY (entity_id, selected_alternative_id) REFERENCES decision_alternatives (decision_id, id);

CREATE TABLE decision_forecasts
(
    entity_id            INT PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    decision_id          INT NOT NULL REFERENCES decisions (entity_id) ON DELETE CASCADE,
    expected_development text NOT NULL CHECK (btrim(expected_development) <> '')
);
CREATE INDEX idx_decision_forecasts_decision ON decision_forecasts (decision_id, entity_id);

--endregion

CREATE TABLE experiments
(
    entity_id             INT PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    title                 text NOT NULL CHECK (btrim(title) <> ''),
    hypothesis            text,
    initial_situation     text,
    rules                 text,
    status                text NOT NULL DEFAULT 'open' CHECK (status IN ('open', 'completed', 'cancelled')),
    start_date            date NOT NULL,
    end_date              date NOT NULL,
    result                text,
    hypothesis_assessment text CHECK (hypothesis_assessment IN (
        'confirmed', 'partially_confirmed', 'disproved', 'inconclusive'
    )),
    CHECK (start_date <= end_date)
);

--region Selbstbild
CREATE TABLE principles
(
    entity_id   INT PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    name        text NOT NULL CHECK (btrim(name) <> ''),
    description text
);

CREATE TABLE personal_rules
(
    entity_id    INT PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    principle_id INT REFERENCES principles (entity_id) ON DELETE SET NULL,
    statement    text NOT NULL CHECK (btrim(statement) <> '')
);
CREATE INDEX idx_personal_rules_principle ON personal_rules (principle_id);

CREATE TABLE personal_boundaries
(
    entity_id         INT PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    principle_id      INT REFERENCES principles (entity_id) ON DELETE SET NULL,
    statement         text NOT NULL CHECK (btrim(statement) <> ''),
    initial_response  text,
    repeated_response text
);
CREATE INDEX idx_personal_boundaries_principle ON personal_boundaries (principle_id);

CREATE TABLE self_image_entries
(
    entity_id INT PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    type      text NOT NULL CHECK (type IN ('strength', 'weakness', 'life_goal')),
    content   text NOT NULL CHECK (content ~ '[^[:space:]]')
);

CREATE TABLE character_trait_statuses
(
    id           INT PRIMARY KEY,
    name         text NOT NULL UNIQUE,
    display_name text NOT NULL
);
INSERT INTO character_trait_statuses (id, name, display_name)
VALUES (1, 'lost', 'Verloren'),
       (2, 'discarded', 'Bewusst abgelegt'),
       (3, 'diminishing', 'Im Abbau'),
       (4, 'established', 'Ausgeprägt'),
       (5, 'developing', 'In Entwicklung'),
       (6, 'aspired', 'Angestrebt');

CREATE TABLE character_traits
(
    entity_id   INT PRIMARY KEY REFERENCES entities (id) ON DELETE CASCADE,
    name        text NOT NULL CHECK (name ~ '[^[:space:]]'),
    description text,
    status      text NOT NULL REFERENCES character_trait_statuses (name)
);
--endregion

CREATE TABLE expression_types
(
    id   INT PRIMARY KEY,
    name text NOT NULL UNIQUE
);

INSERT INTO expression_types (id, name)
VALUES (1, 'Wort'),
       (2, 'Redewendung'),
       (3, 'Formulierung');

CREATE TABLE parts_of_speech
(
    id   INT PRIMARY KEY,
    name text NOT NULL UNIQUE
);

INSERT INTO parts_of_speech (id, name)
VALUES (1, 'Substantiv'),
       (2, 'Verb'),
       (3, 'Adjektiv'),
       (4, 'Adverb'),
       (5, 'Pronomen'),
       (6, 'Präposition'),
       (7, 'Konjunktion'),
       (8, 'Artikel'),
       (9, 'Numerale'),
       (10, 'Interjektion'),
       (11, 'Partikel');

CREATE TABLE usage_goals
(
    id   INT PRIMARY KEY,
    name text NOT NULL UNIQUE
);

INSERT INTO usage_goals (id, name)
VALUES (1, 'Neutral'),
       (2, 'Häufiger verwenden'),
       (3, 'Seltener verwenden'),
       (4, 'Vermeiden');

CREATE TABLE language_contexts
(
    id   INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name text NOT NULL
);

CREATE TABLE meanings
(
    id         INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    context_id INT NOT NULL REFERENCES language_contexts (id) ON DELETE RESTRICT,
    title      text NOT NULL
);
CREATE INDEX idx_meanings_context_id ON meanings (context_id);

CREATE TABLE expressions
(
    id                       INT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    meaning_id               INT REFERENCES meanings (id) ON DELETE SET NULL,
    expression_type_id       INT NOT NULL REFERENCES expression_types (id),
    part_of_speech_id        INT REFERENCES parts_of_speech (id),
    explanation              text,
    de_content               text,
    de_example_sentence      text,
    de_no_direct_translation boolean NOT NULL DEFAULT false,
    de_usage_goal_id         INT NOT NULL DEFAULT 1 REFERENCES usage_goals (id),
    de_is_favorite           boolean NOT NULL DEFAULT false,
    en_content               text,
    en_example_sentence      text,
    en_no_direct_translation boolean NOT NULL DEFAULT false,
    en_usage_goal_id         INT NOT NULL DEFAULT 1 REFERENCES usage_goals (id),
    en_is_favorite           boolean NOT NULL DEFAULT false,
    tr_content               text,
    tr_example_sentence      text,
    tr_no_direct_translation boolean NOT NULL DEFAULT false,
    tr_usage_goal_id         INT NOT NULL DEFAULT 1 REFERENCES usage_goals (id),
    tr_is_favorite           boolean NOT NULL DEFAULT false,
    CHECK ((expression_type_id = 1) = (part_of_speech_id IS NOT NULL)),
    CHECK (COALESCE(de_content, en_content, tr_content) IS NOT NULL),
    CHECK (de_content IS NULL OR (btrim(de_content) <> '' AND NOT de_no_direct_translation)),
    CHECK (en_content IS NULL OR (btrim(en_content) <> '' AND NOT en_no_direct_translation)),
    CHECK (tr_content IS NULL OR (btrim(tr_content) <> '' AND NOT tr_no_direct_translation))
);
CREATE INDEX idx_expressions_meaning_id ON expressions (meaning_id);

-- Wissensbereiche und ihre Systemknoten
WITH domain_seed (position, name, node_names) AS (VALUES (1, 'Mathematik', ARRAY[
    'Mengenlehre und Grundlagen der Mathematik',
                                                          'Mathematische Logik und Beweistheorie',
                                                          'Zahlentheorie',
                                                          'Algebra und lineare Algebra',
                                                          'Analysis und Differentialgleichungen',
                                                          'Geometrie',
                                                          'Topologie',
                                                          'Diskrete Mathematik',
                                                          'Wahrscheinlichkeitstheorie und stochastische Prozesse',
                                                          'Statistik',
                                                          'Numerische Mathematik',
                                                          'Optimierung und Operations Research',
                                                          'Mathematische Modellierung und angewandte Mathematik'
                                                              ]),
                                                         (2, 'Informatik und Informationswissenschaft', ARRAY[
                                                             'Theoretische Informatik',
                                                          'Informationswissenschaft',
                                                          'Computational Science',
                                                          'Data Science',
                                                          'Programmierung und Programmiersprachen',
                                                          'Softwaretechnik',
                                                          'Betriebssysteme',
                                                          'Rechnerarchitektur und Computersysteme',
                                                          'Computernetzwerke',
                                                          'Datenbanken und Informationssysteme',
                                                          'IT-Sicherheit und Kryptografie',
                                                          'Künstliche Intelligenz',
                                                          'Computergrafik und Visualisierung',
                                                          'Mensch-Computer-Interaktion',
                                                          'Verteilte Systeme'
                                                              ]),
                                                         (3, 'Physik', ARRAY[
                                                             'Mechanik',
                                                          'Thermodynamik und statistische Physik ',
                                                          'Elektromagnetismus',
                                                          'Optik',
                                                          'Akustik und Schwingungslehre',
                                                          'Quantenphysik',
                                                          'Relativitätstheorie und Gravitation',
                                                          'Atom- und Molekülphysik',
                                                          'Kern- und Teilchenphysik'
                                                              ]),
                                                         (4, 'Chemie', ARRAY[
                                                             'Allgemeine Chemie',
                                                          'Organische Chemie',
                                                          'Anorganische Chemie',
                                                          'Physikalische Chemie',
                                                          'Analytische Chemie'
                                                              ]),
                                                         (5, 'Biologie', ARRAY[
                                                             'Allgemeine Biologie',
                                                          'Anatomie und Physiologie',
                                                          'Zellbiologie',
                                                          'Biochemie',
                                                          'Molekularbiologie',
                                                          'Genetik',
                                                          'Biophysik',
                                                          'Mikrobiologie',
                                                          'Mykologie',
                                                          'Virologie',
                                                          'Botanik',
                                                          'Zoologie',
                                                          'Ökologie',
                                                          'Evolutionsbiologie',
                                                          'Entwicklungsbiologie',
                                                          'Neurowissenschaften',
                                                          'Immunologie'
                                                              ]),
                                                         (6, 'Astronomie und Astrophysik', ARRAY[
                                                             'Kosmologie',
                                                          'Stellarastronomie und Sternphysik',
                                                          'Planetologie',
                                                          'Galaktische und extragalaktische Astronomie'
                                                              ]),
                                                         (7, 'Geowissenschaften', ARRAY[
                                                             'Geologie',
                                                          'Geophysik',
                                                          'Geochemie',
                                                          'Mineralogie und Petrologie',
                                                          'Geomorphologie und Bodenkunde',
                                                          'Meteorologie und Klimatologie',
                                                          'Ozeanografie und Hydrologie',
                                                          'Glaziologie und Kryosphärenforschung'
                                                              ]),
                                                         (8, 'Umweltwissenschaften', ARRAY[
                                                             'Umweltbelastungen und Umweltveränderungen',
                                                          'Natur- und Biodiversitätsschutz',
                                                          'Nachhaltigkeit und Ressourcenmanagement'
                                                              ]),
                                                         (9, 'Medizin und Gesundheitswissenschaften', ARRAY[
                                                             'Pathologie und Pathophysiologie',
                                                          'Innere Medizin',
                                                          'Ernährungswissenschaften',
                                                          'Neurologie',
                                                          'Frauenheilkunde und Geburtshilfe',
                                                          'Dermatologie',
                                                          'Augenheilkunde',
                                                          'Hals-Nasen-Ohren-Heilkunde',
                                                          'Pharmakologie und Toxikologie',
                                                          'Zahnmedizin',
                                                          'Psychiatrie'
                                                              ]),
                                                         (10, 'Technologie und Ingenieurwesen', ARRAY[
                                                             'Maschinenbau',
                                                          'Elektrotechnik und Elektronik',
                                                          'Energietechnik',
                                                          'Mechatronik und Robotik',
                                                          'Werkstoffwissenschaft und Materialtechnik',
                                                          'Verfahrenstechnik',
                                                          'Systemtechnik und Systems Engineering',
                                                          'Architektur und Gebäudetechnik',
                                                          'Bauingenieurwesen',
                                                          'Fahrzeug- und Verkehrstechnik',
                                                          'Kommunikations- und Nachrichtentechnik',
                                                          'Produktionstechnik und Fertigung',
                                                          'Landwirtschaft und Agrartechnik',
                                                          'Medizintechnik',
                                                          'Biotechnologie',
                                                          'Umwelttechnik'
                                                              ]),
                                                         (11, 'Psychologie', ARRAY[
                                                             'Allgemeine Psychologie',
                                                          'Entwicklungspsychologie',
                                                          'Differentielle und Persönlichkeitspsychologie',
                                                          'Sozialpsychologie',
                                                          'Biologische und Neuropsychologie'
                                                              ]),
                                                         (12, 'Sozialwissenschaften', ARRAY[
                                                             'Soziologie',
                                                          'Politikwissenschaft',
                                                          'Rechtswissenschaft',
                                                          'Kommunikations- und Medienwissenschaft',
                                                          'Kriminologie',
                                                          'Sozialpolitik und Sozialwesen'
                                                              ]),
                                                         (13, 'Wirtschaftswissenschaften', ARRAY[
                                                             'Volkswirtschaftslehre Wirtschaftssysteme, Wirtschaftsgeschichte)',
                                                          'Betriebswirtschaftslehre',
                                                          'Finanzwirtschaft',
                                                          'Produktions- und Logistikmanagement',
                                                          'Wirtschaftspolitik und öffentliche Finanzen',
                                                          'Internationale Wirtschaft'
                                                              ]),
                                                         (14, 'Philosophie', ARRAY[
                                                             'Metaphysik',
                                                          'Erkenntnistheorie',
                                                          'Logik',
                                                          'Ethik',
                                                          'Ästhetik',
                                                          'Philosophie des Geistes',
                                                          'Philosophische Anthropologie'
                                                              ]),
                                                         (15, 'Kunst', ARRAY[
                                                             'Kunst- und Farbtheorie',
                                                          'Zeichnung und Malerei',
                                                          'Musik',
                                                          'Tanz'
                                                              ]),
                                                         (16, 'Sport', ARRAY[
                                                             'Krafttraining',
                                                          'Bodybuilding',
                                                          'Calisthenics',
                                                          'Funktionelles Fitnesstraining',
                                                          'Beweglichkeit und Körperbeherrschung',
                                                          'Ausdauer',
                                                          'Schnellkraft- und Sprungkrafttraining'
                                                              ])),
     new_domains AS (
INSERT
INTO knowledge_domains (name)
SELECT name
FROM domain_seed
ORDER BY position RETURNING id, name
),
node_seed AS (
SELECT new_domains.id AS domain_id, node.name, nextval(pg_get_serial_sequence('entities', 'id')):: integer AS entity_id
FROM domain_seed
    JOIN new_domains
ON new_domains.name = domain_seed.name
    CROSS JOIN LATERAL unnest(domain_seed.node_names)
WITH ORDINALITY AS node(name, position)
ORDER BY domain_seed.position, node.position
    ),
    new_entities AS (
INSERT
INTO entities (id, type_id) OVERRIDING SYSTEM VALUE
SELECT node_seed.entity_id, entity_types.id
FROM node_seed
    CROSS JOIN entity_types
WHERE entity_types.name = 'domain_node'
    RETURNING id
    )
INSERT
INTO knowledge_nodes (entity_id, domain_id, name, is_system_value)
SELECT node_seed.entity_id, node_seed.domain_id, node_seed.name, TRUE
FROM node_seed
         JOIN new_entities ON new_entities.id = node_seed.entity_id;
