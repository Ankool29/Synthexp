#!/usr/bin/env python3
"""Écrans de l'essai : même outils que ../facade.py, dont on reprend le début (briques) et la fin (écriture)."""
import os, sys
source = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../facade.py"), encoding="utf8").read()
debut, suite = source.split("# --- Vignettes")
fin = suite[suite.index("def englober("):]
cle = '"replacementStrings": page["replacementStrings"]'
assert cle in fin
fin = fin.replace(cle, cle + ' + [{"key": "Parameter %d" % INDEX["TOUCHE"], "value": ["c%d" % i for i in range(150)] + ["rien"]}]')
a, b = fin.index('"Program Mode Q-Links"'), fin.index('open(os.path.join(skins, "Q-Links.json")')
fin = fin[:a] + '"Program Mode Q-Links": ordre(ql([["VOLUME"]+[None]*3]))},\n          ' + fin[b:fin.index("manque =")]
exec("\n".join(l for l in debut.split("\n") if not l.startswith("DESSINS")))

T, X0, Y0 = 28, 16, 34  # côté d'un carreau, coin de la grille
LG, HG = 30 * T, 20 * T
bande = Image.new("RGBA", (3 * T, 2 * T * 64))
for v in range(64):
    im = Image.new("RGBA", (3 * T, 2 * T), (15, 17, 20, 255))
    d = ImageDraw.Draw(im)
    for j in range(6):
        x, y = j % 3 * T, j // 3 * T
        d.rectangle([x + 1, y + 1, x + T - 2, y + T - 2], fill=CORAIL if v >> j & 1 else (32, 35, 41))
    bande.paste(im, (0, v * 2 * T))
bande.save(os.path.join(skins, "carreaux.png"), optimize=True)
Image.new("RGBA", (16, 16)).save(os.path.join(skins, "vide.png"))
im = Image.new("RGBA", (44 * S, 44 * S))
ImageDraw.Draw(im).ellipse([4 * S, 4 * S, 40 * S, 40 * S], outline=CLAIR, width=4 * S)
im.resize((44, 44), Image.LANCZOS).save(os.path.join(skins, "doigt.png"))
definitions["bloc"] = composant([], [entree("carreaux", "Image", {"version": 2, "imageType": "FilmStrip", "colour": "0", "image": "carreaux.png", "numFrames": 64, "handleName": "Data"}, (0, 0, 3 * T, 2 * T))])
definitions["bloc"]["ignoreMousePresses"] = True  # le toucher va au pavé posé par-dessus
definitions["touches"] = composant([], [entree("t%d" % i, "Button", {"version": 2, "onImage": "vide.png", "offImage": "vide.png", "buttonId": i, "numButtonsInGroup": 151,
                                                                  "handleName": "Data", "gestureBehaviour": "Instant"}, (i % 15 * 2 * T, i // 15 * 2 * T, 2 * T, 2 * T)) for i in range(150)])
definitions["bouton"] = composant([("Mouse Down", "Toggle Switch", "")], [cadre_focus(340, 84)])
definitions["mesure"] = composant([], [entree("valeur", "Label", valeur(28.0), (0, 0, 340, 40))])


def ecran(nom, touche, titre, aide):
    nouvel_ecran(nom, [], touche)
    texte(df, X0, 17, titre, 24, CORAIL, True, "lm")
    for b in range(100):
        poser("BLOC %d" % b, "bloc", (X0 + b % 10 * 3 * T, Y0 + b // 10 * 2 * T, 3 * T, 2 * T))
    for k, l in enumerate(aide):
        texte(df, 890, 40 + 32 * k, l, 23, GRIS, False, "lm")
    for param, t, y, c in (("EFFACER", "EFFACER", 230, (181, 69, 47)), ("REMPLIR", "REMPLIR", 326, (58, 104, 118))):
        df.rounded_rectangle([890 * S, y * S, 1230 * S, (y + 84) * S], 12 * S, fill=c)
        texte(df, 1060, y + 42, t, 28, CLAIR, True)
        poser(param, "bouton", (890, y, 340, 84))


ecran("TRAIT", 0, "GLISSE LE DOIGT POUR TRACER UNE FORME", ["Trace un contour d'un seul geste.", "Lève le doigt : la forme se remplit.", "Un nouveau trait efface l'ancien.", "", "Note les trois mesures ci-dessous."])
for k, (p, t) in enumerate((("POINTS", "Points reçus"), ("RYTHME", "Rythme"), ("ECART", "Plus grand saut"))):
    texte(df, 890, 446 + 58 * k, t, 24, CLAIR, False, "lm")
    poser(p, "mesure", (1030, 426 + 58 * k, 240, 40))
definitions["mesure"] = composant([], [entree("valeur", "Label", valeur(24.0), (0, 0, 240, 40))])
sur_page.append(entree("pave", "XYPad", {"version": 1, "xPositionHandle": "Parameter %d" % INDEX["X"], "yPositionHandle": "Parameter %d" % INDEX["Y"], "image": "doigt.png"}, (X0, Y0, LG, HG)))
ecran("POINTS", 1, "TOUCHE LA GRILLE POUR POSER DES POINTS", ["Chaque point est relié au précédent.", "Pose les coins de la forme,", "puis touche REMPLIR.", "", "Sert de secours si le trait marche mal."])
poser("TOUCHE", "touches", (X0, Y0, LG, HG))
exec(fin)
print(len(ecrans), "écrans")
