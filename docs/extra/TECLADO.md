# Teclado en pantalla del Manager (X3)

`Manager > Configuración > TECLADO EN PANTALLA`: **ANYLINK** (por defecto) o **CONSOLA**. En
`config.ini` es `keyboard=anylink|console`. Si el propio falla, se usa el de la consola hasta cerrar
el Manager. También hay una tecla "Teclado de consola" dentro del propio.

## Manejo

| Control | Hace |
|---|---|
| Cruceta / stick izquierdo | Mover (con repetición: 380 ms y luego cada 90 ms) |
| A | Escribir. Mantenida sobre una letra: sus acentos |
| X / Y | Borrar / espacio |
| LB / RB | Página de letras, números y símbolos, letras con acento (y latina en ruso) |
| LT / RT | Mover el cursor del texto |
| L3 | Mayúsculas: una letra, fijas, quitar |
| R3 (o la tecla "ES >") | Siguiente distribución |
| Start / B o Back | Aceptar / cancelar |

Ver una clave oculta: tecla VER de la última fila. Si se abre la Guía o no queda ningún mando, el
teclado se cierra sin guardar nada.

## Distribuciones

Según el idioma del Manager: EN QWERTY; ES con ñ y teclas muertas ´ ¨; PT con ç y ´ ` ~ ^; FR
AZERTY con ^ ¨ é è à ù ç; RU JCUKEN más una página latina; PL QWERTY con ą ć ę ł ń ó ś ź ż; DE
QWERTZ con ä ö ü ß. La fuente del Manager dibuja el cirílico, así que el ruso no necesita sustituto.
Hechas a partir de las disposiciones estándar, sin copiar archivos de nadie.

Una clave Wi-Fi solo admite ASCII (8 a 63 letras, números o signos, o 64 hexadecimales; una red solo
WPA3 admite menos de 8). Las teclas con acento salen apagadas. Un nombre de red admite hasta 32 bytes
en UTF-8: "ñ" ocupa dos.

## Teclados físicos

- **USB leído por AnyLink** (mapeador de teclado y ratón activo): se escribe con él. Las letras siguen
  la distribución elegida en pantalla. Los **signos** solo se traducen en EN, PL y la página latina del
  ruso (teclado americano); en ES, PT, FR y DE cambian según el país y se escriben en pantalla. En FR
  las cifras de la fila superior van con Mayús. Mientras se teclea no cuentan los botones que el
  mapeador genere con esas mismas teclas.
- **Chatpad o teclado que maneja la consola**: se usa el carácter que entrega la consola.
- El Manager no tiene puntero de ratón: no hay clic.

Nada de esto está probado en consola.

## Para otras pantallas (X4, X6)

`ManagerApp::AskText(purpose, field, title, hint)`. `OskField` (manager/osk.h): `password`,
`basicOnly` (solo ASCII), `allowEmpty`, `minChars`, `maxChars` (hasta 128), `maxBytes`, `check` y
`ctx`. Para un campo nuevo: un valor en `TextPurpose` y su caso en `KeyboardDone`, que recibe el
texto en `m_kb.text` y lo encuentra borrado al volver. Funciona igual con el teclado de la consola.
