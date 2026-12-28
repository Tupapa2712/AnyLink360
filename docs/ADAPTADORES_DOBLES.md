# Adaptadores dobles: Wi-Fi y Bluetooth a la vez

**Ninguno se ha probado en una consola.** "Sí" quiere decir que está en el código y que las pruebas del PC pasan. Si pruebas uno, manda `AnyLink360.log`.

## Tabla rápida

| Adaptador | Wi-Fi | Bluetooth | Los dos a la vez |
|---|:---:|:---:|:---:|
| AIC8800D80 con Bluetooth | sí | sí | sí |
| Realtek RTL8821CU, RTL8822BU, RTL8822CU y RTL8821AU, si traen Bluetooth | sí | sí | sí |
| MediaTek MT7921AU, si trae Bluetooth | sí | sí | sí |
| MediaTek MT7632U | sí | no | no |
| Realtek RTL8811CU, RTL8811AU y RTL8812AU; MediaTek MT7612U | sí | no tienen | — |
| Otros AIC8800 (DC, DW, D80N, D80X2), MediaTek MT7902 | no | se intenta, sin garantía | no |
| Intel, Broadcom, Qualcomm | no | según el modelo | no |

**El nombre del chip no basta.** Muchos adaptadores con estos chips se venden solo con Wi-Fi. Lo dice el log: `combo Bluetooth + Wi-Fi` o `solo Wi-Fi`.

## Qué necesitas

1. La carpeta `firmware` completa del paquete, con sus subcarpetas `wifi` y `aic8800`. El Manager la instala.
2. Para el Bluetooth, nada más: funciona igual con `wifi=0`.
3. Para el Wi-Fi, `wifi=1` y elegir la red en el Manager.
4. Si puedes, conéctalo directo a la consola. Un hub o un cable largo dan menos corriente.

Solo se usan los dos canales de **un** adaptador doble a la vez.

## Si no va

| Qué ves | Qué hacer |
|---|---|
| Aparece como CD o memoria USB | Deja `usb_modeswitch=1`. AnyLink lo cambia solo, también con `wifi=0`. La excepción es `0E8D:2870`, que no tiene Bluetooth y espera a `wifi=1`. |
| `FIRMWARE MISSING: archivo` | Instala el firmware desde el Manager, o copia ese archivo a la carpeta `firmware`, y vuelve a enchufar. |
| `sin mapeo de firmware` | El chip MediaTek no es de los conocidos. AnyLink no le envía nada. Manda el log. |
| `[USB-ID] Adaptador que AnyLink no reconoce` | Manda esas líneas: llevan VID:PID, clase, interfaces y endpoints, sin datos personales. |
| El Wi-Fi se corta unos segundos | Si sale `tambien lleva el Wi-Fi`, el Bluetooth ha tenido que reiniciar el adaptador. El Wi-Fi vuelve solo. |

## Cómo se decide

- **Qué es Bluetooth:** la interfaz estándar E0/01/01, sea cual sea el VID:PID. También FF/01/01 en las marcas con Broadcom de btusb: `105B`, `0BB4`, `0489`, `04CA`, `0A5C`, `0B05`, `050D`, `13D3`, `413C` y `0930`.
- **Realtek:** el archivo sale de la versión que contesta su ROM.
- **MediaTek:** el fabricante `0E8D` y las marcas de abajo. El archivo sale del chip y la versión que se leen de sus registros.
- **Broadcom:** por su respuesta y su VID:PID. Si falta el `.hcd`, las demás marcas siguen con lo que trae el chip; `0A5C` avisa.
- **Los demás:** se intentan como Bluetooth genérico. A un chip sin identificar no se le envía ninguna orden de fabricante.
- **Clones de CSR `0A12:0001`:** se reconocen por su versión y no se les envía la orden que cuelga a algunos.
- **Reparto:** cada lado abre solo su interfaz. El Bluetooth arranca primero. Las peticiones de control van de una en una. Si el Bluetooth reinicia el adaptador, antes avisa al Wi-Fi, que cierra y vuelve después.

## VID:PID y fuentes

"Bluetooth" es lo que ocurre **si** el adaptador trae esa interfaz.

