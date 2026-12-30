# Forme et matière pour MPC

Percussions par simulation physique pour MPC autonome (MPC OS 3.10.1 ou plus récent), même physique que l'app Android.

- OBJET : toucher une forme, un corps (plaque, gong, bombé, tourné, plein, peau) et une matière. AU HASARD tire un objet.
- DESSIN : tracer une forme au doigt (Nouvelle, Ajouter, Fil, Percer). La MPC calcule ses résonances en quelques secondes, avec le corps et la matière choisis ; le dessin est gardé avec le projet.
- FRAPPE : taille, épaisseur, maillet, point frappé, frapper ou frotter. PADS choisit ce que jouent les pads : Notes (l'objet est accordé), Tailles (une série d'objets), Points (seize endroits du même objet, du milieu au bord).
- PEAU : tension, fût, chute de hauteur et timbre des tambours.
- DEVIENT : pendant qu'il sonne, l'objet change de matière ou de taille, ou se fissure.

## Installation
1. Copier le dossier `Ankool29 - VST - FormeMatiere` dans un dossier `VST2 Plugins` à la racine d'une carte SD ou d'une clé USB.
2. Sur la MPC : Preferences > Enhancements (Beta), activer Enable Enhancements puis External Plugin Support.
3. Ajouter une piste Plugin et choisir FormeMatiere.

## À savoir
- Un changement de réglage s'entend au coup suivant.
- RICHESSE fixe la charge : la baisser si le son craque.
- Pas encore dans le plugin : scanner, objets en contact, son passé dans l'objet.
- Plugin non officiel, sans lien avec Akai.

`objets.cjs` calcule `objets.bin` avec le moteur de l'app ; à relancer si les formes changent.
