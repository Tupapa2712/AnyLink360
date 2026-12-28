# Respaldo y restauración (X6)

`Manager > Configuración > RESPALDO Y RESTAURACIÓN`. Guarda la configuración de AnyLink en un archivo y
la vuelve a poner después, en la misma consola o en otra. Funciona aunque el plugin no esté cargado.

Los archivos van a `<unidad>\AnyLink\settings_backup\AnyLink360_AAAAMMDD_HHMMSS.alb`, en el disco o en un
USB. No es `\AnyLink\backup`: esa carpeta es del actualizador, que la vacía, y la desinstalación la borra.

## Qué entra

| | Sin contraseñas (por defecto) | Con contraseñas y emparejamientos |
|---|---|---|
| Ajustes de `config.ini` que AnyLink conoce | sí | sí |
| Redes Wi-Fi | nombre, seguridad, orden | además la contraseña |
| Perfiles por juego, mapeos, teclado y ratón, excepciones | sí | sí |
| Mandos emparejados | nombre y tipo | además direcciones y claves de enlace |
| Calibración de mandos de Wii, dirección del adaptador Bluetooth | no | sí |
| Líneas que esta versión no reconoce, comentarios | no | sí |

Lo de la segunda columna que no está en la primera va **solo en la parte cifrada**. Una clave desconocida
se trata como si fuera secreta. Al terminar, la pantalla dice cuántas líneas se han dejado fuera.

Nunca entran: registros, `godstix.ini`, `doadores.cache` y otros archivos de servicios, el último
dispositivo usado, la lista de juegos vistos, ni nada fuera de la carpeta de AnyLink.

Los nombres de las redes y de los mandos sí van en claro: quien tenga el archivo puede leerlos.

## Restaurar

1. Se elige el archivo y qué partes. La parte cifrada pide la frase; sin ella se puede restaurar el resto.
2. Se ven los avisos: versión más nueva, claves desconocidas, otra consola, otro adaptador, redes que
   volverán a pedir la contraseña.
3. Se hace una copia de lo que hay ahora (`AnyLink360_auto_…`, se conservan 5). Si se abrió la parte cifrada,
   esa copia va cifrada con la misma frase; si no, no lleva contraseñas ni emparejamientos.
4. Los archivos nuevos quedan preparados en `\AnyLink\update\settings` y el plugin los pone **al reiniciar**,
   antes de leer ningún ajuste. Hasta entonces se puede quitar desde la misma pantalla.

Restaurar **añade y cambia, no borra**: las redes, perfiles, mapeos y mandos que solo están en la consola se
quedan. El tipo de consola y el dashboard son siempre los de la consola. Los emparejamientos dependen del
adaptador Bluetooth: con otro adaptador hay que volver a emparejar.

Si un archivo que se sustituye tenía algo que AnyLink no entiende, queda una copia `.bak` al lado.

### Por qué al reiniciar

El plugin tiene `config.ini`, las redes, los perfiles y los emparejamientos en memoria y los guarda cuando
cambian: tocarlos en marcha acabaría en una mezcla. `wifi.ini` solo lo escribe `src\wifi\wifi_store.cpp`; al
aplicarse antes de que ese código exista en memoria, no hay dos escritores a la vez.

El cambio es de nombres dentro de la misma unidad, con un índice que se escribe el último
(`src\common\set_settings.h`). Un corte de corriente se termina o se deshace en el arranque siguiente.

## Formato `.alb`, versión 1

Números de 32 bits, primero el byte menor.

| Bytes | Contenido |
|---|---|
| 8 | `ALBACKUP` |
| 4 | versión del formato (1) |
| 4 | versión mínima del lector (1); si es mayor, se pide actualizar AnyLink |
| 4 + 4 + 4 | tamaño del manifiesto, de las partes en claro y de la parte cifrada (0 si no hay) |
| 4 | iteraciones de PBKDF2 (0 si no hay parte cifrada) |
| 16 + 12 | sal y nonce |
| … | relleno a cero hasta 64 |
| … | manifiesto |
| … | partes en claro, seguidas |
| … | parte cifrada y 16 bytes de sello |
| 32 | SHA-256 de todo lo anterior |

Manifiesto (texto): `version=`, `build=`, `date=`, `auto=1`, `omitted=N`, `pad=tipo|nombre`,
`part=bytes|sha256|nombre` y `end=1`. Una clave que no se conoce se ignora.

Parte cifrada: AES-256-GCM. La clave sale de la frase con PBKDF2-HMAC-SHA256. La cabecera y el manifiesto van
como datos autenticados. Dentro hay otro manifiesto, con su tamaño delante, y sus partes.

- Iteraciones: el Manager mide la consola y elige las que tarden cerca de 1 s, entre 50.000 y 2.000.000.
  Van en el archivo; al leer se rechaza lo que esté fuera de ese margen.
- Sal y nonce nuevos en cada archivo, con el generador de la consola (`XeCryptRandom`). Si no da números
  válidos, no se guarda nada.
- La frase: 8 caracteres o más. AnyLink no la guarda ni la escribe en ningún registro.
- El SHA-256 detecta daños, no manipulación: sin parte cifrada, cualquiera puede rehacerlo.

Límites al leer: 6 MB, manifiesto de 64 KB, 400 partes de 64 KB, y solo los nombres de archivo de AnyLink (sin
rutas ni `..`). Todo se comprueba antes de copiar o escribir.

## Código

`manager\backup_crypto` (sobre BearSSL), `backup_format`, `backup_data` (qué entra y cómo se mezcla),
`backup_job` (crear, leer, preparar), `backup_task` (hilo), `backup_screen`. En el plugin,
`UpdateGuard_Settings`. Pruebas: `test_backup` y `test_backup_screen`.

Una clave nueva de `config.ini` se decide en `manager\report_builder.h`; si no, el respaldo la trata como
desconocida y solo la guarda cifrada.
