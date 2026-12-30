# Forme et matière

Synthétiseur de percussions par simulation physique, pour Android : dessiner ou scanner un objet, choisir sa matière, le frapper, le frotter ou y faire passer un son, puis exporter un keygroup pour MPC.

- `app/src/main/assets/index.html` : l'interface. `engine.js` : le moteur sonore (aussi utilisés par la page web Forme et matière).
- `app/src/main/java` : l'enveloppe Android (micro, choix de fichier, enregistrement dans Téléchargements). Aucun accès à Internet.
- `tests/moteur.cjs` : tests du moteur. `tests/essai.py` : essai de l'APK sur émulateur.
- `mpc/` : la version plugin pour MPC autonome, voir `mpc/README.md`. `tests-mpc/` : ses tests, dont la comparaison avec l'app.

Dernière version : https://github.com/Ankool29/Synthexp/releases/download/latest/forme-et-matiere.apk

Plugin MPC : https://github.com/Ankool29/Synthexp/releases/download/latest/forme-et-matiere-mpc.zip
