CREATE TABLE journal_period_types
(
    id   integer PRIMARY KEY,
    name text NOT NULL UNIQUE
);

INSERT INTO journal_period_types (id, name)
VALUES (1, 'Daily'),
       (2, 'Weekly'),
       (3, 'Monthly'),
       (4, 'Yearly');

CREATE TABLE journal_prompts
(
    id             integer GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    period_type_id integer NOT NULL REFERENCES journal_period_types (id),
    title          text NOT NULL
);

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
