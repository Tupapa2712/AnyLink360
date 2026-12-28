/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef ANYLINK_EMU_API_H
#define ANYLINK_EMU_API_H

/* API nativa para emuladores: mandos de Wii y GameCube sin traducir, por jugador.
   Solo lectura. Uso, garantias y ejemplo en C: docs\API_EMULADORES.md. */

#define ANYLINK_EMU_ORDINAL     93
#define ANYLINK_EMU_MAGIC       0x414C454Du  /* 'ALEM' */
#define ANYLINK_EMU_VERSION     1u
#define ANYLINK_EMU_PLAYERS     4

/* kind */
#define ANYLINK_EMU_NONE        0
#define ANYLINK_EMU_WII         1
#define ANYLINK_EMU_WIIU_PRO    2
#define ANYLINK_EMU_GAMECUBE    3

/* ext */
#define ANYLINK_EMU_EXT_PENDING     0   /* aun sin identificar */
#define ANYLINK_EMU_EXT_NONE        1
#define ANYLINK_EMU_EXT_NUNCHUK     2
#define ANYLINK_EMU_EXT_CLASSIC     3
#define ANYLINK_EMU_EXT_CLASSIC_PRO 4
#define ANYLINK_EMU_EXT_WIIU_PRO    5
#define ANYLINK_EMU_EXT_OTHER       6   /* conectada, sin decodificador */

/* flags */
#define ANYLINK_EMU_ACCEL           0x01u
#define ANYLINK_EMU_EXT_ACCEL       0x02u
#define ANYLINK_EMU_ACCEL_CAL       0x04u   /* mg con la calibracion del mando */
#define ANYLINK_EMU_WIRELESS        0x08u   /* WaveBird */
#define ANYLINK_EMU_EXT_ACCEL_CAL   0x10u
#define ANYLINK_EMU_MOTIONPLUS      0x20u   /* reservado: la version 1 no lo activa */
#define ANYLINK_EMU_IR              0x40u   /* reservado: la version 1 no lo activa */

/* buttons: bit n */
#define ANYLINK_EMU_WM_UP      (1u << 0)
#define ANYLINK_EMU_WM_DOWN    (1u << 1)
#define ANYLINK_EMU_WM_LEFT    (1u << 2)
#define ANYLINK_EMU_WM_RIGHT   (1u << 3)
#define ANYLINK_EMU_WM_A       (1u << 4)
#define ANYLINK_EMU_WM_B       (1u << 5)
#define ANYLINK_EMU_WM_1       (1u << 6)
#define ANYLINK_EMU_WM_2       (1u << 7)
#define ANYLINK_EMU_WM_MINUS   (1u << 8)
#define ANYLINK_EMU_WM_PLUS    (1u << 9)
#define ANYLINK_EMU_WM_HOME    (1u << 10)
/* Classic, Wii U Pro y GameCube (START = PLUS); C y Z tambien del Nunchuk */
#define ANYLINK_EMU_UP         (1u << 11)
#define ANYLINK_EMU_DOWN       (1u << 12)
#define ANYLINK_EMU_LEFT       (1u << 13)
#define ANYLINK_EMU_RIGHT      (1u << 14)
#define ANYLINK_EMU_A          (1u << 15)
#define ANYLINK_EMU_B          (1u << 16)
#define ANYLINK_EMU_X          (1u << 17)
#define ANYLINK_EMU_Y          (1u << 18)
#define ANYLINK_EMU_MINUS      (1u << 19)
#define ANYLINK_EMU_PLUS       (1u << 20)
#define ANYLINK_EMU_HOME       (1u << 21)
#define ANYLINK_EMU_L          (1u << 22)
#define ANYLINK_EMU_R          (1u << 23)
#define ANYLINK_EMU_ZL         (1u << 24)
#define ANYLINK_EMU_ZR         (1u << 25)
#define ANYLINK_EMU_L3         (1u << 26)
#define ANYLINK_EMU_R3         (1u << 27)
#define ANYLINK_EMU_C          (1u << 28)
#define ANYLINK_EMU_Z          (1u << 29)

#pragma pack(push, 4)
struct AnyLinkEmuPad {
    unsigned int   kind;           /* 0 = este jugador no usa un mando de Wii o GameCube */
    unsigned int   ext;
    unsigned int   flags;
    unsigned int   buttons;
    short          lx, ly, rx, ry; /* -32767..32767, Y positiva hacia arriba */
    unsigned char  lt, rt;         /* 0..255 */
    unsigned char  battery;        /* 0..100, 255 = no se sabe */
    unsigned char  reserved0;
    unsigned short accelRaw[3];    /* 10 bits */
    unsigned short extAccelRaw[3];
    short          accelMg[3];     /* milesimas de g */
    short          extAccelMg[3];
    short          motionPlus[3];  /* reservado, 0 */
    short          ir[4][2];       /* reservado, 0 */
    short          reserved1;
};

struct AnyLinkEmuPads {
    unsigned int magic;       /* lo pone AnyLink */
    unsigned int structSize;  /* entrada: sizeof del llamador; salida: bytes escritos */
    unsigned int version;     /* entrada: version que conoce el llamador; salida: la servida */
    unsigned int updates;     /* sube con cada lectura nueva de cualquier mando */
    struct AnyLinkEmuPad pad[ANYLINK_EMU_PLAYERS];
};
#pragma pack(pop)

#ifdef __cplusplus
extern "C" {
#endif
/* 1 = relleno. 0 = puntero, tamano o version no validos: no se escribe nada. */
unsigned long __stdcall AnyLink360_GetEmuPads(struct AnyLinkEmuPads* out, unsigned long size);
#ifdef __cplusplus
}
#endif

#endif
