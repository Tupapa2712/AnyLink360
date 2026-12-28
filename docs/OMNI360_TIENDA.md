# AnyLink 360 en la tienda de Omni 360

Estado: **preparado, sin enviar** (puesto al día el 27/12/2026 con el paquete final de la 6.0). No se ha contactado con nadie. Requisitos leídos en el repositorio de Omni 360 (`docs/featured-instructions.md`, commit `24ebe22`) el 25/12/2026.

## Cómo se entra

No hay formulario. El autor de Omni 360 añade cada aplicación a mano, en la lista "Featured homebrew", y **solo si su creador ha dicho que sí**. Omni 360 instala siempre la última versión publicada en GitHub, así que después no hay que pedir nada para cada actualización.

## Antes de pedirlo

Estas tres cosas bloquean la petición. Hoy ninguna está resuelta.

1. **La 6.0 no está probada en consola.** Un plugin que falla puede impedir que la consola arranque bien. Primero, las pruebas de `PRUEBA_v6.0_XBOX360\PRUEBAS_Y_LOGS.md`, sobre todo sesiones largas, quitar el adaptador Bluetooth y desinstalar.
2. **Licencias pendientes** (`docs/LICENCIAS_v6.md`):
   - el Ethernet USB es GPL-2.0-only y no se puede distribuir junto al resto del plugin;
   - el firmware de AIC8800 no tiene una licencia clara;
   - el firmware de Broadcom no permite redistribuirlo;
   - los ajustes de ZEFERENCE no tienen archivo de licencia.
3. **La decisión del autor** de decir que sí.

## Requisitos

| Requisito | AnyLink | Falta |
|---|---|---|
| Repositorio público de GitHub con versiones publicadas | Sí | Publicar la 6.0 |
| Un único `.zip` o `.7z` cuyo nombre acabe siempre igual | Generado: `dist\v6.0.0\AnyLink360-6.0.0-omni360.zip`. Se pide por el final `-omni360.zip` | Adjuntarlo a la release |
| Toda la aplicación dentro, en una carpeta o ninguna | Sí: carpeta `AnyLink 360 Manager`, con Manager, plugins, firmware y licencias | — |
| La misma carpeta que usan nuestros pasos de instalación | Sí | — |
| Tipo | `app`: se instala en `Apps` | — |
| Descripción clara, con lo que hay que saber antes | Borrador más abajo | Revisarla |
| Cubierta y fondo 16:9 en su repositorio | Aprobadas por el autor, en `aurora_assets\propuesta_v6\omni360`: cubierta 418×512, fondo 1280×720 e icono 512×512 | Entregarlas con la solicitud; las convierte su herramienta `homebrew_art.py` |
| Nombres de archivo de 42 caracteres como máximo | Sí: el más largo tiene 34 | — |

Lo que hace Omni 360 es copiar la carpeta. **No activa el plugin**: hay que abrir el Manager y elegir Instalar. El Manager encuentra los archivos en su propia carpeta y no necesita internet. Esto está comprobado leyendo el código, no en una consola.

## Generar el archivo

Ya está generado con el paquete final. Se rehace así, después de regenerar `dist`:

```
python scripts/make_omni360_zip.py --dist dist/v6.0.0
python scripts/verify_release.py
```

`verify_release.py` lo revisa si existe: una sola carpeta, los mismos archivos que el paquete normal, las licencias y los nombres. `make_omni360_zip.py --self-test` comprueba que la revisión detecta los errores.

## Probarlo sin publicar

1. Copiar el `.zip` a un repositorio de pruebas propio, como versión publicada.
2. Crear `game:\Store\featured-test.json` en la consola con la ficha de abajo y ese repositorio.
3. Instalar desde Omni 360, abrir el Manager, instalar el plugin sin red, reiniciar y desinstalar.

## Ficha (borrador)

```json
{ "name": "AnyLink 360", "author": "Tupapa2712", "repo": "Tupapa2712/AnyLink360",
  "asset": "-omni360.zip", "folder": "AnyLink 360 Manager", "kind": "app",
  "description": "Use Bluetooth and USB controllers, headphones, keyboards and mice on your Xbox 360, plus USB network adapters. Wi-Fi over USB is included but experimental and off by default. Needs an RGH, JTAG or softmodded console with plugins enabled. After installing, open AnyLink 360 Manager, choose Install and restart. It adds a plugin that loads when the console starts: keep a copy of your launch.ini. Not every device works; check the list on GitHub first." }
```

En español:

> Usa mandos, auriculares, teclados y ratones Bluetooth y USB en tu Xbox 360, y también adaptadores de red USB. El Wi-Fi por USB viene incluido, pero es experimental y está apagado. Necesita una consola RGH, JTAG o con softmod, con los plugins activados. Después de instalarlo, abre AnyLink 360 Manager, elige Instalar y reinicia. Añade un plugin que se carga al encender la consola: guarda una copia de tu launch.ini. No todos los aparatos funcionan; mira antes la lista en GitHub.

Avisos que deben seguir en la ficha:

- Se carga al arrancar. Si la consola no arranca bien, se quita su línea de `launch.ini` desde un PC.
- Para el receptor inalámbrico de Xbox, el usuario descarga el firmware de Microsoft por su cuenta.
- El Wi-Fi no está probado en consola y su clave se guarda sin cifrar.
- En juegos en la nube (GodStix / NexusPlay) hace falta el modo Cloud y apagar del todo la consola al terminar.
- El paquete incluye el firmware del AIC8800 y el de Broadcom, con las licencias pendientes de arriba.
- El Manager usa internet para buscar actualizaciones, descargar archivos y la prueba de velocidad, y trae un servidor FTP para la red local. No hace falta ninguna cuenta.
