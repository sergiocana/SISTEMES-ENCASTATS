-- P6 · base de dades cambres (PostgreSQL)
-- sudo -u postgres psql -f cambres.sql

CREATE DATABASE cambres;
\c cambres

CREATE TABLE productes (
  producte_id SERIAL PRIMARY KEY,
  nom   TEXT UNIQUE NOT NULL,
  t_min REAL NOT NULL, t_max REAL NOT NULL,
  h_min REAL NOT NULL, h_max REAL NOT NULL,
  CHECK (t_min < t_max AND h_min < h_max)
);

CREATE TABLE nodes (
  node_id   TEXT PRIMARY KEY,                 -- node1, node2...
  mac       TEXT UNIQUE,
  nom       TEXT NOT NULL,
  ubicacio  TEXT,
  rol       TEXT NOT NULL DEFAULT 'cambra' CHECK (rol IN ('passarela','cambra')),
  producte  TEXT REFERENCES productes(nom),
  t_min REAL, t_max REAL, h_min REAL, h_max REAL,  -- límits vigents (poden diferir del producte)
  versio_fw TEXT,
  actiu     BOOLEAN NOT NULL DEFAULT true,
  alta      TIMESTAMPTZ NOT NULL DEFAULT now(),
  baixa     TIMESTAMPTZ
);

CREATE TABLE configuracions (
  id          TEXT PRIMARY KEY,                -- id de l'ordre config/set
  node_id     TEXT NOT NULL REFERENCES nodes(node_id),
  nom         TEXT,
  periode     SMALLINT NOT NULL CHECK (periode BETWEEN 2 AND 60),
  transmissio BOOLEAN NOT NULL,
  enviada     TIMESTAMPTZ NOT NULL DEFAULT now(),
  confirmada  TIMESTAMPTZ,
  ok          BOOLEAN
);

CREATE TABLE comandes (
  id        SERIAL PRIMARY KEY,
  node_id   TEXT REFERENCES nodes(node_id),
  tipus     TEXT NOT NULL,                     -- alta, baixa, nom, ubicacio, limits, producte, periode, transmissio
  origen    TEXT NOT NULL CHECK (origen IN ('nodered','thingsboard')),
  contingut JSONB,
  moment    TIMESTAMPTZ NOT NULL DEFAULT now()
);

CREATE TABLE ota (
  id          SERIAL PRIMARY KEY,
  node_id     TEXT NOT NULL REFERENCES nodes(node_id),
  versio      TEXT NOT NULL,
  md5         TEXT NOT NULL,
  mida        INTEGER NOT NULL,
  pujada      TIMESTAMPTZ NOT NULL DEFAULT now(),
  estat       TEXT NOT NULL DEFAULT 'oferta',
  finalitzada TIMESTAMPTZ
);

CREATE TABLE pendents (
  mac         TEXT PRIMARY KEY,
  node_id     TEXT,                            -- el número que porta al firmware
  versio      TEXT,
  vist_primer TIMESTAMPTZ NOT NULL DEFAULT now(),
  vist_ultim  TIMESTAMPTZ NOT NULL DEFAULT now()
);

CREATE TABLE sistema (clau TEXT PRIMARY KEY, valor TEXT NOT NULL);  -- període comú

INSERT INTO productes (nom, t_min, t_max, h_min, h_max) VALUES
  ('Farina i sucre',                 10, 25, 40, 65),
  ('Mantega i nata',                  2,  6, 60, 90),
  ('Llevat fresc',                    2,  6, 60, 90),
  ('Massa en fermentació',           24, 28, 75, 85),
  ('Massa en fermentació en fred',    2,  5, 80, 92);

INSERT INTO nodes (node_id, nom, ubicacio, rol, producte, t_min, t_max, h_min, h_max)
SELECT 'node1', 'Magatzem sec', 'Magatzem', 'passarela', nom, t_min, t_max, h_min, h_max
FROM productes WHERE nom = 'Farina i sucre';

INSERT INTO sistema VALUES ('periode', '10');

CREATE USER nodered_p6 WITH PASSWORD 'night';
GRANT ALL ON ALL TABLES IN SCHEMA public TO nodered_p6;
GRANT ALL ON ALL SEQUENCES IN SCHEMA public TO nodered_p6;

-- afegit després: pausa per node
ALTER TABLE nodes ADD COLUMN transmissio BOOLEAN NOT NULL DEFAULT true;
