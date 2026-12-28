# API para emuladores: mandos de Wii y GameCube sin traducir

**No se ha probado en una consola.** Versión 1.

AnyLink 360 puede dar a un emulador los botones, los sticks, el acelerómetro y la extensión de cada jugador, tal como los manda el mando. El emulador no tiene que hablar con el USB ni con el Bluetooth.

- **Solo lectura.** No cambia nada en el mando ni en AnyLink.
- **Una sola función**, en el ordinal 93 del plugin.
- **Solo escribe en la estructura que le pasas**, y solo si el puntero, el tamaño y la versión valen.
- No sustituye a XInput: el mando sigue saliendo también como mando de Xbox 360.

La cabecera es `src/anylink_emu_api.h`. Es C, no depende de nada y se puede copiar tal cual (GPL-3.0-or-later). Un proyecto con otra licencia puede escribir la suya con las tablas de este documento.

## Ejemplo

```c
#include <xtl.h>
#include <string.h>
#include "anylink_emu_api.h"

/* Las exporta xboxkrnl. */
LONG __stdcall XexGetModuleHandle(const char* name, HANDLE* module);
LONG __stdcall XexGetProcedureAddress(HANDLE module, DWORD ordinal, void* address);

typedef unsigned long (__stdcall *GetEmuPadsFn)(struct AnyLinkEmuPads* out, unsigned long size);
static GetEmuPadsFn g_getPads;

/* Una vez, al arrancar. 0 = no hay AnyLink o es anterior: usa XInput como siempre. */
int AnyLinkPads_Init(void)
{
    static const char* const names[] = {
        "AnyLink360.xex", "AnyLink360_RGH.xex", "AnyLink360_XeUnshackle.xex"
    };
    HANDLE module = NULL;
    int i;
    for (i = 0; i < 3; ++i) {
        if (XexGetModuleHandle(names[i], &module) == 0 && module != NULL) break;
        module = NULL;
    }
    if (module == NULL) return 0;
    return XexGetProcedureAddress(module, ANYLINK_EMU_ORDINAL, &g_getPads) == 0 && g_getPads != NULL;
}

/* Una vez por fotograma. */
void AnyLinkPads_Read(void)
{
    struct AnyLinkEmuPads pads;
    int i;

    if (g_getPads == NULL) return;
    memset(&pads, 0, sizeof(pads));
    pads.structSize = sizeof(pads);
    pads.version = ANYLINK_EMU_VERSION;
    if (!g_getPads(&pads, sizeof(pads)) || pads.magic != ANYLINK_EMU_MAGIC) return;

    for (i = 0; i < ANYLINK_EMU_PLAYERS; ++i) {
        const struct AnyLinkEmuPad* p = &pads.pad[i];
        if (p->kind == ANYLINK_EMU_NONE) continue;    /* este jugador: XInput */

        if (p->kind == ANYLINK_EMU_WII) {
            if (p->buttons & ANYLINK_EMU_WM_A) { /* boton A del Wii Remote */ }
            if (p->flags & ANYLINK_EMU_ACCEL) {
                /* 1000 = 1 g. Quieto y boca arriba: X 0, Y 0, Z 1000. */
                short x = p->accelMg[0], y = p->accelMg[1], z = p->accelMg[2];
                (void)x; (void)y; (void)z;
            }
            if (p->ext == ANYLINK_EMU_EXT_NUNCHUK) {
                if (p->buttons & ANYLINK_EMU_Z) { /* Z del Nunchuk; stick en lx, ly */ }
            }
        } else if (p->kind == ANYLINK_EMU_GAMECUBE) {
            if (p->buttons & ANYLINK_EMU_PLUS) { /* START; C-stick en rx, ry; L y R en lt, rt */ }
        }
    }
}
```

## Cabecera

| Campo | Al llamar | Al volver |
|---|---|---|
| `magic` | da igual | `0x414C454D` |
| `structSize` | `sizeof` de tu estructura | bytes escritos (320) |
| `version` | la que conoces, desde 1 | la que se sirve |
| `updates` | da igual | sube con cada lectura nueva de cualquier mando |
| `pad[4]` | da igual | un jugador cada uno, 76 bytes |

El segundo argumento es otra vez el `sizeof`. Devuelve 1 si rellenó la estructura. **Si devuelve 0, no se ha escrito nada.**

El jugador es el mismo que en XInput.

## Cada mando

| Campo | Contenido |
|---|---|
| `kind` | 0 ninguno, 1 Wii Remote, 2 Wii U Pro, 3 GameCube |
| `ext` | 0 sin identificar, 1 ninguna, 2 Nunchuk, 3 Classic, 4 Classic Pro, 5 Wii U Pro, 6 otra (sin datos) |
| `flags` | qué campos traen datos; ver abajo |
| `buttons` | un bit por botón, `ANYLINK_EMU_*` |
| `lx` `ly` `rx` `ry` | −32767 a 32767; Y positiva hacia arriba |
| `lt` `rt` | 0 a 255 |
| `battery` | 0 a 100; 255 = no se sabe |
| `accelRaw`, `extAccelRaw` | acelerómetro del mando y del Nunchuk, 10 bits, sin tocar |
| `accelMg`, `extAccelMg` | lo mismo en milésimas de g |
| `motionPlus`, `ir` | reservados: siempre 0 en la versión 1 |

| Bit de `flags` | Significado |
|---|---|
| `0x01` | hay acelerómetro del mando |
| `0x02` | hay acelerómetro del Nunchuk |
| `0x04`, `0x10` | esas milésimas de g usan la calibración de ese mando; sin el bit, valores típicos |
| `0x08` | WaveBird |
| `0x20`, `0x40` | reservados para MotionPlus e infrarrojos |

- `ANYLINK_EMU_WM_*` son los botones del propio Wii Remote, con la cruceta como si estuviera vertical. Los demás son de la extensión, del Wii U Pro o de GameCube.
- Los sticks ya vienen centrados. Aplica tu propia zona muerta.
- Ejes del Wii Remote boca arriba: X hacia la izquierda, Y hacia la base, Z hacia arriba.

## Garantías

- **Copia coherente.** Cada mando sale entero, de un solo informe, aunque llegue otro mientras se lee.
- **No espera** a ningún hilo ni al mando.
- Llámala desde un hilo normal de tu programa, no desde una interrupción ni una DPC.
- El mapeo del usuario y los modos Xbox y Emulador no cambian estos datos.
- **Versiones.** Los campos no cambian de sitio ni de significado. Una versión nueva añade al final y sigue aceptando el tamaño de la 1. Comprueba `flags`, no la versión, para saber si hay un dato.

## Si solo usas XInput

También vale. AnyLink puede hacer que los botones de Wii y GameCube coincidan con tu mapa por defecto con un perfil para tu Title ID: ver "Modos" en [MANDOS_WII_GC.md](MANDOS_WII_GC.md).
