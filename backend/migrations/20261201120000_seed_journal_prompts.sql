DROP TABLE journal_entries;
DROP TABLE journal_prompts;
DROP TABLE journal_period_types;

CREATE TABLE journal_prompts
(
    id                integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    period_type       integer NOT NULL CHECK (period_type BETWEEN 0 AND 3),
    title             text NOT NULL,
    icon              text NOT NULL,
    background_color  varchar(7) NOT NULL,
    prompt_text_color varchar(7) NOT NULL,
    entry_text_color  varchar(7) NOT NULL
);

INSERT INTO journal_prompts (period_type, title, icon, background_color, prompt_text_color, entry_text_color)
VALUES (0, 'Was ist gut gelaufen?', 'check', '#242424', '#F4F4F4', '#F4F4F4'),
       (0, 'Was habe ich dazugelernt?', 'brain', '#242424', '#F4F4F4', '#F4F4F4'),
       (0, 'Was hat mich beschäftigt?', 'thoughts', '#242424', '#F4F4F4', '#F4F4F4'),
       (1, 'Welche Fortschritte habe ich gemacht?', 'arrows-up-pursuit', '#2B2B2B', '#84B7EC', '#F4F4F4'),
       (1, 'Welche Schwierigkeiten sind aufgetreten?', 'checklist', '#2B2B2B', '#84B7EC', '#F4F4F4'),
       (2, 'Welche Veränderungen habe ich an mir wahrgenommen?', 'sprout', '#293831', '#B8D9C1', '#F4F4F4'),
       (2, 'Wie zufrieden bin ich?', 'thoughts', '#293831', '#B8D9C1', '#F4F4F4'),
       (3, 'Welche Ereignisse und Entscheidungen haben mich besonders geprägt?', 'calendar', '#242424', '#D5BC80', '#F4F4F4'),
       (3, 'Was waren meine bedeutendsten Errungenschaften?', 'goal', '#242424', '#D5BC80', '#F4F4F4'),
       (3, 'Wie habe ich mich verändert?', 'sprout', '#242424', '#D5BC80', '#F4F4F4'),
       (3, 'Wie wars?', 'book', '#242424', '#D5BC80', '#F4F4F4'),
       (3, 'Was erhoffe ich mir vom kommenden Jahr?', 'blueprint', '#242424', '#D5BC80', '#F4F4F4');

CREATE TABLE journal_entries
(
    id         integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    prompt_id  integer REFERENCES journal_prompts (id),
    content    text NOT NULL,
    date       date NOT NULL,
    created_at timestamptz NOT NULL DEFAULT now(),
    updated_at timestamptz NOT NULL DEFAULT now()
);

CREATE INDEX journal_entries_date_idx ON journal_entries (date);
