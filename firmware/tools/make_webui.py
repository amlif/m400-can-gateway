#!/usr/bin/env python3
"""Erzeugt firmware/BafangGateway/webui.h aus webui/index.html und webui/i18n.json.

Die Seite wird gepackt (gzip) und als Byte-Feld in den Flash gelegt; der ESP liefert sie
mit "Content-Encoding: gzip" aus. Nach jeder Änderung an index.html oder i18n.json:
    python3 firmware/tools/make_webui.py
"""
import gzip, json, os, sys

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
html = open(os.path.join(root, "webui", "index.html"), encoding="utf-8").read()
table = json.load(open(os.path.join(root, "webui", "i18n.json"), encoding="utf-8"))

keys = [t[0] for t in table]
dups = {k for k in keys if keys.count(k) > 1}
if dups:
    sys.exit("Doppelte Schlüssel in i18n.json: %s" % ", ".join(sorted(dups)))
bad = [t[0] for t in table if len(t) != 3 or not all(t)]
if bad:
    sys.exit("Unvollständige Einträge (brauchen de, en, ru): %s" % bad[:5])

d = {"en": {de: en for de, en, ru in table}, "ru": {de: ru for de, en, ru in table}}
marker = "/*I18N*/null"
if marker not in html:
    sys.exit("Platzhalter %s fehlt in index.html" % marker)
html = html.replace(marker, json.dumps(d, ensure_ascii=False, separators=(",", ":")))

raw = html.encode("utf-8")
target = os.path.join(root, "BafangGateway", "webui.h")
if "--check" in sys.argv:
    # Vergleicht den entpackten Inhalt (gzip-Bytes können je nach zlib-Version abweichen)
    import re
    try:
        old = open(target, encoding="utf-8").read()
        data = bytes(int(x, 16) for x in re.findall(r"0x([0-9a-f]{2})", old.split("{", 1)[1].split("}", 1)[0]))
        same = gzip.decompress(data) == raw
    except Exception as e:
        sys.exit("webui.h nicht lesbar: %s" % e)
    if not same:
        sys.exit("webui.h ist veraltet: python3 firmware/tools/make_webui.py ausführen")
    print("webui.h ist aktuell")
    sys.exit(0)
gz = gzip.compress(raw, compresslevel=9, mtime=0)
lines = []
for i in range(0, len(gz), 20):
    lines.append("  " + ",".join("0x%02x" % b for b in gz[i:i + 20]) + ",")
out = (
    "// AUTOMATISCH ERZEUGT von tools/make_webui.py – nicht von Hand ändern.\n"
    "// Quelle: webui/index.html + webui/i18n.json (Deutsch, Englisch, Russisch)\n"
    "// Original %d Byte, gepackt %d Byte.\n"
    "#pragma once\n#include <pgmspace.h>\n\n"
    "static const uint8_t WEB_UI_GZ[] PROGMEM = {\n%s\n};\n"
    "static const size_t WEB_UI_GZ_LEN = %d;\n" % (len(raw), len(gz), "\n".join(lines), len(gz))
)
open(target, "w", encoding="utf-8").write(out)
print("webui.h: %d Byte -> %d Byte gepackt, %d Übersetzungen" % (len(raw), len(gz), len(table)))
