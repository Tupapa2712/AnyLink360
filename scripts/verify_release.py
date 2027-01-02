#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Verifica un paquete local de AnyLink 360. Solo lee; no escribe nada.

Uso (desde la raiz del proyecto, con el paquete ya generado):
    python scripts/verify_release.py
    python scripts/verify_release.py --dist <carpeta>   # otra copia del paquete
    python scripts/verify_release.py --dist <carpeta> --test-package
        Carpeta de pruebas para la consola: ademas exige las guias (TEST_DOCS) y la
        carpeta firmware\\ identica a la del repositorio, con SHA256SUMS de todo.
Termina con FAILS=N y codigo de salida 1 si N > 0.
"""
import argparse
import hashlib
import io
import json
import os
import re
import struct
import subprocess
import sys
import zipfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
VERSION = "6.2.0"
BASE_ADDRESS = 0x91D00000
ID_RE = re.compile(rb"\d{8}-\d{4}\+[0-9a-f]{8}")

PLUGINS = ["AnyLink360_RGH.xex", "AnyLink360_RGH_JTAG.xex",
           "AnyLink360_XeUnshackle.xex", "AnyLink360_PeerPressure.xex"]
MANAGER = "AnyLink360_Manager.xex"
MANAGER_ZIP = "AnyLink360_Manager_v6.2.zip"
INSTALLER = "AnyLink360_Installer.exe"
DIST_FILES = set(PLUGINS) | {MANAGER, MANAGER_ZIP, INSTALLER,
                             "AnyLink360_assets.pack", "AnyLink360_firmware.pack",
                             "AnyLink360_licenses.pack", "update_manifest.json",
                             "firmware.txt", "update.txt", "SHA256SUMS.txt"}

# guia de la carpeta de pruebas -> origen que debe copiar byte a byte (None: propia del paquete)
TEST_DOCS = {"LEEME_INSTALACION.md": None, "PRUEBAS_Y_LOGS.md": None,
             "LICENSE_GPL-3.0.txt": "LICENSE", "MOUSEHOOK.md": "docs/6.0_MOUSEHOOK.md",
             "NOTICE_X360REMAPP.txt": "src/mousehook/NOTICE_X360REMAPP.txt"}

# ruta dentro de licenses\ -> origen en el repositorio
LICENSES = {
    "LICENSE": "LICENSE",
    "CREDITS.md": "CREDITS.md",
    "ampjack\\Apache-2.0.txt": "third_party/licenses/Apache-2.0.txt",
    "hostap\\BSD-3-Clause.txt": "third_party/licenses/BSD-3-Clause-hostap.txt",
    "rtw88\\BSD-3-Clause.txt": "third_party/licenses/BSD-3-Clause-rtw88.txt",
    "mt76\\BSD-3-Clause-Clear.txt": "third_party/licenses/BSD-3-Clause-Clear-mt76.txt",
    "SDL\\Zlib.txt": "third_party/licenses/Zlib-SDL.txt",
    "SDL_GameControllerDB\\Zlib.txt": "third_party/licenses/Zlib-SDL_GameControllerDB.txt",
    "firmware\\Realtek.txt": "third_party/licenses/firmware-Realtek.txt",
    "firmware\\Intel.txt": "third_party/licenses/firmware-Intel.txt",
    "firmware\\MediaTek.txt": "third_party/licenses/firmware-MediaTek.txt",
    "firmware\\Broadcom.txt": "third_party/licenses/firmware-Broadcom.txt",
    "mousehook\\LICENSE": "src/mousehook/LICENSE",
    "mousehook\\NOTICE_X360REMAPP.txt": "src/mousehook/NOTICE_X360REMAPP.txt",
    "ampjack\\LICENSE": "src/ampjack/LICENSE",
    "ampjack\\NOTICE": "src/ampjack/NOTICE",
    "ampjack\\PRESETS_CREDITS.txt": "src/ampjack/PRESETS_CREDITS.txt",
    "ampjack\\AMPJACK_NOTICE.txt": "AMPJACK_NOTICE.txt",
    "micro-ecc\\LICENSE.txt": "src/ampjack/micro-ecc/LICENSE.txt",
    "usb_enet\\LICENSE_GPL-2.0.txt": "src/usb_enet/LICENSE_GPL-2.0.txt",
    "xkelib\\LICENSE": "src/usb_enet/xkelib/LICENSE",
    "XboxTLS\\LICENSE": "third_party/XboxTLS/LICENSE",
    "qrcodegen\\LICENSE.txt": "third_party/qrcodegen/LICENSE.txt",
    "THIRD_PARTY_NOTICES.txt": "docs/THIRD_PARTY_NOTICES.txt",
}
# Paquete para la tienda de Omni 360: opcional, una sola carpeta con todo para instalar sin red.
# Lo genera scripts/make_omni360_zip.py desde la carpeta del paquete; ver docs/OMNI360_TIENDA.md.
OMNI_FOLDER = "AnyLink 360 Manager"
OMNI_ZIP = "AnyLink360-%s-omni360.zip" % VERSION
FATX_NAME_MAX = 42

# update_manifest.json: archivo -> (variante, papel)
MANIFEST_FILES = {
    "AnyLink360_RGH.xex": ("rgh", "plugin"), "AnyLink360_XeUnshackle.xex": ("xe", "plugin"),
    "AnyLink360_PeerPressure.xex": ("pp", "plugin"), "AnyLink360_Manager.xex": ("all", "manager"),
    "AnyLink360_firmware.pack": ("all", "firmware"), "AnyLink360_assets.pack": ("all", "assets"),
    "AnyLink360_licenses.pack": ("all", "licenses")}
SIGNATURE = "SHA256SUMS.sig"

ASSET_NAMES = ["GCFFFF3601.asset", "BKFFFF3601.asset", "GLFFFF3601.asset"]
SHOTS = "SSFFFF3601.asset"                       # capturas: van en el paquete solo si estan en el origen
if (ROOT / "aurora_assets" / SHOTS).exists():
    ASSET_NAMES.append(SHOTS)

# Ficheros que no pueden viajar en ningun paquete, salvo los de firmware\wifi
WIFI_RE = re.compile(r"(?i)(wi-?fi|wlan|802\.?11|rtw8[89]|rtl8188|rtl8192|rtl8812au|rtl8814|"
                     r"iwlwifi|wifi_ram|aic8800|fmacfw|fw_patch|fw_adid|carl9170|ath9k|wpa_supplicant)")
PRIVATE_NAME_RE = re.compile(
    r"(?i)(copilot_context|handoff|(^|[\\/])duet([\\/]|$)|\.log(\.old)?$|(^|[\\/])(config|kbm|remap|"
    r"launch|pploader|periph|dongle|title_gate|title_seen)\.ini$|ble_bonds|linkkeys|wii_calib|"
    r"device_report|xone_dongle|\.env$|\.pdb$|\.pem$|\.key$)")
# El usuario y las carpetas del PC se toman del propio equipo: no se escriben en el repositorio.
WIN_USER = os.environ.get("USERNAME") or Path.home().name
LOCAL_DIR = "\\".join(ROOT.parts[1:3])
SECRET_RES = [
    ("usuario de Windows", re.compile(rb"(?i)" + re.escape(WIN_USER.encode("utf-8")))),
    ("ruta local del proyecto", re.compile(
        rb"(?i)" + rb"[\\/]".join(re.escape(x.encode("utf-8")) for x in ROOT.parts[1:3]))),
    ("COPILOT_CONTEXT", re.compile(rb"COPILOT_CONTEXT")),
    ("token de GitHub", re.compile(rb"gh[pousr]_[A-Za-z0-9]{36}|github_pat_[A-Za-z0-9_]{40}")),
    ("clave privada", re.compile(rb"-----BEGIN [A-Z ]*PRIVATE KEY-----\s+[A-Za-z0-9+/]{40}")),
]

fails = 0
passes = 0


def check(ok, what, detail=""):
    global fails, passes
    if ok:
        passes += 1
        print("PASS  " + what)
    else:
        fails += 1
        print("FAIL  " + what + ((" -> " + detail) if detail else ""))
    return bool(ok)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def read(path):
    p = Path(path)
    return p.read_bytes() if p.is_file() else None


def xex_bases(data):
    """(ImageBaseAddress opcional, load_address de security info) de un XEX2."""
    if data[:4] != b"XEX2":
        return None
    sec, count = struct.unpack_from(">II", data, 0x10)
    base = None
    for i in range(count):
        key, value = struct.unpack_from(">II", data, 0x18 + 8 * i)
        if key == 0x00010201:
            base = value
    load = struct.unpack_from(">I", data, sec + 0x110)[0]
    return base, load


def parse_pack(data):
    if data[:8] != b"ALFWPACK":
        raise ValueError("sin magia ALFWPACK")
    version, count = struct.unpack_from("<II", data, 8)
    pos, out = 16, {}
    for _ in range(count):
        n = struct.unpack_from("<H", data, pos)[0]
        name = data[pos + 2:pos + 2 + n].decode("ascii")
        pos += 2 + n
        size = struct.unpack_from("<I", data, pos)[0]
        pos += 4
        if pos + size > len(data) or name in out:
            raise ValueError("entrada truncada o repetida: " + name)
        out[name] = data[pos:pos + size]
        pos += size
    if version != 1 or pos != len(data):
        raise ValueError("version o tamano final incorrectos")
    return out


def parse_kv(data):
    out = {}
    for line in data.decode("ascii").split("\r\n"):
        if line:
            key, _, value = line.partition("=")
            out[key] = value
    return out


def bundle_files(data):
    """Archivos de un .exe single-file de .NET: {nombre: bytes}."""
    sig = hashlib.sha256(b".net core bundle\n").digest()
    at = data.find(sig)
    if at < 8:
        raise ValueError("no es un bundle single-file")
    pos = struct.unpack_from("<q", data, at - 8)[0]

    def take(fmt):
        nonlocal pos
        value = struct.unpack_from("<" + fmt, data, pos)
        pos += struct.calcsize("<" + fmt)
        return value[0]

    def text():
        nonlocal pos
        n, shift = 0, 0
        while True:
            b = take("B")
            n |= (b & 0x7F) << shift
            shift += 7
            if not b & 0x80:
                break
        s = data[pos:pos + n].decode("utf-8")
        pos += n
        return s

    major, _minor, count = take("I"), take("I"), take("i")
    text()
    if major >= 2:
        pos += 40
    out = {}
    for _ in range(count):
        offset, size = take("q"), take("q")
        packed = take("q") if major >= 6 else 0
        take("B")
        name = text()
        if packed:
            blob = zlib.decompress(data[offset:offset + packed], -15)
        else:
            blob = data[offset:offset + size]
        if len(blob) != size:
            raise ValueError("tamano incorrecto en " + name)
        out[name] = blob
    return out


def manifest_problems(files, build_id):
    """Lista de fallos de update_manifest.json (vacia si esta bien)."""
    raw = files.get("update_manifest.json") or b""
    try:
        man = json.loads(raw.decode("ascii"))
        bad = [k for k, v in (("schema", 1), ("version", VERSION), ("build", build_id),
                              ("channel", "test" if "-" in VERSION else "stable")) if man.get(k) != v]
        if not re.fullmatch(r"\d+\.\d+\.\d+", man.get("min_version", "")):
            bad.append("min_version")
        got = {f["file"]: f for f in man["files"]}
        if len(got) != len(man["files"]) or set(got) != set(MANIFEST_FILES):
            bad.append("files")
        for name, (variant, role) in MANIFEST_FILES.items():
            data = files.get(name) or b""
            want = {"file": name, "variant": variant, "role": role, "size": len(data), "sha256": sha(data)}
            if not data or got.get(name) != want:
                bad.append(name)
    except (ValueError, KeyError, TypeError, AttributeError) as exc:
        return ["no se puede leer: %r" % exc]
    if len(raw) >= 16384:
        bad.append("pasa de 16 KB")
    return bad


def omni360_files(files):
    """{ruta con /: bytes} del .zip de Omni 360 a partir de los archivos de dist."""
    out = {"default.xex": files[MANAGER]}
    for n in (PLUGINS[0], PLUGINS[2], PLUGINS[3]):
        out[n] = files[n]
    for n, data in parse_pack(files["AnyLink360_firmware.pack"]).items():
        out["firmware/" + n] = data
    for n, data in parse_pack(files["AnyLink360_assets.pack"]).items():
        out[("aurora_assets/" if n in ASSET_NAMES else "") + n] = data
    for rel, src in LICENSES.items():
        out["licenses/" + rel.replace("\\", "/")] = read(ROOT / src)
    out["README.txt"] = read(ROOT / "docs" / "OMNI360_README.txt")
    return {OMNI_FOLDER + "/" + n: d for n, d in out.items()}


def omni360_problems(data, expected):
    """Lista de fallos del .zip de Omni 360 (vacia si esta bien)."""
    try:
        zf = zipfile.ZipFile(io.BytesIO(data))
        got = {i.orig_filename: zf.read(i) for i in zf.infolist()}
        repeated = len(zf.infolist()) != len({i.orig_filename.lower() for i in zf.infolist()})
    except (zipfile.BadZipFile, zlib.error, OSError) as exc:
        return ["no se puede leer: %s" % exc]
    bad = ["entradas repetidas"] if repeated else []
    tops = {n.split("/")[0] for n in got}
    if tops != {OMNI_FOLDER} or any("\\" in n for n in got):
        bad.append("no es una sola carpeta '%s': %s" % (OMNI_FOLDER, sorted(tops)[:4]))
    long_names = [p for n in got for p in n.split("/") if len(p) > FATX_NAME_MAX]
    if long_names:
        bad.append("nombres de mas de %d caracteres: %s" % (FATX_NAME_MAX, long_names))
    diff = sorted(n for n in set(got) | set(expected) if not expected.get(n) or got.get(n) != expected[n])
    if diff:
        bad.append("faltan, sobran o cambian: %s" % diff[:8])
    return bad


def scan(label, data, hits):
    for what, rx in SECRET_RES:
        wide = data[0::2] if data[1:200:2].count(0) > 60 else b""
        if rx.search(data) or (wide and rx.search(wide)):
            hits.append("%s: %s" % (label, what))
        # cadenas UTF-16LE (ensamblados .NET, recursos)
        elif what in ("usuario de Windows", "ruta local del proyecto", "COPILOT_CONTEXT"):
            low = data.lower()
            needle = {"usuario de Windows": WIN_USER.lower(),
                      "ruta local del proyecto": LOCAL_DIR.lower(),
                      "COPILOT_CONTEXT": "copilot_context"}[what]
            if needle.encode("utf-16-le") in low:
                hits.append("%s: %s (UTF-16)" % (label, what))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dist", default=str(ROOT / "dist" / ("v" + VERSION)))
    ap.add_argument("--baseline53", default=str(ROOT / "build" / "fase8" / "dist_v5.3.0_antes.txt"))
    ap.add_argument("--test-package", action="store_true")
    ap.add_argument("--work", help="carpeta work de package_release.ps1 -OutDir (payload e instalador)")
    args = ap.parse_args()
    dist = Path(args.dist).resolve()
    print("dist: %s" % dist)

    # --- build_id ---
    header = (ROOT / "src" / "build_id.h").read_text("ascii")
    m = re.search(r'ANYLINK_BUILD_ID\s+"([^"]+)"', header)
    build_id = m.group(1)
    print("build_id esperado: %s" % build_id)
    st = subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
                         str(ROOT / "scripts" / "stamp_build_id.ps1"), "-VerifyOnly"],
                        capture_output=True, text=True, errors="replace")
    check(st.returncode == 0, "el hash del build_id corresponde al fuente actual", st.stderr.strip()[:200])

    # --- version en la pantalla de instalacion del Manager, en todos los idiomas ---
    titles = re.findall(r'L"([^"]*)", // MT_INST_TITLE', (ROOT / "manager" / "i18n.cpp").read_text("utf-8"))
    short = "v" + ".".join(VERSION.split(".")[:2])
    check(len(titles) >= 9 and all(x.endswith(short) for x in titles), "titulo de instalacion del Manager con " + short, str(titles))

    # --- conjunto de archivos ---
    present = {p.name for p in dist.iterdir() if p.is_file()} if dist.is_dir() else set()
    present -= {OMNI_ZIP, SIGNATURE}
    expected_top = DIST_FILES | (set(TEST_DOCS) if args.test_package else set())
    check(present == expected_top, "dist contiene exactamente los %d archivos esperados" % len(expected_top),
          "faltan %s; sobran %s" % (sorted(expected_top - present), sorted(present - expected_top)))
    files = {n: read(dist / n) for n in present}
    # subcarpetas: ninguna, salvo firmware\\ en la carpeta de pruebas
    nested = {p.relative_to(dist).as_posix(): p.read_bytes()
              for p in dist.rglob("*") if p.is_file() and p.parent != dist} if dist.is_dir() else {}
    blank = b""

    # --- binarios ---
    for name in PLUGINS + [MANAGER]:
        data = files.get(name, blank)
        ids = set(ID_RE.findall(data))
        check(ids == {build_id.encode()}, "%s lleva solo el build_id esperado" % name, str(sorted(ids)))
        built = ROOT / "build" / ("AnyLink360Manager/default.xex" if name == MANAGER else name)
        check(read(built) == data, "%s es identico al compilado en build\\" % name)
    for name in PLUGINS:
        data = files.get(name, blank)
        bases = xex_bases(data) if len(data) > 0x200 else None
        check(bases == (BASE_ADDRESS, BASE_ADDRESS), "%s con base 0x91D00000" % name,
              "leido " + ", ".join("0x%08X" % (b or 0) for b in bases or ()))
    check(files.get(PLUGINS[0]) == files.get(PLUGINS[1]), "RGH y RGH_JTAG son identicos")
    check(len({sha(files.get(n, blank)) for n in PLUGINS[1:]}) == 3, "las tres variantes son distintas")

    # --- update.txt ---
    raw = files.get("update.txt", blank)
    check(raw.endswith(b"\r\n") and not raw.startswith(b"\xef\xbb\xbf")
          and raw.count(b"\r\n") == raw.count(b"\n"), "update.txt en ASCII con CRLF y sin BOM")
    upd = parse_kv(raw) if raw else {}
    check(upd.get("manifest") == "1" and upd.get("version") == VERSION, "update.txt: manifest=1 y version 6.2.0")
    check(upd.get("build") == build_id, "update.txt: build correcto", str(upd.get("build")))
    wanted = {"rgh": PLUGINS[0], "xe": PLUGINS[2], "pp": PLUGINS[3], "manager": MANAGER,
              "assets": "AnyLink360_assets.pack"}
    for key, name in wanted.items():
        check(upd.get(key) == name and upd.get("sha256_" + key) == sha(files.get(name, blank)),
              "update.txt: %s y su sha256" % key)

    # --- update_manifest.json ---
    bad = manifest_problems(files, build_id)
    check(not bad, "update_manifest.json: version, build y los %d archivos con su SHA-256" % len(MANIFEST_FILES), str(bad))
    print("NOTA  %s" % ("hay SHA256SUMS.sig: se comprueba con tools\\sign_release.ps1 -Verify"
                        if (dist / SIGNATURE).is_file() else "sin firma (SHA256SUMS.sig)"))

    # --- firmware AIC8800D80: en los paquetes, con su SHA-256; nunca en git ---
    aic = {}
    for line in (ROOT / "scripts" / "aic8800_fw.sha256").read_text("ascii").splitlines():
        if line.strip() and not line.startswith("#"):
            digest, size, name = line.split()
            data = read(ROOT / "firmware" / "aic8800" / name) or b""
            aic[name] = data
            check(len(data) == int(size) and sha(data) == digest, "firmware AIC8800 %s con su SHA-256" % name)
    check(len(aic) == 9, "la lista del firmware AIC8800 tiene 9 archivos")
    git = subprocess.run(["git", "-C", str(ROOT), "ls-files"], capture_output=True, text=True, errors="replace")
    tracked = [n for n in git.stdout.splitlines() if re.search(r"(?i)(fmacfw|fw_patch|fw_adid|aic[^/]*\.bin)", n)
               and n.lower().endswith(".bin")]
    check(git.returncode == 0 and not tracked, "ningun firmware AIC en git", str(tracked))

    # --- packs ---
    wifi_fw = {p.name for p in (ROOT / "firmware" / "wifi").iterdir()}
    fw_dir = {p.name: p.read_bytes()
              for d in (ROOT / "firmware", ROOT / "firmware" / "wifi") for p in d.iterdir()
              if p.suffix.lower() in (".bin", ".hcd", ".sfi", ".ddc", ".bseq")
              and not p.name.startswith(("xone_dongle", "FW_ACC"))}
    fw_dir.update(aic)
    fwm = parse_kv(files["firmware.txt"]) if files.get("firmware.txt") else {}
    fwp = files.get("AnyLink360_firmware.pack", blank)
    check(fwm.get("sha256_pack") == sha(fwp) and fwm.get("size_pack") == str(len(fwp))
          and fwm.get("files") == str(len(fw_dir)), "firmware.txt: sha256, tamano y numero de archivos")
    packs = {}
    for pname in ("AnyLink360_firmware.pack", "AnyLink360_assets.pack", "AnyLink360_licenses.pack"):
        try:
            packs[pname] = parse_pack(files.get(pname, blank))
            check(True, pname + " tiene estructura valida")
        except (ValueError, struct.error, UnicodeDecodeError) as exc:
            packs[pname] = {}
            check(False, pname + " tiene estructura valida", str(exc))
    check(packs["AnyLink360_firmware.pack"] == fw_dir, "firmware.pack igual a firmware\\, wifi y AIC8800 (%d)" % len(fw_dir))
    want_nested = {("firmware/wifi/" if n in wifi_fw else "firmware/") + n: d
                   for n, d in fw_dir.items()} if args.test_package else {}
    check(nested == want_nested, "subcarpetas: %d archivos, los esperados e identicos" % len(want_nested),
          str(sorted(n for n in set(nested) | set(want_nested) if nested.get(n) != want_nested.get(n))[:8]))
    if args.test_package:
        for name, src in TEST_DOCS.items():
            if src:
                check(files.get(name) == read(ROOT / src), "%s igual a %s" % (name, src))
    assets = {n: read(ROOT / "aurora_assets" / n) for n in ASSET_NAMES + ["nxeart"]}
    assets["xw.presets"] = read(ROOT / "xw.presets")
    assets["pads.db"] = read(ROOT / "pads.db")
    check(packs["AnyLink360_assets.pack"] == assets, "assets.pack completo e igual al origen")

    check(packs["AnyLink360_licenses.pack"] == {r.replace("\\", "/"): read(ROOT / src) for r, src in LICENSES.items()},
          "licenses.pack completo e igual al origen")

    # --- ZIPs ---
    common = {"Apps\\AnyLink 360\\xw.presets": read(ROOT / "xw.presets"),
              "Apps\\AnyLink 360\\pads.db": read(ROOT / "pads.db"),
              "Apps\\AnyLink 360 Manager\\default.xex": files.get(MANAGER),
              "Apps\\AnyLink 360 Manager\\nxeart": assets["nxeart"]}
    for n in ASSET_NAMES:
        common["Apps\\AnyLink 360 Manager\\aurora_assets\\" + n] = assets[n]
    for rel, src in LICENSES.items():
        common["Apps\\AnyLink 360\\licenses\\" + rel] = read(ROOT / src)
    payload_expected = dict(common)
    for n in (PLUGINS[0], PLUGINS[2], PLUGINS[3]):
        payload_expected[n] = files.get(n)
    for n, data in fw_dir.items():
        payload_expected["firmware\\" + n] = data
    # El ZIP del Manager instala sin red: plugins, firmware y guia incluidos.
    manager_expected = dict(common)
    manager_expected["README_AnyLink360.txt"] = read(ROOT / "docs" / "MANAGER_ZIP_README.txt")
    for n in (PLUGINS[0], PLUGINS[2], PLUGINS[3]):
        manager_expected["Apps\\AnyLink 360 Manager\\" + n] = files.get(n)
    for n, data in fw_dir.items():
        manager_expected["Apps\\AnyLink 360\\firmware\\" + n] = data

    work = Path(args.work).resolve() if args.work else None
    payload_bytes = read(work / "payload.zip" if work else ROOT / "installer" / "payload.zip") or blank
    contents = {}
    for label, data, expected in (("ZIP del Manager", files.get(MANAGER_ZIP, blank), manager_expected),
                                  ("payload.zip", payload_bytes, payload_expected)):
        try:
            zf = zipfile.ZipFile(io.BytesIO(data))
            bad = zf.testzip()
            infos = zf.infolist()
        except (zipfile.BadZipFile, zlib.error, OSError) as exc:
            check(False, label + " integro", str(exc))
            continue
        check(bad is None, label + " integro (CRC)", str(bad))
        # orig_filename conserva las barras tal como estan en el ZIP
        names = [i.orig_filename.replace("/", "\\") for i in infos]
        if label == "ZIP del Manager":
            check(not [i for i in infos if "\\" in i.orig_filename], label + " con rutas con /")
            long_names = [p for n in names for p in n.split("\\") if len(p) > FATX_NAME_MAX]
            check(not long_names, label + ": nombres validos en la consola", str(long_names))
        check(len(names) == len(set(n.lower() for n in names)), label + " sin entradas repetidas")
        check(set(names) == set(expected), label + " con exactamente %d entradas" % len(expected),
              "faltan %s; sobran %s" % (sorted(set(expected) - set(names)), sorted(set(names) - set(expected))))
        got = {}
        for info, name in zip(infos, names):
            try:
                got[name] = zf.read(info)
            except (zipfile.BadZipFile, zlib.error) as exc:
                check(False, label + ": " + name + " legible", str(exc))
        diff = sorted(n for n in expected if n in got and (expected[n] is None or got[n] != expected[n]))
        check(not diff, label + ": contenido identico al origen", str(diff))
        lic = sorted(n for n in got if "\\licenses\\" in n)
        check(len(lic) == len(LICENSES), label + ": LICENSE, creditos y licencias de terceros (%d)" % len(LICENSES))
        contents[label] = got

    omni = read(dist / OMNI_ZIP)
    if omni is not None:
        try:
            bad = omni360_problems(omni, omni360_files(files))
        except (KeyError, ValueError, struct.error) as exc:
            bad = ["faltan archivos del paquete: %r" % exc]
        check(not bad, OMNI_ZIP + ": una carpeta con todo para instalar sin red", "; ".join(bad))

    # --- instaladores ---
    builds = {"dist": files.get(INSTALLER),
              "installer\\publish": read((work or ROOT / "installer") / "publish" / INSTALLER)}
    if not work:
        builds["installer\\publish-fd"] = read(ROOT / "installer" / "publish-fd" / INSTALLER)
    check(builds["dist"] is not None and builds["dist"] == builds["installer\\publish"],
          "el instalador de dist es el de installer\\publish")
    own = {}
    for label, data in builds.items():
        try:
            inner = bundle_files(data or blank)
            dll = inner["AnyLink360_Installer.dll"]
            own[label] = inner
            check(payload_bytes and payload_bytes in dll, "payload.zip embebido en el instalador de " + label)
        except (ValueError, KeyError, struct.error, zlib.error, UnicodeDecodeError) as exc:
            check(False, "payload.zip embebido en el instalador de " + label, repr(exc))
    dll_name = INSTALLER.replace(".exe", ".dll")
    bindll = read(work / "bin" / dll_name if work else ROOT / "installer" / "bin" / "Release" / "win-x64" / dll_name)
    check(bool(payload_bytes) and bindll is not None and payload_bytes in bindll,
          "payload.zip embebido en el instalador de installer\\bin\\Release")

    # --- SHA256SUMS ---
    sums = {}
    for line in (files.get("SHA256SUMS.txt") or blank).decode("utf-8", "replace").splitlines():
        digest, _, name = line.partition("  ")
        sums[name] = digest
    real = {n: sha(d) for n, d in list(files.items()) + list(nested.items()) if n != "SHA256SUMS.txt"}
    check(sums == real, "SHA256SUMS.txt coincide con los archivos de dist",
          str(sorted(n for n in set(sums) | set(real) if sums.get(n) != real.get(n))))

    # --- Wi-Fi y datos privados ---
    names = list(present) + list(nested)
    for got in contents.values():
        names += list(got)
    for pack in packs.values():
        names += list(pack)
    stray = [n for n in names if WIFI_RE.search(n) and re.split(r"[\\/]", n)[-1] not in wifi_fw | set(aic)
             and not n.replace("/", "\\").endswith("rtw88\\BSD-3-Clause.txt")]
    check(not stray, "ningun archivo Wi-Fi que no sea de firmware\\wifi o de la lista AIC8800", str(stray))
    check(not [n for n in names if PRIVATE_NAME_RE.search(n)], "sin configuraciones, logs ni archivos privados",
          str([n for n in names if PRIVATE_NAME_RE.search(n)]))
    hits = []
    for n, data in list(files.items()) + list(nested.items()):
        scan(n, data, hits)
    for label, got in contents.items():
        for n, data in got.items():
            scan(label + ":" + n, data, hits)
    for pname, pack in packs.items():
        for n, data in pack.items():
            scan(pname + ":" + n, data, hits)
    for label, inner in own.items():
        for n, data in inner.items():
            if n.lower().startswith("anylink360"):
                scan("instalador " + label + ":" + n, data, hits)
    check(not hits, "sin usuario de Windows, rutas locales, COPILOT_CONTEXT ni credenciales", "; ".join(hits[:8]))

    # --- 5.3.0 intacta ---
    old = ROOT / "dist" / "v5.3.0"
    base = Path(args.baseline53)
    if check(base.is_file(), "existe la lista de hashes previa de dist\\v5.3.0", str(base)):
        before = {}
        for line in base.read_text("utf-8").splitlines():
            digest, name = line.split(None, 1)
            before[name.lstrip("*")] = digest
        now = {"v5.3.0/" + p.relative_to(old).as_posix(): sha(p.read_bytes())
               for p in old.rglob("*") if p.is_file()}
        check(before == now, "dist\\v5.3.0 intacta (%d archivos)" % len(before))

    print("PASS=%d" % passes)
    print("FAILS=%d" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
