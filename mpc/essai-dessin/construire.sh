#!/bin/sh
# SDK=<dossier du SDK d'Akai> sh construire.sh : écrit essai-dessin-mpc.zip à la racine.
set -e
ICI=$(cd "$(dirname "$0")" && pwd); P="$SDK/plugins/EssaiDessin"
rm -rf "$P"; mkdir -p "$P"; cp -r "$ICI/plugin.json" "$ICI/README.md" "$ICI/src" "$P/"
echo '{"pages":[{"name":"P1","controls":[{"param":"VOLUME","widget":"knob"},{"param":"X","widget":"knob"},{"param":"TOUCHE","widget":"knob"}]}]}' > "$P/ui.json"
cd "$SDK"
python3 tools/make_tile.py plugins/EssaiDessin
python3 tools/build.py plugins/EssaiDessin --target native
[ -d "$(ls -d plugins/EssaiDessin/build/*/Plugin\ Skins 2>/dev/null | head -1)" ] || python3 tools/build.py plugins/EssaiDessin
python3 "$ICI/facade.py" plugins/EssaiDessin
rm -rf plugins/EssaiDessin/assets plugins/EssaiDessin/build/preview
python3 tools/build.py plugins/EssaiDessin
python3 tools/preview_ui.py plugins/EssaiDessin
.sdk-tools/host_sim plugins/EssaiDessin/build/native/essaidessin.so test || echo "Refus attendu : plugin muet, et grille effacée au chargement"
python3 - "$P/build" "$ICI/../../essai-dessin-mpc.zip" <<'PY'
import os, sys, zipfile
nom = "Ankool29 - VST - EssaiDessin"; d = os.path.join(sys.argv[1], nom)
with zipfile.ZipFile(sys.argv[2], "w", zipfile.ZIP_DEFLATED) as z:
    for r, _, fs in os.walk(d):
        for f in fs:
            c = os.path.join(r, f); z.write(c, os.path.join("VST2 Plugins", nom, os.path.relpath(c, d)))
PY
