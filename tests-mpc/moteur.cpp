// Vérifie le moteur du plugin MPC. Sans argument : justesse des calculs, tous les objets, niveaux, silence final.
// Avec « rendre f v m taille epaisseur maillet point secondes » : écrit le son brut (float mono gauche) et la liste des modes, pour comparer.sh.
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>
#include "../mpc/src/moteur.h"
using namespace fm;
int main(int n, char** a) {
    std::vector<uint8_t> d(TAILLE_FICHIER);
    FILE* f = std::fopen(a[1], "rb");
    assert(f && std::fread(d.data(), 1, d.size(), f) == d.size());
    std::fclose(f);
    Atelier at;
    at.donnees = d.data();
    std::unique_ptr<Objet> o(new Objet), b(new Objet);
    std::unique_ptr<Orchestre> orc(new Orchestre);
    if (n > 3) {
        Reglages r;
        r.forme = atoi(a[3]); r.volume = atoi(a[4]); r.taille = atof(a[6]); r.epaisseur = atof(a[7]); r.fut = .2f; r.tension = 2500;
        at.construire(*o, r, atoi(a[5]));
        Coup c;
        c.maillet = atof(a[8]) / .7f; c.force = 1; c.point = atof(a[9]); c.modes = 96;
        orc->frapper(60, *o, nullptr, c, 1);
        const int N = atof(a[10]) * SR;
        std::vector<float> g(N), h(N);
        orc->rendre(g.data(), h.data(), N);
        f = std::fopen(a[2], "wb"); std::fwrite(g.data(), 4, N, f); std::fclose(f);
        for (int k = 0; k < o->n; ++k) std::printf("%g %g %g\n", o->f[k], o->a0sg[k] + o->retaille[k], o->amp[k]);
        return 0;
    }
    for (int i = 0; i < 20000; ++i) {  // sin, cos et exp approchés
        const float w = PI * i / 20000.f, e = -60 + .006f * i;
        v4 s, c; vsincos(tous(w), s, c);
        assert(std::fabs(s[0] - std::sin((double)w)) < 8e-6 && std::fabs(c[0] - std::cos((double)w)) < 8e-6 && (w < 1e-3 || w > .5f || std::fabs(s[0] / std::sin((double)w) - 1) < 1e-6));
        assert(std::fabs(vexp(tous(e))[0] / std::exp((double)e) - 1) < 1e-5);
    }
    std::vector<float> g(44100), h(44100);
    float bas = 9, haut = 0;
    int muets = 0;
    for (int fo = 0; fo < NB_FORMES; ++fo) for (int v = 0; v < NB_VOLUMES; ++v) for (int m = 0; m < NB_MAT; ++m) for (int mode = 0; mode < 4; ++mode) {
        Reglages r;
        r.forme = fo; r.volume = v; r.taille = v == PLEIN ? .6f : .3f; r.epaisseur = v == PEAU ? .0003f : .004f;
        at.construire(*o, r, m);
        at.construire(*b, r, (m + 5) % NB_MAT);
        assert(o->n > 20);
        for (int k = 0; k < o->n; ++k) assert(std::isfinite(o->f[k]) && o->f[k] > 0 && std::isfinite(o->amp[k]) && o->retaille[k] >= 0);
        Coup c;
        c.frotter = mode == 1; c.morph = mode == 2; c.fissure = mode == 2 ? .8f : 0; c.duree = .3f; c.eclosion = mode == 3 ? 1 : 0;
        if (v == PEAU) c.chute = 3, c.timbre = .5f;
        c.echelle = mode == 3 ? 1 : 261.6f / o->f[o->note];
        orc->couper();
        std::fill(g.begin(), g.end(), 0.f); std::fill(h.begin(), h.end(), 0.f);
        orc->frapper(60, *o, b.get(), c, 7);
        orc->rendre(g.data(), h.data(), 44100);
        float p = 0;
        for (int i = 0; i < 44100; ++i) { assert(std::isfinite(g[i]) && std::isfinite(h[i])); p = std::max(p, std::max(std::fabs(g[i]), std::fabs(h[i]))); }
        if (p < .005f || p > 2.5f) { std::printf("niveau %g : forme %d volume %d matiere %d mode %d\n", p, fo, v, m, mode); ++muets; }
        bas = std::min(bas, p); haut = std::max(haut, p);
    }
    std::printf("niveaux de %.2f a %.2f, %d hors plage\n", bas, haut, muets);
    // Charge : huit voix qui durent
    Reglages r; r.forme = 0; r.volume = GONG; r.taille = 1; r.epaisseur = .002f;
    at.construire(*o, r, 1);
    auto t0 = std::chrono::steady_clock::now();
    orc->couper();
    Coup c; c.modes = 96; c.eclosion = 1;
    for (int i = 0; i < 8; ++i) { c.echelle = 1 + .1f * i; orc->frapper(40 + i, *o, nullptr, c, 9); }
    int tot = 0; for (auto& v : orc->voix) if (v.vive) tot += v.m;
    assert(tot <= TOTAL);
    for (int q = 0; q < 10 * 345; ++q) orc->rendre(g.data(), h.data(), 128);
    std::printf("%d modes : %.2f %% d'un coeur ici\n", tot, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() * 10);
    t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 500; ++i) { r.volume = i % 2 ? PEAU : GONG; r.epaisseur = .0005f; at.construire(*o, r, 1); }
    std::printf("un objet : %.0f us ici\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() * 2000);
    return muets > 0;
}
