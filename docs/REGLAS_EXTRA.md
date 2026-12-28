# Reglas de las fases extra (X0 a X11, rama `wifi`)

Se suman a `docs/REGLAS_WIFI.md` y `docs/REGLAS_v6.md`. Su "Cierre de fase" se aplica igual, con XN
en lugar de WN: logs en `build\xN\`, sección "Extra XN" en `PRUEBA_v6.0_XBOX360\PRUEBAS_Y_LOGS.md`
y parche en `docs\duet\extra\xN_diff.patch`.

1. **Primero, lo que ya hay.** Cada fase empieza buscando en el código, en `docs\` y en `git log` lo
   que pide el encargo. En `docs\HANDOFF_WIFI.md` queda como "ya estaba", "a medias" o "falta", con
   archivo y función. Solo se hace lo que falta.
2. **Siete idiomas.** Todo texto nuevo o cambiado del Manager va en los 7 idiomas de
   `manager\i18n.cpp`. `test_manager_i18n_complete` pasa sin excepciones nuevas.
3. **Ajustes.** Todo ajuste nuevo tiene un valor por defecto seguro en `config.ini` y se puede
   apagar. Con los ajustes nuevos apagados, la consola se comporta como en W9. Una clave nueva se
   apunta además en `manager\report_builder.h`: o sale en el informe, o está en `kReportNever` con su
   motivo (`test_report` lo exige).
4. **Créditos.** Todo código, dato o idea de otros se acredita, con licencia y enlace, en
   `CREDITS.md`, `docs\THIRD_PARTY_NOTICES.txt`, los créditos de `README.md` y
   `RELEASE_NOTES_v6.0.md`, y en `LICENSE` si cambia lo que dice.
5. **Licencias.** Antes de usar código o datos de otros se comprueba su licencia en el repositorio
   original y se anota en `docs\LICENCIAS_v6.md`. Si no es compatible con GPL-3.0-or-later, solo se
   usan hechos, contados con palabras propias.
6. **Fuentes prohibidas.** Nada de código del fork de HG-ERIK ni de las fuentes prohibidas en
   `REGLAS_WIFI.md`.
7. **Secretos.** Ninguna contraseña Wi-Fi, clave de emparejamiento ni clave de firma en logs, QR,
   respaldos sin cifrar o commits. En el informe tampoco van direcciones MAC, nombres de red,
   direcciones IP ni números de serie.
8. **Mensajes del log.** Si cambia un `LogError`, o una línea `[DIAG-EXIT]`, `[CLOUD-BC]` o
   `[ARRANQUE]`, se regenera el vocabulario del informe: `python scripts\gen_report_vocab.py`.
9. **Lo no probado se dice.** Nada se da por resuelto sin una prueba en consola. Se separa la causa
   demostrada de la hipótesis.