| Chip | VID:PID | Wi-Fi | Bluetooth | Fuente |
|---|---|:---:|---|---|
| AIC8800D80 | `A69C:8D80` (al arrancar), `A69C:8D81`, `368B:8D81` | sí | sí, firmware en `aic8800` | aic8800 de Radxa, guía de Olimex |
| AIC8800D80 solo Wi-Fi | `A69C:8D83` | sí | no tiene | guía de Olimex |
| RTL8821CU / 8811CU | `0BDA:2006`, `0BDA:8731`, `0BDA:8811`, `0BDA:B820`, `0BDA:B82B`, `0BDA:C80C`, `0BDA:C811`, `0BDA:C820`, `0BDA:C821`, `0BDA:C82A`, `0BDA:C82B`, `2001:331D`, `2C4E:0105`, `7392:C811`, `7392:D811` | sí | `rtl8821c_fw.bin` | rtw88 `rtw8821cu.c`; btusb |
| RTL8822BU / 8812BU | `0BDA:B812`, `0BDA:B82C`, `0BDA:2102`, `7392:B822`, `7392:C822`, `7392:D822`, `7392:E822`, `7392:F822`, `0BDA:B81A`, `0B05:1841`, `0B05:184C`, `0B05:19AA`, `0B05:1870`, `0B05:1874`, `2001:331E`, `2001:331C`, `2001:331F`, `13B1:0043`, `13B1:0045`, `2357:012D`, `2357:0138`, `2357:0115`, `2357:012E`, `2357:0116`, `2357:0117`, `0846:9055`, `0E66:0025`, `04CA:8602`, `20F4:808A`, `20F4:805A`, `056E:4011`, `2C4E:0107`, `2C4E:010A`, `2001:3322`, `0411:03D1`, `0411:03D0` | sí | `rtl8822b_fw.bin` | rtw88 `rtw8822bu.c`; btusb |
| RTL8822CU | `0BDA:C82C`, `0BDA:C812`, `0BDA:C82E`, `0BDA:D820`, `0BDA:D82B`, `2001:3329` (`13B1:0043` figura en las dos listas de rtw88) | sí | `rtl8822cu_fw.bin` | rtw88 `rtw8822cu.c`; btusb |
| RTL8821AU / 8811AU | `0BDA:0811`, `0BDA:0820`, `0BDA:0821`, `0BDA:8822`, `0BDA:0823`, `0BDA:A811`, `0411:0242`, `0411:029B`, `04BB:0953`, `056E:4007`, `056E:400E`, `056E:400F`, `0846:9052`, `0E66:0023`, `2001:3314`, `2001:3318`, `2019:AB32`, `20F4:804B`, `2357:011E`, `2357:011F`, `2357:0120`, `3823:6249`, `7392:A811`, `7392:A812`, `7392:A813`, `7392:B611` | sí | `rtl8821a_fw.bin` | rtw88 `rtw8821au.c`; btusb |
| RTL8812AU | `0BDA:8812`, `0BDA:881A`, `0BDA:881B`, `0BDA:881C`, `0409:0408`, `0411:025D`, `04BB:0952`, `050D:1106`, `050D:1109`, `0586:3426`, `0789:016E`, `07B8:8812`, `0846:9051`, `0B05:17D2`, `0DF6:0074`, `0E66:0022`, `1058:0632`, `13B1:003F`, `148F:9097`, `1740:0100`, `2001:330E`, `2001:3313`, `2001:3315`, `2001:3316`, `2019:AB30`, `20F4:805B`, `2357:0101`, `2357:0103`, `2357:010D`, `2357:010E`, `2357:010F`, `2357:0122`, `2604:0012`, `7392:A822` | sí | no tiene | rtw88 `rtw8812au.c` |
| MT7921AU | `0E8D:7961`, `3574:6211`, `0846:9060`, `0846:9065`, `35BC:0107` | sí | `BT_RAM_CODE_MT7961_1_2_hdr.bin` o `..._1a_2_hdr.bin`, según el chip | mt76 `mt7921/usb.c`; btusb solo confirma `0E8D` |
| MT7612U / MT7632U | `0B05:1833`, `0B05:17EB`, `0B05:180B`, `0E8D:7612`, `057C:8503`, `7392:B711`, `056E:400A`, `0E8D:7632`, `0471:2126`, `0471:7600`, `2C4E:0103`, `0846:9014`, `0846:9053`, `2357:0137` | sí | no: ni btusb ni btmtk dicen cómo cargarlo | mt76 `mt76x2/usb.c` |
| MT7902 | `0E8D:7902` | no | `BT_RAM_CODE_MT7902_1_1_hdr.bin` | mt76 `mt7921/usb.c`, btmtk |
| Otros AIC8800 | `368B:8871`, `A69C:88DC`, `368B:8870`, `A69C:88DD`, `368B:8D45`, `368B:8D46`, `368B:8D47`, `368B:8D48`, `368B:8D49`, `368B:8D4A`, `368B:8D90`, `368B:8D91`, `368B:8D92`, `368B:8D99`, `A69C:8800`, `A69C:8801`, `A69C:8D41` | no | se intenta como genérico | aic8800 de Radxa |

