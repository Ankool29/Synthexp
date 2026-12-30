#!/usr/bin/env python3
"""Écrans du plugin MPC : l'objet (vignettes à toucher), la frappe, la peau, la métamorphose.
Outils de dessin et briques repris de Lyra9 et Synthe2600, essayés sur une MPC One+.

Usage : facade.py <projet dans le SDK>, après une première construction. On y reprend les fenêtres de réglage
en grand (double tape) fabriquées par le SDK ; tout le reste est dessiné ici et écrit dans skins/.
"""
import glob, json, math, os, random, shutil, sys, unicodedata
from PIL import Image, ImageDraw, ImageFont

W, H, S = 1280, 628, 3  # écran, et suréchantillonnage des dessins
FOND, PANNEAU, TRAIT = (23, 25, 28), (36, 39, 44), (92, 98, 107)
CLAIR, GRIS, CORAIL, BLEU = (237, 234, 228), (196, 192, 201), (232, 131, 107), (143, 184, 222)
COULEURS = dict(corail=CORAIL, bleu=(127, 168, 240), clair=CLAIR, ambre=(242, 165, 65), cyan=(111, 195, 201), vert=(156, 203, 122), violet=(183, 154, 217))
DESSINS = json.load(open(os.path.join(sys.argv[1], "formes.json")))  # silhouettes, écrites par objets.cjs

projet = sys.argv[1]
SDK = os.path.abspath(os.path.join(projet, "../.."))
skins = os.path.join(projet, "skins")
genere = [d for d in glob.glob(os.path.join(projet, "build/* - VST - */Plugin Skins"))][0]
params = json.load(open(os.path.join(projet, "build/params.json")))
params = params["params"] if isinstance(params, dict) else params
INDEX = {p["name"]: i for i, p in enumerate(params)}
shutil.rmtree(skins, ignore_errors=True)
os.makedirs(skins)


def police(taille, gras=False):
    f = [x for x in glob.glob(os.path.join(SDK, "tools/fonts/*.ttf")) if "Titillium" in x]
    choix = [x for x in f if ("SemiBold" if gras else "Regular") in x] or f
    return ImageFont.truetype(choix[0], int(taille * S))


def texte(d, x, y, t, taille, couleur, gras=False, ancre="mm"):
    d.text((x * S, y * S), t, font=police(taille, gras), fill=couleur, anchor=ancre)


def degrade_disque(d, cx, cy, r, haut, bas):
    n = int(r)
    for y in range(-n, n):
        w = math.sqrt(max(0, n * n - y * y))
        q = (y + n) / (2 * n)
        d.line([(cx - w, cy + y), (cx + w, cy + y)], fill=tuple(int(a + (b - a) * q) for a, b in zip(haut, bas)))


