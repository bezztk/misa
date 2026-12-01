DROP TABLE journal_entries;
DROP TABLE journal_prompts;
DROP TABLE journal_period_types;

CREATE TABLE journal_prompts
(
    id                integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    period_type       integer NOT NULL CHECK (period_type BETWEEN 0 AND 3),
    title             text NOT NULL,
    icon              bytea,
    background_color  varchar(7),
    prompt_text_color varchar(7),
    entry_text_color  varchar(7)
);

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
    id         integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    prompt_id  integer REFERENCES journal_prompts (id),
    content    text NOT NULL,
    date       date NOT NULL,
    created_at timestamptz NOT NULL DEFAULT now(),
    updated_at timestamptz NOT NULL DEFAULT now()
);

CREATE INDEX journal_entries_date_idx ON journal_entries (date);
