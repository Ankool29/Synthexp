#!/bin/sh
# Construit le plugin avec le SDK officiel d'Akai (MIT) et écrit forme-et-matiere-mpc.zip à la racine.
# SDK : dossier donné par $SDK, sinon téléchargé dans mpc/.sdk à une version fixe. Il faut python3 (pillow, ziglang) et node.
set -e
cd "$(dirname "$0")/.."
REV=0e1866d2bb7d7527b4a1bde532aa754516bd0544
SDK=${SDK:-mpc/.sdk}
case "$SDK" in /*) ;; *) SDK="$PWD/$SDK" ;; esac
[ -d "$SDK" ] || { git clone -q https://github.com/inmusic-software/mpc-plugin-builder-sdk "$SDK"; git -C "$SDK" checkout -q $REV; }
N=FormeMatiere
P="$SDK/plugins/$N"
FACADE="$PWD/mpc/facade.py"
rm -rf "$P"; mkdir -p "$P/Content"
cp -r mpc/plugin.json mpc/README.md mpc/src "$P/"
cp mpc/objets.bin "$P/Content/"
node -e 'const o=require("./mpc/objets.cjs");process.stdout.write(JSON.stringify(Object.values(o.FORMES)))' > "$P/formes.json"
# Écran provisoire : il fait fabriquer au SDK les fenêtres de réglage en grand
python3 - "$P" <<'PY'
import json, re, sys
s = open("mpc/src/FormeMatiere.cpp", encoding="utf8").read()
noms = re.findall(r'(?:pc|Param)\("\w+", "([^"]+)"', s)
c = [dict(param=n, widget="switch" if n in ("HASARD", "EFFACER", "ANNULER") else "knob") for n in noms]
json.dump(dict(pages=[dict(name="P%d" % (k // 16 + 1), controls=c[k:k + 16]) for k in range(0, len(c), 16)]), open(sys.argv[1] + "/ui.json", "w"))
PY
cd "$SDK"
python3 tools/make_tile.py plugins/$N
python3 tools/build.py plugins/$N --target native >/dev/null
[ -d "$(ls -d plugins/$N/build/*/Plugin\ Skins 2>/dev/null | head -1)" ] || python3 tools/build.py plugins/$N >/dev/null
python3 "$FACADE" plugins/$N
rm -rf plugins/$N/assets
rm -f plugins/$N/build/preview/*
python3 tools/build.py plugins/$N
python3 tools/preview_ui.py plugins/$N
.sdk-tools/host_sim plugins/$N/build/native/formematiere.so test --wav plugins/$N/build/test.wav
cd - >/dev/null
python3 - "$P/build" <<'PY'
import os, sys, zipfile
d = sys.argv[1]
nom = "Ankool29 - VST - FormeMatiere"
with zipfile.ZipFile("forme-et-matiere-mpc.zip", "w", zipfile.ZIP_DEFLATED) as z:
    for r, _, fichiers in os.walk(os.path.join(d, nom)):
        for f in fichiers:
            c = os.path.join(r, f)
            z.write(c, os.path.join("VST2 Plugins", nom, os.path.relpath(c, os.path.join(d, nom))))
PY
