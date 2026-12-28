# Borrador para el issue #68 (NO PUBLICADO)

Publicar solo cuando exista un archivo que la gente pueda descargar. No cerrar el issue. **No hay causa demostrada.**

Interno, qué dice la evidencia: el log de 24/12 (v5.3.0, kernel 17150) llega solo a los 77 s, con un DualShock 3 y un DualShock 4 por
cable funcionando y 0 errores; no contiene ningún reinicio. Sí dice que en ese kernel AnyLink llamaba al USB en "modo directo". La
6.0 ya no lo hace (X12a), pero que eso causara el reinicio es una hipótesis.

---

**English**

Thanks for the log. **We have not found the cause, and we are not calling this fixed.** Your log ends 77 seconds after boot, with both controllers working and no errors, so the restart is not in it.

What changed in v6.0 that may matter: on your kernel (17150), v5.3 talked to the USB system from more than one place at once. v6.0 no longer does. We don't know if that was your problem.

Please test v6.0 like this:

1. Set `diag_verbose=1` in `config.ini` and restart.
2. Play for at least 30 minutes with the wired DS4, the way it failed before.
3. If it restarts, copy `AnyLink360.log` **and** `AnyLink360.log.old` before playing again.
4. Repeat with vibration at 0 % (Manager → Settings → Vibration), and once without AnyLink.

Every 60 seconds the log now has free memory, how long each AnyLink thread has been silent, and for each controller its reports per second and USB errors. The last lines before the restart are the ones we need. Please say how many minutes it lasted, which game, and remove anything private from the log.

**Español**

Gracias por el log. **No hemos encontrado la causa y no lo damos por arreglado.** Tu log termina 77 segundos después de arrancar, con los dos mandos funcionando y sin errores, así que el reinicio no está ahí.

Qué cambió en la 6.0 que puede influir: en tu kernel (17150), la 5.3 hablaba con el sistema USB desde más de un sitio a la vez. La 6.0 ya no. No sabemos si ese era tu problema.

Prueba la 6.0 así:

1. Pon `diag_verbose=1` en `config.ini` y reinicia.
2. Juega al menos 30 minutos con el DS4 por cable, como cuando fallaba.
3. Si se reinicia, copia `AnyLink360.log` **y** `AnyLink360.log.old` antes de volver a jugar.
4. Repite con la vibración al 0 % (Manager → Ajustes → Vibración) y una vez sin AnyLink.

Cada 60 segundos el log dice ahora la memoria libre, cuánto lleva callado cada hilo de AnyLink y, de cada mando, sus informes por segundo y sus errores USB. Necesitamos las últimas líneas antes del reinicio. Di cuántos minutos duró y con qué juego, y quita del log cualquier dato privado.
