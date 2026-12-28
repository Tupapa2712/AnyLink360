// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// QR del informe: el mayor que se lee en la pantalla que haya. Se recorta el texto, no el
// tamano del modulo. Lo decodifica de verdad tests\host\test_report.cpp.

#include "report_builder.h"
#include "../third_party/qrcodegen/qrcodegen.h"

static const int kReportQrQuiet = 4;        // margen, en modulos por lado
static const int kReportQrModulePx = 4;     // menos no lo enfoca un movil en una tele SD
static const int kReportQrMinVersion = 10;  // con menos no cabe ni la cabecera y poco mas

// Version mas alta que entra en un cuadrado de side pixeles; 0 si no cabe un QR util.
inline int Report_QrVersion(int side) {
    const int modules = side / kReportQrModulePx - 2 * kReportQrQuiet;
    const int version = (modules - 17) / 4;
    if (version < kReportQrMinVersion) return 0;
    return version > qrcodegen_VERSION_MAX ? qrcodegen_VERSION_MAX : version;
}

// tmp y qr: qrcodegen_BUFFER_LEN_MAX bytes. text recibe lo que lleva el codigo.
// Devuelve los modulos por lado, sin margen, o 0.
inline int Report_MakeQr(const ReportInput& in, int side, char* text, size_t cap, unsigned char* tmp, unsigned char* qr) {
    const int version = Report_QrVersion(side);
    if (version == 0) return 0;
    ReportLimits lim = kReportQr;
    for (; lim.bytes >= 200u; lim.bytes -= 16u) {
        if (Report_Build(in, lim, text, cap) == 0u) return 0;
        if (qrcodegen_encodeText(text, tmp, qr, qrcodegen_Ecc_LOW, qrcodegen_VERSION_MIN, version,
                                 qrcodegen_Mask_AUTO, true)) return qrcodegen_getSize(qr);
    }
    return 0;
}
