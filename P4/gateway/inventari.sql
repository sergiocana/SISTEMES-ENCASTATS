-- P4 - Inventari PostgreSQL (UVic 2026-27)
-- Executar dins de la base de dades inventari_p4.
-- Els rols nodered_p4 i grafana_reader_p4 s'han de crear prèviament,
-- amb credencials gestionades fora del repositori.

CREATE TABLE IF NOT EXISTS public.dispositius (
    device_id TEXT PRIMARY KEY,
    ubicacio TEXT NOT NULL
);

REVOKE ALL ON public.dispositius FROM PUBLIC;
GRANT SELECT, INSERT, UPDATE, DELETE ON public.dispositius TO nodered_p4;
GRANT SELECT ON public.dispositius TO grafana_reader_p4;

-- Dades d'exemple verificades al dashboard (no s'insereixen automàticament):
-- node01 | Laboratori
-- node02 | Aula 1
-- node03 | Taller
-- node04 | Magatzem
-- node05 | Sala de proves
