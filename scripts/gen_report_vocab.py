#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Genera manager/report_vocab.h: palabras de los mensajes LogError de src/ y de las lineas
# de estado que tambien van en el informe (ver Report_LogKind).
# El informe de problema solo conserva estas palabras.
# Uso (desde la raiz): python scripts/gen_report_vocab.py
import glob, io, re

words = set()
for path in sorted(glob.glob('src/**/*.cpp', recursive=True) + glob.glob('src/**/*.h', recursive=True)):
    text = io.open(path, encoding='utf-8', errors='replace').read()
    heads = r'LogError\s*\(\s*'
    # Los modulos puros del Wi-Fi escriben sus errores con funciones propias.
    if re.search(r'wifi_link\.cpp|wifi_core\.cpp|aic_wifi\.cpp', path):
        heads = r'(?:LogError\s*\(\s*|\bLog\(\w+, true,\s*|\bFail\(\w+,\s*|\breturn )'
    if re.search(r'rtw88|wifi_usb_port', path):
        heads = (r'(?:LogError\s*\(\s*|\brtw_err\(\w+,\s*|\bLog\(\w+, true,\s*|\bWifiPort_Log\(true,\s*|'
                 r'\breturn |\bbad = )')
    if 'mt76' in path:
        heads = (r'(?:LogError\s*\(\s*|\bmt76_log\([^,]*, true,\s*|\bLog\(\w+, true,\s*|\bWifiPort_Log\(true,\s*|'
                 r'\breturn |\bwhy = )')
    heads = r'(?:' + heads + r'|LogInfo\s*\(\s*(?="\[(?:DIAG-EXIT|CLOUD-BC|ARRANQUE|DIAG-NEWDEV|NUBE|DASH)\])'
    if re.search(r'health_policy|cloud_exit_policy', path):
        heads += r'|_snprintf\(out, cap - 1u,\s*'
    heads += ')'
    # [DIAG-NEWDEV]: el texto se monta por trozos, y dice que firmware se pidio.
    if re.search(r'new_device\.cpp', path):
        heads = r'(?:' + heads + r'|(?<!include )(?="))'
    # [NUBE] y [DASH] se montan con estos textos.
    if re.search(r'cloud_compat_policy|boot_profile|hook_share|dash_detect', path):
        heads = r'(?:' + heads + r'|(?<!include )(?="))'
    if re.search(r'bt_chipset', path):
        heads = r'(?:' + heads + r'|(?="[A-Za-z0-9_%-]+\.(?:bin|hcd|sfi)"))'
    # Familia del chip, tal como sale en esa linea.
    if re.search(r'bt_chipset_db\.cpp', path):
        words.update(w.lower() for w in re.findall(r'return "([A-Za-z]+)";', text))
    for call in re.finditer(heads + r'((?:"(?:[^"\\\n]|\\.)*"\s*)+)', text):
        fmt = ''.join(re.findall(r'"((?:[^"\\\n]|\\.)*)"', call.group(1)))
        fmt = re.sub(r'%[-+ #0-9.*]*(?:hh|h|ll|l|I64|z)?[a-zA-Z%]', ' ', fmt)
        fmt = re.sub(r'\\.', ' ', fmt)
        for w in re.findall(r'[A-Za-z0-9_]+', fmt):
            if 2 <= len(w) <= 32 and re.search(r'[G-Zg-z]', w):
                words.add(w.lower())

with io.open('manager/report_vocab.h', 'w', encoding='ascii', newline='\r\n') as out:
    out.write('// SPDX-License-Identifier: GPL-3.0-or-later\n// Generado por scripts/gen_report_vocab.py. No editar a mano.\n#pragma once\n\n')
    out.write('static const char* const kReportVocab[] = {\n')
    for w in sorted(words):
        out.write('    "%s",\n' % w)
    out.write('};\nstatic const int kReportVocabCount = static_cast<int>(sizeof(kReportVocab) / sizeof(kReportVocab[0]));\n')
print(len(words), 'palabras')
