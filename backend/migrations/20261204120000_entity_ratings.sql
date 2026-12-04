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

ALTER TABLE entities
    ADD COLUMN importance_id INT REFERENCES importance_levels (id),
    ADD COLUMN urgency_id INT REFERENCES urgency_levels (id);

DELETE FROM entity_field_versions WHERE field_id = 9;
DELETE FROM entity_fields WHERE id = 9;
ALTER TABLE systemtasks DROP COLUMN priority_id;
DROP TABLE systemtask_priorities;
