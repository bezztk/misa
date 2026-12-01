INSERT INTO entity_types (id, name) VALUES (13, 'person');

INSERT INTO entity_fields (id, entity_type_id, field_type_id, name)
VALUES (35, 13, 1, 'first_name'),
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
       (50, 13, 16, 'social_accounts');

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
    gender       text,
    birthplace   text,
    nationality text,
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
    platform  text NOT NULL,
    username  text,
    url       text
);
CREATE INDEX idx_person_social_accounts_person_id ON person_social_accounts (person_id);
