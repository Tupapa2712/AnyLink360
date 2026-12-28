# Reglas AnyLink 360 v6.0

- Trabaja solo en la carpeta de trabajo. No toques Versión 5.3, dist\v5.3.0 ni Versión 6.0_backup_*.
- Nada de push, releases, tags, PRs ni comentarios en GitHub.
- Base 0x91D00000 en todas las variantes; nunca bases 91B ni E1-E10.
- Cloud Gaming Mode = E2/safe_mode, opt-in y OFF por defecto. Con cloud_gaming_mode=1 no se activan AmpJack, MEC, Xv ni Guide, ni UsbdSecPatch/XInputCapsPatch, ni el trampolín xam.xex@421. Mantener el aviso de apagar y encender al salir de Cloud.
- Todo texto nuevo de interfaz en los 7 idiomas. Sin stubs ni funciones simuladas. Campos nuevos con valor por defecto seguro; no perder la configuración de 5.3/6.0.
- Licencias: no copiar código sin licencia compatible; acreditar autor y licencia de lo reutilizado. Mantener NOTICE y LICENSE del mousehook.
- No cerrar issues ni darlos por resueltos; lo no probado en consola se marca "sin verificar en consola".
- Wi-Fi USB 5 GHz y el issue #57 quedan fuera de la 6.0.
- Lee solo docs\HANDOFF_v6.md, docs\REGLAS_v6.md y lo que nombre la fase. No releas el resto de docs\.
- Al terminar una fase, o si se acaba el límite, actualiza docs\HANDOFF_v6.md: archivos cambiados, pruebas con resultados exactos, builds, pendientes y siguiente paso.
- Las pruebas en consola se hacen al final de todas las fases. Cada fase deja su propio commit y su seccion en PRUEBAS_Y_LOGS.md, con los pasos y la linea de log que hay que buscar, para saber que fase rompio algo.