**En modo CD:** `A69C:5721`, `A69C:5723`, `A69C:5724`, `368B:8D81`, `1111:1111` (solo si se confirma por otro medio) y `0BDA:1A2B` se cambian siempre; `0E8D:2870`, con `wifi=1`.

**Bluetooth MediaTek de otras marcas** (81 VID:PID de btusb; son sobre todo tarjetas de portátil): `043E:3109`, `043E:310C`, `0489:E0C8`, `0489:E0CD`, `0489:E0D8`, `0489:E0D9`, `0489:E0E0`, `0489:E0E2`, `0489:E0E4`, `0489:E0F1`, `0489:E0F2`, `0489:E0F5`, `0489:E0F6`, `0489:E0FA`, `0489:E102`, `0489:E10F`, `0489:E110`, `0489:E111`, `0489:E113`, `0489:E116`, `0489:E118`, `0489:E11D`, `0489:E11E`, `0489:E124`, `0489:E134`, `0489:E135`, `0489:E139`, `0489:E13A`, `0489:E14E`, `0489:E14F`, `0489:E150`, `0489:E151`, `0489:E152`, `0489:E153`, `0489:E156`, `0489:E158`, `0489:E170`, `0489:E174`, `04CA:3801`, `04CA:3802`, `04CA:3804`, `04CA:3807`, `04CA:38E4`, `13D3:3560`, `13D3:3563`, `13D3:3564`, `13D3:3567`, `13D3:3568`, `13D3:3576`, `13D3:3578`, `13D3:3579`, `13D3:3580`, `13D3:3583`, `13D3:3584`, `13D3:3585`, `13D3:3588`, `13D3:3594`, `13D3:3596`, `13D3:3602`, `13D3:3603`, `13D3:3604`, `13D3:3605`, `13D3:3606`, `13D3:3607`, `13D3:3608`, `13D3:3609`, `13D3:3610`, `13D3:3613`, `13D3:3614`, `13D3:3615`, `13D3:3620`, `13D3:3621`, `13D3:3622`, `13D3:3625`, `13D3:3627`, `13D3:3628`, `13D3:3630`, `13D3:3631`, `13D3:3633`, `2C7C:7009`, `35F5:7922`.

Commits leídos: rtw88 `f1dd7c3a5b87`, mt76 `ddead0a725de`, Linux `a79543c10b20` (`drivers/bluetooth/btusb_main.c`, `btrtl.c`, `btmtk.c`), aic8800 `d0b8883ce132`. Las tablas del código son `src/wifi/wifi_device_db.h` y `src/bt_chipset_mediatek.cpp`.

## Lo que falta

- **Todo está sin verificar en consola.**
- **MT7921AU:** `3574:6211`, `0846:9060`, `0846:9065` y `35BC:0107` no están en btusb. Puede que se vendan sin Bluetooth.
- **MT7632U:** no hay fuente pública del arranque de su Bluetooth.
- **MT7935 y MT6639:** el primero necesita una carga distinta que no está hecha; del segundo no va el archivo en el paquete y el aviso dice su nombre.
- **Otros AIC8800:** cargan parches por otro camino que no está hecho.
- Si el chip MediaTek se queda a medias en la carga, hay que desenchufarlo: btmtk sabe reiniciarlo por dentro y AnyLink no.
