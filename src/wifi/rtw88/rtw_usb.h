// SPDX-License-Identifier: BSD-3-Clause
/* Copyright(c) 2018-2019  Realtek Corporation
 */
/* Modificado para AnyLink 360: portado de rtw88 (usb.h, commit f1dd7c3a5b87) a C++03,
 * consola big-endian y un solo hilo, sin mac80211. De la doble licencia del
 * original se usa BSD-3-Clause; ver third_party/licenses/BSD-3-Clause-rtw88.txt.
 */

#ifndef __RTW_USB_H_
#define __RTW_USB_H_

#include "rtw_main.h"

#define RTW_USB_CMD_READ		0xc0
#define RTW_USB_CMD_WRITE		0x40
#define RTW_USB_CMD_REQ			0x05

/* El original pide bufers de 32 KB y agrupa hasta 5 paginas de 4 KB; aqui, 20 KB
 * y 2 paginas: tras pasar el umbral aun puede entrar una trama entera.
 */
#define RTW_USB_RX_BYTES		20480
#define RTW_USB_RX_AGG_PAGES		0x2
/* descriptor + trozo de firmware (0x1000) + relleno */
#define RTW_USB_TX_BYTES		4608
#define RTW_USB_BULK_SZ			512
#define RTW_USB_EP_MAX			4
#define RTW_USB_NO_EP			0xff

/* Tras estas transferencias de control fallidas seguidas, el adaptador se da
 * por perdido: cada espera del arranque terminaria agotando su plazo.
 */
#define RTW_USB_MAX_ERRORS		8

/* Lo que pone la consola (rtw_wifi.cpp) o la prueba. Todo se llama desde el
 * hilo del Wi-Fi.
 */
struct rtw_usb_io {
	/* transferencia de control de proveedor, sincrona y con plazo */
	bool (*control)(void *ctx, bool in, u16 addr, u8 *buf, u16 len);
	/* envio bulk: descriptor, trama y pad bytes a cero; ep es el orden de la
	 * salida (0-3). Copia los datos antes de volver. false si no hay hueco.
	 */
	bool (*bulk_out)(void *ctx, u8 ep, const u8 *desc, u32 desc_len,
			 const u8 *data, u32 len, u32 pad);
	/* pasa por rtw_usb_rx_buffer(..., true, ...) lo recibido y no procesado */
	void (*pump_c2h)(void *ctx);
	bool (*gone)(void *ctx);
};

/* bulkout_num: salidas bulk que tiene la interfaz */
bool rtw_usb_init(struct rtw_dev *rtwdev, const struct rtw_usb_io *io, void *ctx,
		  u8 bulkout_num);
void rtw_usb_phy_cfg(struct rtw_dev *rtwdev);
bool rtw_usb_tx(struct rtw_dev *rtwdev, struct rtw_tx_pkt_info *pkt_info,
		const u8 *data);

/* Recorre un bufer agregado. Entrega cada trama a rx() y cada C2H al manejador.
 * Con c2h_only solo atiende las respuestas del Bluetooth que rtw_coex.cpp espera
 * en el sitio, las marca como atendidas y deja lo demas para la pasada normal:
 * atender aqui otros C2H reentraria en la coexistencia.
 */
typedef void (*rtw_usb_rx_fn)(void *ctx, struct rtw_rx_pkt_stat *stat, u8 *frame);
void rtw_usb_rx_buffer(struct rtw_dev *rtwdev, u8 *buf, u32 len, bool c2h_only,
		       rtw_usb_rx_fn rx, void *ctx);

#endif