# --- Images ---------------------------------------------------------------------------------------------------------
def bande_curseur(nom_couleur, w, t):
    """Curseur vertical, à la taille exacte : la vraie MPC ne met pas les bandes à l'échelle (vu sur une One+), elle les coupe."""
    nom, couleur = "curseur_%s_%d_%d.png" % (nom_couleur, w, t), COULEURS[nom_couleur]
    n = min(101, 9200 // t)  # hauteur de bande vérifiée sur la machine
    if os.path.exists(os.path.join(skins, nom)):
        return nom, n
    bande = Image.new("RGBA", (w, t * n))
    cap = 30
    haut, course = cap / 2 + 3, t - cap - 6
    for i in range(n):
        v = i / (n - 1)
        im = Image.new("RGBA", (w * S, t * S))
        d = ImageDraw.Draw(im)
        c, y = w / 2, haut + course * (1 - v)
        for g in range(11):
            l = 24 if g % 5 == 0 else 16
            d.line([((c - l) * S, (haut + course * g / 10) * S), ((c + l) * S, (haut + course * g / 10) * S)], fill=TRAIT, width=int(1.5 * S))
        d.rounded_rectangle([(c - 4) * S, (haut - 6) * S, (c + 4) * S, (haut + course + 6) * S], 4 * S, fill=(11, 12, 14))
        d.line([(c * S, y * S), (c * S, (haut + course) * S)], fill=couleur, width=4 * S)
        for k in range(cap * S):
            q = k / (cap * S)
            d.line([((c - 24) * S, (y - cap / 2) * S + k), ((c + 24) * S, (y - cap / 2) * S + k)], fill=tuple(int(a + (b - a) * q) for a, b in zip((112, 119, 128), (46, 50, 56))))
        d.line([((c - 24) * S, y * S), ((c + 24) * S, y * S)], fill=couleur if v > 0 else CLAIR, width=int(3 * S))
        bande.paste(im.resize((w, t), Image.LANCZOS), (0, i * t))
    bande.save(os.path.join(skins, nom), optimize=True)
    return nom, n


def bande_levier(nom, positions, couleur, w, h, haut_en_premier, repos):
    """Une image par valeur du paramètre. [positions] est écrit de haut en bas ; [repos] : position sans couleur."""
    n = len(positions)
    bande = Image.new("RGBA", (w, h * n))
    larg = max(police(25, True).getlength(t) for t in positions) / S
    corps, ecart = 36, 8
    x = (w - corps - ecart - larg) / 2 + corps / 2
    for valeur in range(n):
        k = valeur if haut_en_premier else n - 1 - valeur
        im = Image.new("RGBA", (w * S, h * S))
        d = ImageDraw.Draw(im)
        degrade_disque(d, x * S, h / 2 * S, corps / 2 * S, (201, 198, 206), (106, 103, 113))
        r = corps * .3
        d.ellipse([(x - r) * S, (h / 2 - r) * S, (x + r) * S, (h / 2 + r) * S], fill=(23, 22, 26))
        portee = min(h / 2 - 16, 26 * (n - 1) + 14)
        y = h / 2 + (2 * k / (n - 1) - 1) * portee
        d.line([(x * S, h / 2 * S), (x * S, y * S)], fill=(155, 152, 163), width=11 * S)
        degrade_disque(d, x * S, y * S, 12 * S, (255, 255, 255), (166, 163, 173))
        for i, t in enumerate(positions):
            ty = h / 2 + (2 * i / (n - 1) - 1) * portee
            actif = i == k
            texte(d, x + corps / 2 + ecart, ty, t, 25, (CLAIR if i == repos else couleur) if actif else (150, 146, 156), actif, "lm")
        bande.paste(im.resize((w, h), Image.LANCZOS), (0, valeur * h))
    bande.save(os.path.join(skins, nom), optimize=True)


# --- Briques du format d'écran de la MPC (docs/ui-reference.md du SDK) --------------------------------------------------
def rect(*r):
    return " ".join("%g" % v for v in r)


def entree(nom, type_, data, r, poignee=None, focus="No", visible="Always"):
    return {"version": 2, "componentData": {"version": 1, "name": nom, "type": type_, "data": data},
            "handle remapping": {"version": 1, "map": [{"key": "Data", "value": poignee}] if poignee else []},
            "bounds": {"version": 1, "acceptsHWFocus": focus, "showWhenDataModelInvalid": "Hide" if poignee else "Show",
                       "whenVisible": visible, "boundsType": "Absolute", "bounds": rect(*r)}}


def composant(actions, enfants, fond="00000000"):
    c = {"version": 1, "colour": fond, "image": ""}
    return {"version": 2, "actions": [{"version": 1, "onAction": a, "handler": h, "handleName": "Data", "additionalData": x} for a, h, x in actions],
            "backgroundData": {"version": 1, "focussed": c, "unfocussed": dict(c)}, "ignoreMousePresses": False,
            "disableCoarseDataWheel": False, "componentsData": enfants}


def valeur(taille=26.0):
    return {"version": 1, "textStyle": {"version": 1, "font": {"version": 1, "name": "Titillium Web", "style": "SemiBold", "height": taille},
                                        "colour": "ffedeae4", "justification": "horizontallyCentred verticallyCentred", "case": "Original"},
            "type": "Value", "handleName": "Data"}


def cadre_focus(w, h):
    return entree("focus", "Focus", {"version": 1, "backgroundColour": "14ffffff", "outlineColour": "ffedeae4", "backgroundInset": 1.0, "outlineThickness": 1.0},
                  (0, 0, w, h), visible="WhenFocussed")


Q = ("Mouse Down", "Q-Link", "")
definitions, ecrans = {}, []
ETIQ = 58  # hauteur du nom, sur deux lignes, au-dessus d'une commande


def nouvel_ecran(nom, qlinks, touche, sous=0):
    """Ouvre un écran : les commandes posées ensuite y vont. [qlinks] : colonnes de quatre commandes, None = vide."""
    global df, sur_page, zones
    fond = Image.new("RGB", (W * S, H * S))
    df, sur_page, zones = ImageDraw.Draw(fond), [], {}
    for y in range(H * S):
        q = y / (H * S)
        df.line([(0, y), (W * S, y)], fill=tuple(int(a + (b - a) * q) for a, b in zip(PANNEAU, FOND)))
    ecrans.append(dict(touche=touche, sous=sous, nom=nom, qlinks=qlinks, fond=fond, entrees=sur_page, zones=zones))


def poser(param, type_, r):
    sur_page.append(entree(param, type_, {"version": 1, "handleName": "Data"}, r, "Parameter %d" % INDEX[param], focus="Yes"))
    zones[param] = r


def titre_commande(x, y, w, titre):
    lignes = titre.split("\n")
    for k, l in enumerate(lignes):
        texte(df, x + w / 2, y + ETIQ / 2 + (k - (len(lignes) - 1) / 2) * 25, l, 24, CLAIR)


def curseur(param, titre, x, y, w, t, couleur):
    """La valeur reste affichée sous le curseur."""
    h, l = ETIQ + t + 34, 64
    type_ = "cur_%s_%d_%d" % (couleur, w, t)
    if type_ not in definitions:
        image, n = bande_curseur(couleur, l, t)
        definitions[type_] = composant([Q, ("Double Click", "Show Overlay", "knob overlay"), ("Enter Pressed", "Show Overlay", "knob overlay")], [
            cadre_focus(w, h),
            entree("curseur", "Knob", {"version": 3, "knobType": "FilmStrip", "filmStrip": image, "numFrames": n,
                                       "invert": False, "dragOrientation": "Vertical", "handleName": "Data"}, ((w - l) // 2, ETIQ, l, t)),
            entree("valeur", "Label", valeur(), (0, ETIQ + t, w, 34))])
    titre_commande(x, y, w, titre)
    poser(param, type_, (x, y, w, h))


def levier(param, titre, positions, x, y, w, t, couleur, haut_en_premier=True, repos=-1):
    x, y, w = int(x), int(y), int(w)
    n = len(positions)
    # Noms de fichiers sans accent : les cartes SD et certains outils de décompression les abîment
    cle = "%s_%s_%d_%d" % ("".join(c for c in unicodedata.normalize("NFD", "".join(positions).lower()) if c.isascii() and c.isalnum()), couleur, w, t)
    type_, img = "lev_" + cle, "levier_%s.png" % cle
    h = ETIQ + t
    if type_ not in definitions:
        bande_levier(img, positions, COULEURS[couleur], w, t, haut_en_premier, repos)
        dessin = entree("levier", "Image", {"version": 2, "imageType": "FilmStrip", "colour": "0", "image": img, "numFrames": n, "handleName": "Data"}, (0, ETIQ, w, t))
        touches = []
        for i in range(n if n > 2 else 0):  # deux positions : toute la commande bascule, voir l'action ci-dessous
            touches.append(entree("position %d" % i, "Button", {"version": 2, "onImage": "hit_area.png", "offImage": "hit_area.png", "buttonId": i,
                                                                "numButtonsInGroup": n, "handleName": "Data", "gestureBehaviour": "Instant"},
                                  (0, ETIQ + i * t / n, w, t / n)))
        actions = [Q] + ([("Mouse Down", "Toggle Switch", "")] if n == 2 else []) + [("Enter Pressed", "Show Overlay", "knob overlay")]
        definitions[type_] = composant(actions, [cadre_focus(w, h), dessin] + touches)
    titre_commande(x, y, w, titre)
    poser(param, type_, (x, y, w, h))


def section(x, y, w, h, couleur, titre=None):
    df.rounded_rectangle([x * S, y * S, (x + w) * S, (y + h) * S], 10 * S, outline=couleur, width=int(1.6 * S))
    if titre:
        texte(df, x + w / 2, y + 24, titre, 24, CLAIR, True)


# --- Vignettes ------------------------------------------------------------------------------------------------------------
# Couleurs et textures des matières de l'app : clair, moyen, sombre, genre
MATS = [("Acier", "eef3f6", "b9c5cd", "75858f", "metal"), ("Bronze", "f7cf85", "c98d3c", "7d4b13", "metal"), ("Alu", "ffffff", "d6d9db", "a0a5a9", "metal"),
        ("Verre", "eafffb", "a4e4da", "5cc0b3", "verre"), ("Céramique", "ffffff", "f3f1ea", "cfccc2", "verre"), ("Granit", "dccac5", "a89590", "5d4f4c", "grain"),
        ("Ardoise", "5d6a76", "43505b", "2a343d", "strate"), ("Glace", "ffffff", "d5f0fb", "a3d6ee", "verre"), ("Palissandre", "7d4128", "5a2a18", "34140a", "bois"),
        ("Épicéa", "f6dba4", "e7c07a", "c08e42", "bois"), ("Plexi", "ffd3dc", "ff8fa5", "d94e6b", "verre"), ("Peau", "fbeeda", "ecd3ad", "c69d6c", "peau"),
        ("Mylar", "ffffff", "eceef2", "c9ccd6", "verre"), ("Caoutchouc", "4a4a4a", "2e2e2e", "171717", "peau")]
FORMES = ["Disque", "Barre", "Goutte", "Étoile", "Anneau", "Diapason", "Spirale", "Éclat", "Cloche", "Bol", "Dessin"]
CORPS = ["Plaque", "Gong", "Bombé", "Tourné", "Plein", "Peau"]
rgb = lambda h: tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))
melange = lambda a, b, q: tuple(int(x + (y - x) * q) for x, y in zip(a, b))


def matiere(w, h, m):
    """La matière en image, w x h pixels d'écran."""
    alea = random.Random(m[0])
    c = [rgb(v) for v in m[1:4]]
    im = Image.new("RGB", (w * S, h * S))
    d = ImageDraw.Draw(im)
    arrets = [(0, c[1]), (.22, c[0]), (.4, c[1]), (.62, c[2]), (.8, c[0]), (1, c[1])] if m[4] == "metal" else [(0, c[0]), (.5, c[1]), (1, c[2])]
    for x in range((w + h) * S):
        q = x / ((w + h) * S)
        k = max(i for i in range(len(arrets) - 1) if arrets[i][0] <= q)
        d.line([(x, 0), (x - h * S, h * S)], fill=melange(arrets[k][1], arrets[k + 1][1], (q - arrets[k][0]) / (arrets[k + 1][0] - arrets[k][0])), width=2)
    for _ in range({"grain": w * h // 12, "bois": h // 4, "strate": h // 5, "metal": h // 3}.get(m[4], 0)):
        x, y = alea.uniform(0, w * S), alea.uniform(-10, h + 10) * S
        if m[4] == "grain":
            r = alea.uniform(.4, 1.6) * S
            d.ellipse([x - r, y - r * .7, x + r, y + r * .7], fill=alea.choice([c[0], c[2], (243, 233, 228), (43, 35, 34)]))
        elif m[4] == "metal":
            d.line([(0, y), (w * S, y)], fill=melange(c[1], alea.choice([(255, 255, 255), c[2]]), .5), width=1)
        else:
            p = alea.uniform(0, 6)
            d.line([(t * w * S / 24, y + (6 * math.sin(t / 5 + p) if m[4] == "bois" else -t * 1.2) * S) for t in range(25)], fill=melange(c[1], c[2] if m[4] == "bois" else alea.choice([(255, 255, 255), (0, 0, 0)]), .75 if m[4] == "bois" else .3), width=S)
    if m[4] == "verre":
        for a, l in ((.3, .14), (.55, .05)):
            blanc = Image.new("L", im.size, 0)
            ImageDraw.Draw(blanc).polygon([(a * w * S, 0), ((a + l) * w * S, 0), ((a + l - .25) * w * S, h * S), ((a - .25) * w * S, h * S)], fill=110)
            im.paste((255, 255, 255), (0, 0), blanc)
    return im


def silhouette(d, ops, x, y, t, couleur, fond):
    k = t / 256
    for o in ops:
        p = [((x + a * k) * S, (y + b * k) * S) for a, b in o["p"]]
        if o["t"] == "rod":
            l = o["w"] * k * S
            d.line(p, fill=couleur, width=int(l), joint="curve")
            for a, b in (p[0], p[-1]):
                d.ellipse([a - l / 2, b - l / 2, a + l / 2, b + l / 2], fill=couleur)
        else:
            d.polygon(p, fill=fond if o["t"] == "cut" else couleur)


def dessin_corps(d, n, x, y, l, couleur, ombre):
    """Le même disque sous ses six volumes, vu de trois quarts. (x, y) : centre."""
    e = lambda cx, cy, rx, ry, f: d.ellipse([(cx - rx) * S, (cy - ry) * S, (cx + rx) * S, (cy + ry) * S], fill=f)
    r, a = l / 2, l * .17
    if n == 0:
        e(x, y + 4, r, a, ombre); e(x, y, r, a, couleur)
    elif n == 1:
        e(x, y, l * .36, l * .36, ombre); e(x, y, l * .33, l * .33, couleur); e(x, y, l * .13, l * .13, melange(couleur, ombre, .45))
    elif n == 2:
        d.pieslice([(x - r) * S, (y - l * .26) * S, (x + r) * S, (y + l * .5) * S], 180, 360, fill=couleur); e(x, y + l * .12, r, l * .08, ombre)
    elif n == 3:
        prof = [(.10, -.34), (.13, -.22), (.26, -.08), (.31, .08), (.24, .24), (.16, .32)]
        d.polygon([((x + u * l) * S, (y + v * l) * S) for u, v in prof + [(-u, v) for u, v in reversed(prof)]], fill=couleur)
        e(x, y - l * .34, l * .10, l * .03, ombre); e(x, y + l * .32, l * .16, l * .04, couleur)
    elif n == 4:
        h = l * .26
        e(x, y + h / 2, r * .8, a, ombre); d.rectangle([(x - r * .8) * S, (y - h / 2) * S, (x + r * .8) * S, (y + h / 2) * S], fill=ombre); e(x, y - h / 2, r * .8, a, couleur)
    else:
        h = l * .32
        d.rectangle([(x - r * .8) * S, (y - h / 2) * S, (x + r * .8) * S, (y + h / 2) * S], fill=ombre); e(x, y + h / 2, r * .8, a, ombre); e(x, y - h / 2, r * .8, a, CLAIR)
        for i in range(9):
            q = x + (i - 4) * l * .092
            d.line([(q * S, (y - h / 2 + a * .9) * S), (q * S, (y + h / 2 + a * .6) * S)], fill=couleur, width=S)


def vignettes(param, cases, x, y, colonnes, w, h, ecart, dessiner, prefixe):
    """Des vignettes à toucher, une par valeur. [dessiner](d, i, choisie, im) peint une vignette de w x h."""
    lignes = (len(cases) + colonnes - 1) // colonnes
    W_, H_ = colonnes * (w + ecart) - ecart, lignes * (h + ecart) - ecart
    enfants = []
    for i in range(len(cases)):
        for choisie in (False, True):
            im = Image.new("RGBA", (w * S, h * S))
            d = ImageDraw.Draw(im)
            d.rounded_rectangle([0, 0, w * S - 1, h * S - 1], 10 * S, fill=(30, 33, 38) if not choisie else (66, 72, 82))
            dessiner(d, i, choisie, im)
            if choisie:
                d.rounded_rectangle([S, S, w * S - S, h * S - S], 10 * S, outline=CLAIR, width=4 * S)
            im.resize((w, h), Image.LANCZOS).save(os.path.join(skins, "%s_%d_%d.png" % (prefixe, i, choisie)), optimize=True)
        enfants.append(entree("%s %d" % (prefixe, i), "Button", {"version": 2, "onImage": "%s_%d_1.png" % (prefixe, i), "offImage": "%s_%d_0.png" % (prefixe, i), "buttonId": i,
                                                                 "numButtonsInGroup": len(cases), "handleName": "Data", "gestureBehaviour": "Instant"},
                              ((i % colonnes) * (w + ecart), (i // colonnes) * (h + ecart), w, h)))
    definitions["grille_" + prefixe] = composant([Q], enfants + [cadre_focus(W_, H_)])
    poser(param, "grille_" + prefixe, (x, y, W_, H_))
    return W_


def crayon(d, x, y, c):
    u = lambda l: [((x + a) * S, (y + b) * S) for a, b in l]
    d.polygon(u([(-22, 10), (12, -24), (24, -12), (-10, 22)]), fill=c)
    d.polygon(u([(-25, 13), (-13, 25), (-32, 32)]), fill=CLAIR)


def v_forme(d, i, choisie, im):
    c = CORAIL if choisie else (196, 192, 201)
    if i < len(DESSINS):
        silhouette(d, DESSINS[i], (112 - 84) / 2, 6, 84, c, (66, 72, 82) if choisie else (30, 33, 38))
    else:
        crayon(d, 56, 48, c)
    texte(d, 56, 108, FORMES[i], 22, CLAIR, choisie)


def v_corps(d, i, choisie, im):
    dessin_corps(d, i, 86, 48, 96, CORAIL if choisie else (196, 192, 201), (140, 72, 58) if choisie else (112, 109, 118))
    texte(d, 86, 108, CORPS[i], 22, CLAIR, choisie)


def v_matiere(w, h, liste):
    def f(d, i, choisie, im):
        if liste[i]:
            masque = Image.new("L", im.size, 0)
            ImageDraw.Draw(masque).rounded_rectangle([6 * S, 6 * S, (w - 6) * S, (h - 40) * S], 7 * S, fill=255)
            im.paste(Image.new("RGB", im.size), (0, 0), Image.new("L", im.size, 0))
            t = Image.new("RGB", im.size)
            t.paste(matiere(w, h, liste[i]), (0, 0))
            im.paste(t, (0, 0), masque)
            texte(d, w / 2, h - 21, liste[i][0], 22, CLAIR, choisie)
        else:
            for k, l in enumerate(["Aucune"] if i == 0 else ["Même", "matière"]):
                texte(d, w / 2, h / 2 + (k - (0 if i == 0 else .5)) * 26, l, 24, CLAIR, choisie)
    return f


# --- Écrans ---------------------------------------------------------------------------------------------------------------
Image.new("RGBA", (16, 16)).save(os.path.join(skins, "hit_area.png"))
C, HAUT = 157, 158  # largeur d'une commande, hauteur d'un curseur


def rangee(y, blocs):
    """Blocs côte à côte : (titre, couleur, commandes). Une commande est un paramètre, ou (paramètre, positions) pour un levier."""
    x, noms = 8, []
    for titre, couleur, liste in blocs:
        w = C * len(liste)
        section(x + 3, y, w - 6, 304, tuple(int(v * .6) for v in COULEURS[couleur]))
        texte(df, x + w / 2, y + 22, titre, 24, COULEURS[couleur], True)
        for k, r in enumerate(liste):
            if isinstance(r, tuple):
                levier(r[0], r[2] if len(r) > 2 else r[0], r[1], x + k * C, y + 40, C, HAUT + 34, couleur)
                r = r[0]
            else:
                curseur(r, LISIBLE.get(r, r), x + k * C, y + 40, C, HAUT, couleur)
            noms.append(r)
        x += w
    return noms


LISIBLE = {"EPAISSEUR": "ÉPAISSEUR", "RESONANCE": "RÉSONANCE", "ECLOSION": "ÉCLOSION", "FUT": "FÛT", "DEBUT": "DÉBUT", "DUREE": "DURÉE", "TAILLE FIN": "TAILLE\nÀ LA FIN"}
quatre = lambda noms: [(noms + [None] * 4)[k:k + 4] for k in range(0, len(noms), 4)]


def page(nom, touche, haut, bas):
    nouvel_ecran(nom, [], touche)
    a = rangee(4, haut)
    b = rangee(318, bas) if bas else []
    ecrans[-1]["qlinks"][:] = quatre(a) + quatre(b)


nouvel_ecran("OBJET", [["FORME", "CORPS", "MATIERE", None]], 0)
texte(df, 14, 20, "FORME", 24, CORAIL, True, "lm")
vignettes("FORME", FORMES, 10, 38, 6, 112, 126, 6, v_forme, "forme")
texte(df, 728, 20, "CORPS", 24, CORAIL, True, "lm")
vignettes("CORPS", CORPS, 724, 38, 3, 172, 126, 6, v_corps, "corps")
texte(df, 14, 322, "MATIÈRE", 24, CORAIL, True, "lm")
vignettes("MATIERE", MATS, 10, 342, 7, 143, 133, 6, v_matiere(143, 133, MATS), "matiere")
r_ = (1062, 342, 206, 272)
df.rounded_rectangle([r_[0] * S, r_[1] * S, (r_[0] + r_[2]) * S, (r_[1] + r_[3]) * S], 14 * S, fill=(181, 69, 47))
for cx, cy, pts_ in ((1125, 440, (0, 4, 8)), (1200, 465, (0, 2, 4, 6, 8))):
    df.rounded_rectangle([(cx - 34) * S, (cy - 34) * S, (cx + 34) * S, (cy + 34) * S], 11 * S, fill=CLAIR)
    for p in pts_:
        u, v = cx + (p % 3 - 1) * 19, cy + (p // 3 - 1) * 19
        df.ellipse([(u - 6) * S, (v - 6) * S, (u + 6) * S, (v + 6) * S], fill=(120, 40, 26))
texte(df, 1165, 560, "AU HASARD", 28, CLAIR, True)
definitions["hasard"] = composant([("Mouse Down", "Toggle Switch", "")], [cadre_focus(r_[2], r_[3])])
poser("HASARD", "hasard", r_)

# --- Dessin : la grille est faite de blocs de 3 x 2 carreaux, une image par combinaison ; un pavé tactile invisible la recouvre
T_, X0, Y0 = 28, 16, 34
bande = Image.new("RGB", (3 * T_, 2 * T_ * 64), (15, 17, 20))
d_ = ImageDraw.Draw(bande)
for v_ in range(64):
    for j_ in range(6):
        x_, y_ = j_ % 3 * T_, v_ * 2 * T_ + j_ // 3 * T_
        d_.rectangle([x_ + 1, y_ + 1, x_ + T_ - 2, y_ + T_ - 2], fill=CORAIL if v_ >> j_ & 1 else (32, 35, 41))
bande.save(os.path.join(skins, "carreaux.png"), optimize=True)
im_ = Image.new("RGBA", (44 * S, 44 * S))
ImageDraw.Draw(im_).ellipse([4 * S, 4 * S, 40 * S, 40 * S], outline=CLAIR, width=4 * S)
im_.resize((44, 44), Image.LANCZOS).save(os.path.join(skins, "doigt.png"))
ETATS = [("Trace une forme au doigt", GRIS), ("Calcul en cours…", COULEURS["ambre"]), ("Prête : joue les pads", COULEURS["vert"]), ("Trop petite : trace plus grand", CORAIL)]
im_ = Image.new("RGB", (376 * S, 56 * 4 * S), (30, 33, 38))
for k, (t, c) in enumerate(ETATS):
    texte(ImageDraw.Draw(im_), 188, 28 + 56 * k, t, 26, c, True)
im_.resize((376, 224), Image.LANCZOS).save(os.path.join(skins, "etats.png"))
filmstrip = lambda nom, n, w, h: composant([], [entree(nom, "Image", {"version": 2, "imageType": "FilmStrip", "colour": "0", "image": nom + ".png", "numFrames": n, "handleName": "Data"}, (0, 0, w, h))])
definitions["bloc"] = filmstrip("carreaux", 64, 3 * T_, 2 * T_)
definitions["bloc"]["ignoreMousePresses"] = True  # le toucher va au pavé posé par-dessus
definitions["etat"] = filmstrip("etats", 4, 376, 56)
definitions["bouton"] = composant([("Mouse Down", "Toggle Switch", "")], [cadre_focus(196, 100)])
nouvel_ecran("DESSIN", [["OUTIL", None, None, None]], 1)
texte(df, X0, 17, "TRACE LA FORME AU DOIGT, PUIS JOUE LES PADS", 24, CORAIL, True, "lm")
for b_ in range(100):
    poser("BLOC %d" % b_, "bloc", (X0 + b_ % 10 * 3 * T_, Y0 + b_ // 10 * 2 * T_, 3 * T_, 2 * T_))
sur_page.append(entree("pave", "XYPad", {"version": 1, "xPositionHandle": "Parameter %d" % INDEX["DOIGT X"], "yPositionHandle": "Parameter %d" % INDEX["DOIGT Y"], "image": "doigt.png"}, (X0, Y0, 30 * T_, 20 * T_)))
zones["DOIGT X"] = zones["DOIGT Y"] = (X0, Y0, 30 * T_, 20 * T_)
levier("OUTIL", "OUTIL", ["Nouvelle", "Ajouter", "Fil", "Percer"], 880, 34, 170, 256, "corail")
for param_, t_, y_, c_ in (("ANNULER", "ANNULER", 72, (58, 104, 118)), ("EFFACER", "EFFACER", 190, (181, 69, 47))):
    df.rounded_rectangle([1066 * S, y_ * S, 1262 * S, (y_ + 100) * S], 12 * S, fill=c_)
    texte(df, 1164, y_ + 50, t_, 28, CLAIR, True)
    poser(param_, "bouton", (1066, y_, 196, 100))
poser("ETAT", "etat", (882, 352, 376, 56))
for k, (t, u) in enumerate((("Nouvelle", "remplace la forme"), ("Ajouter", "agrandit la forme"), ("Fil", "ajoute une tige"), ("Percer", "découpe un trou"))):
    texte(df, 886, 446 + 40 * k, t, 24, CLAIR, True, "lm")
    texte(df, 1010, 446 + 40 * k, u, 24, GRIS, False, "lm")

page("FRAPPE", 2, [("L'OBJET", "ambre", ["TAILLE", "EPAISSEUR", "RESONANCE", "ECLOSION"]), ("LE COUP", "corail", ["MAILLET", "POINT", "VARIATION", ("GESTE", ["Frapper", "Frotter"])])],
     [("LES PADS", "cyan", [("PADS", ["Notes", "Tailles", "Points"]), ("RELACHE", ["Résonne", "Étouffe"], "RELÂCHÉ"), "ACCORD"]), ("LA SORTIE", "clair", [("MICRO", ["Air", "Contact"]), "RICHESSE", "VOLUME"])])
for k, t in enumerate(["Notes : l'objet est accordé.", "Tailles : du grand au petit.", "Points : du milieu vers le bord."]):
    texte(df, 962, 408 + 38 * k, t, 22, GRIS, False, "lm")

page("PEAU", 3, [("PEAU TENDUE", "vert", ["TENSION", "FUT", "CHUTE", "TIMBRE"])], [])
for k, t in enumerate(["Ces réglages agissent quand CORPS est sur Peau.", "Fût à zéro : tambour sans fond.   Chute : la note descend après le coup.", "Timbre : les fils métalliques d'une caisse claire."]):
    texte(df, 640, 400 + 42 * k, t, 26, GRIS)

nouvel_ecran("DEVIENT", [], 4)
texte(df, 14, 20, "PENDANT QU'IL SONNE, L'OBJET DEVIENT", 24, COULEURS["violet"], True, "lm")
vignettes("DEVIENT", [None, None] + MATS, 10, 38, 8, 152, 126, 6, v_matiere(152, 126, [None, None] + MATS), "devient")
b = rangee(318, [("MÉTAMORPHOSE", "violet", [("NOTE", ["Suit", "Tient"]), ("PASSAGE", ["Une fois", "Va et vient"]), "DEBUT", "DUREE", "TAILLE FIN", "FISSURE"])])
ecrans[-1]["qlinks"][:] = [["DEVIENT", None, None, None]] + quatre(b)


def englober(zones, noms):
    r = [zones[n] for n in noms if n]
    x, y = min(a[0] for a in r), min(a[1] for a in r)
    return rect(x, y, max(a[0] + a[2] for a in r) - x, max(a[1] + a[3] for a in r) - y)


class Paires(list):
    """Objet JSON gardé tel quel : les fenêtres du SDK ont une clé « version » en double, voulue par la MPC."""


def ecrire(o):
    if isinstance(o, Paires):
        return "{" + ",".join(json.dumps(k) + ":" + ecrire(v) for k, v in o) + "}"
    if isinstance(o, dict):
        return "{" + ",".join(json.dumps(k) + ":" + ecrire(v) for k, v in o.items()) + "}"
    if isinstance(o, list):
        return "[" + ",".join(map(ecrire, o)) + "]"
    return json.dumps(o, ensure_ascii=False)


brut = dict(json.load(open(os.path.join(genere, "TUI.json"), encoding="utf8"), object_pairs_hook=Paires))
page = dict(brut["pageData"])
fenetres = [d for d in dict(page["componentDefinitions"])["localComponentDefinitions"] if "overlay" in dict(d)["key"] and dict(d)["key"] != "menu overlay"]
assert any(dict(d)["key"] == "knob overlay" for d in fenetres)
tabs = []
for i, e in enumerate(ecrans):
    image = "ecran%d.png" % (i + 1)
    e["fond"].resize((W, H), Image.LANCZOS).save(os.path.join(skins, image), optimize=True)
    image_fond = entree("fond", "Image", {"version": 2, "imageType": "Regular", "colour": "ff17191c", "image": image}, (0, 0, W, H))
    tabs.append({"version": 1, "tabName": e["nom"], "fnKeyIndex": e["touche"], "fnKeySubIndex": e["sous"],
                 "componentDefinition": composant([], [image_fond] + e["entrees"], "ff17191c"),
                 "qlinkBoundsData": [englober(e["zones"], c) for c in e["qlinks"]]})
sortie = ecrire({"pageData": {"version": 1,
                              "componentDefinitions": {"version": 2, "importFiles": [],
                                                       "localComponentDefinitions": fenetres + [{"key": k, "value": v} for k, v in definitions.items()]},
                              "replacementStrings": page["replacementStrings"], "info": page["info"], "tabs": tabs}})
open(os.path.join(skins, "TUI.json"), "w", encoding="utf8").write(sortie)
for f in os.listdir(genere):  # images dont se servent les fenêtres reprises
    if f.endswith(".png") and '"%s"' % f in sortie:
        shutil.copy(os.path.join(genere, f), skins)

ql = lambda cols: {"Q-Link %d" % (13 + c - 4 * r): INDEX[cols[c][r]] if c < len(cols) and cols[c][r] else -1 for c in range(4) for r in range(4)}
ordre = lambda m: {k: m[k] for k in ("Q-Link %d" % i for i in range(1, 17))}
json.dump({"version": 4, "info": {"version": 1, "type": "CompleteDescription"},
           "Screen Mode Q-Links": {"version": 4, "map": [{"Tab": e["touche"] + 1, "SubTab": e["sous"] + 1, "Bank Direction": "Column", "Q-Links": ordre(ql(e["qlinks"]))}
                                                         for i, e in enumerate(ecrans)]},
           "Program Mode Q-Links": ordre(ql([["FORME", "CORPS", "MATIERE", "VOLUME"], ["TAILLE", "EPAISSEUR", "RESONANCE", "ECLOSION"], ["MAILLET", "POINT", "VARIATION", "ACCORD"], ["TENSION", "FUT", "CHUTE", "TIMBRE"]]))},
          open(os.path.join(skins, "Q-Links.json"), "w"), indent=1)
manque = set(INDEX) - {n for e in ecrans for n in e["zones"]}
assert not manque, "absents des écrans : %s" % manque
print("%d écrans, %d composants" % (len(ecrans), len(definitions)))
