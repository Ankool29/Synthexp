// Forme et matière, moteur temps réel : un objet = un banc de résonances, calculé d'avance (objets.bin) puis mis à l'échelle.
// Mêmes lois que l'app (engine.js) : taille, épaisseur, pertes, rayonnement, maillet, peaux tendues, métamorphose.
// Fil audio : aucune allocation, aucun verrou. Les coefficients sont refaits tous les 32 échantillons.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace fm {

constexpr float SR = 44100.f, AIR_RHO = 1.204f, AIR_C = 343.f, PI = 3.14159265f;
constexpr int NM = 96, PTS = 16, KL = 12, OCT = 56, BLOC = 32, VOIX = 8, TOTAL = 320;
constexpr int NB_FORMES = 10, NB_VOLUMES = 6, NB_MAT = 14, NB_FAM = 4, NB_FIN = 3;
constexpr int NB_OBJETS = NB_FORMES * (NB_FAM + 3 * NB_FAM * NB_FIN + NB_FAM + 1);
constexpr size_t TAILLE_OBJET = 8 + NM * OCT + NM * 2, TAILLE_FICHIER = NB_OBJETS * TAILLE_OBJET;
enum Volume { PLAQUE, GONG, BOMBE, TOURNE, PLEIN, PEAU };

struct Matiere { float E1, E2, nu, G, rho, eta, a0; int famille; };
static const Matiere MATIERES[NB_MAT] = {
    {200e9f, 200e9f, .29f, 0, 7850, .00035f, .5f, 1}, {105e9f, 105e9f, .34f, 0, 8700, .0005f, .4f, 1}, {70e9f, 70e9f, .33f, 0, 2700, .0005f, .6f, 1},
    {70e9f, 70e9f, .22f, 0, 2500, .0013f, 1.2f, 0}, {65e9f, 65e9f, .20f, 0, 2350, .0028f, 2, 0}, {55e9f, 55e9f, .24f, 0, 2650, .005f, 3, 0},
    {90e9f, 90e9f, .25f, 0, 2780, .0032f, 2.5f, 0}, {9e9f, 9e9f, .33f, 0, 917, .008f, 4, 1}, {16e9f, 2.4e9f, .36f, 1.9e9f, 850, .0075f, 3, 2},
    {11.5e9f, .75e9f, .37f, .75e9f, 430, .013f, 5, 3}, {3.3e9f, 3.3e9f, .37f, 0, 1190, .045f, 5, 1}, {2.2e9f, 2.2e9f, .35f, 0, 1000, .035f, 6, 1},
    {4.5e9f, 4.5e9f, .38f, 0, 1380, .014f, 3, 1}, {.08e9f, .08e9f, .48f, 0, 1150, .11f, 8, 1}};

/* ---------- quatre nombres à la fois : NEON sur la MPC, SSE au test ---------- */
typedef float v4 __attribute__((vector_size(16)));
typedef int32_t i4 __attribute__((vector_size(16)));
inline v4 tous(float x) { return (v4){x, x, x, x}; }
inline v4 lire(const float* p) { v4 v; std::memcpy(&v, p, 16); return v; }
inline void ecrire(float* p, v4 v) { std::memcpy(p, &v, 16); }
inline float somme(v4 v) { return v[0] + v[1] + v[2] + v[3]; }
/** exp : 2^(partie entière) par les bits, le reste par un polynôme. Erreur relative sous 1e-6 pour |x| < 80. */
inline v4 vexp(v4 x) {
    v4 y = x * 1.44269504f;
    i4 n = __builtin_convertvector(y + tous(1000.5f), i4) - 1000;
    v4 r = x - __builtin_convertvector(n, v4) * .693147181f;
    v4 p = 1.f + r * (1.f + r * (.5f + r * (.166666667f + r * (.0416666667f + r * (.00833333f + r * .00138889f)))));
    i4 e = (n + 127) << 23;
    v4 q;
    std::memcpy(&q, &e, 16);
    return p * q;
}
/** sin et cos sur 0..pi, autour de pi/2. */
inline void vsincos(v4 w, v4& s, v4& c) {
    v4 u = w - 1.57079633f, z = u * u;
    s = 1.f + z * (-.5f + z * (.0416666667f + z * (-.00138888889f + z * (2.48015873e-5f - z * 2.75573192e-7f))));
    // Près de zéro, sin(w) ne doit pas venir d'une différence : c'est lui qui porte la justesse des graves
    v4 g = w * w, p = w * (1.f + g * (-.166666667f + g * (.00833333333f - g * .000198412698f)));
    i4 petit = w < .5f;
    s = (v4)(((i4)s & ~petit) | ((i4)p & petit));
    c = -u * (1.f + z * (-.166666667f + z * (.00833333333f + z * (-.000198412698f + z * 2.75573192e-6f))));
}

struct Reglages {
    int forme = 2, volume = 0, matiere = 1;
    float taille = .2f, epaisseur = .003f, sus = 1, tension = 1500, fut = .2f;  // mètres, mètres, x, N/m, mètres
    bool contact = false;                                                        // micro de contact, sinon dans l'air
    const uint8_t* dessin = nullptr;                                             // table d'une forme dessinée, à la place de [forme]
    float finesse = .012f;                                                       // épaisseur / taille pour laquelle elle a été calculée
};

/** Un objet à sa taille réelle. Les modes gardent leur rang : la métamorphose passe de l'un à l'autre rang par rang. */
struct Objet {
    int n = 0;
    float f[NM], a0sg[NM], retaille[NM];  // fréquence ; perte fixe ; perte proportionnelle à l'échelle
    float sortie[2][NM], frappe[PTS][NM], amp[NM];
    int note = 0;  // rang du mode entendu comme la note
};

class Atelier {
public:
    const uint8_t* donnees = nullptr;

    static int rang(int forme, int vol, int fam, int fin) {
        const int parForme = NB_OBJETS / NB_FORMES;
        int r = vol == PLAQUE ? fam : vol <= TOURNE ? NB_FAM + ((vol - 1) * NB_FAM + fam) * NB_FIN + fin : vol == PLEIN ? NB_FAM + 3 * NB_FAM * NB_FIN + fam : parForme - 1;
        return forme * parForme + r;
    }

    void construire(Objet& o, const Reglages& R, int matiere) const {
        o.n = 0;
        if (!donnees && !R.dessin) return;
        const Matiere& m = MATIERES[matiere];
        if (R.volume == PEAU) return peau(o, R, m);
        const float L = R.taille, h = R.volume == PLEIN ? .1f : std::min(R.epaisseur, .12f * L), nu21 = m.nu * m.E2 / m.E1, den = 1 - m.nu * nu21, G = m.G > 0 ? m.G : m.E1 / (2 * (1 + m.nu));
        const bool plaque = R.volume == PLAQUE, coque = R.volume != PLAQUE && R.volume != PLEIN;
        static const float FIN[3] = {.003f, .012f, .045f};
        int i0 = 0, i1 = 0;
        float u = 0;
        if (coque && !R.dessin) {
            const float t = std::min(std::max(h / L, FIN[0]), FIN[2]);
            i0 = t < FIN[1] ? 0 : 1;
            i1 = i0 + 1;
            u = std::log(t / FIN[i0]) / std::log(FIN[i1] / FIN[i0]);
        }
        const uint8_t *A = R.dessin ? R.dessin : objet(R.forme, R.volume, m.famille, i0), *B = R.dessin ? R.dessin : objet(R.forme, R.volume, m.famille, i1), *P = u < .5f ? A : B;
        const int n = std::min(entier(A), entier(B));
        const float Dd = std::sqrt(m.E1 * h * h / (12 * den * m.rho)), c0 = std::sqrt(m.E1 / m.rho) / L;
        const float fc = AIR_C * AIR_C / (2 * PI * h * std::sqrt(m.E1 / (12 * (plaque ? den : 1.f) * m.rho)));
        // Hors des trois finesses calculées, une coque très mince ou très épaisse garde sa géométrie : on corrige par la flexion
        const float hors = R.dessin ? 1.f : coque ? (h / L > FIN[2] ? h / L / FIN[2] : h / L < FIN[0] ? std::sqrt(h / L / FIN[0]) : 1.f) : 1.f;
        for (int k = 0; k < n; ++k) {
            const uint8_t *a = A + 8 + k * OCT, *b = B + 8 + k * OCT, *p = P + 8 + k * OCT;
            float lam = std::max(reel(a), 1e-12f), w;
            if (coque) lam = std::exp(std::log(lam) * (1 - u) + std::log(std::max(reel(b), 1e-12f)) * u);
            if (plaque) {
                const float k2 = std::sqrt(lam) / (L * L);
                w = k2 * Dd / std::sqrt(1 + k2 * h * h / 12 * (1 + m.E1 / (den * .86f * G)));
            } else w = std::sqrt(lam) * c0 * hors;
            const float f = w / (2 * PI), kl = w * L / AIR_C, x = R.volume == PLEIN ? 1e3f : f / fc, rad = x * x / (1 + x * x) * (kl * kl / (1 + kl * kl));
            const float part = plaque ? 1.f : reel(p + 12), perte = R.volume == PLEIN ? rad * part / (2 * m.rho * L) : rad * part / (m.rho * h);
            o.f[k] = f;
            o.a0sg[k] = m.a0;
            o.retaille[k] = PI * f * m.eta + AIR_RHO * AIR_C * perte;
            const float mp = reel(p + 4);
            for (int j = 0; j < PTS; ++j) o.frappe[j][k] = mp * (float)(int8_t)p[16 + j] / 127.f;
            const int8_t* ct = (const int8_t*)(P + 8 + NM * OCT) + 2 * k;
            for (int e = 0; e < 2; ++e) o.sortie[e][k] = R.contact ? mp * (float)ct[e] / 127.f : oreille(p, e, kl) * w;
        }
        finir(o, n, R.sus);
    }

private:
    static int entier(const uint8_t* p) { uint32_t v; std::memcpy(&v, p, 4); return std::min((int)v, NM); }
    static float reel(const uint8_t* p) { float v; std::memcpy(&v, p, 4); return v; }
    const uint8_t* objet(int forme, int vol, int fam, int fin) const { return donnees + (size_t)rang(forme, vol, fam, fin) * TAILLE_OBJET; }

    /** Ce qu'une oreille reçoit d'un mode : la force est interpolée, le signe vient de la valeur la plus proche. */
    static float oreille(const uint8_t* p, int e, float kl) {
        const float q = std::min(std::max(std::log(kl / .1f) / std::log(4000.f) * (KL - 1), 0.f), KL - 1.001f);
        const int i = (int)q;
        const float u = q - (float)i, a = (float)(int8_t)p[32 + e * KL + i] / 127.f, b = (float)(int8_t)p[32 + e * KL + i + 1] / 127.f;
        return reel(p + 8) * (a * a * (1 - u) + b * b * u) * ((u < .5f ? a : b) < 0 ? -1.f : 1.f);
    }

    void peau(Objet& o, const Reglages& R, const Matiere& m) const {
        const uint8_t* A = R.dessin ? R.dessin : objet(R.forme, PEAU, 0, 0);
        const int n = entier(A);
        const float L = R.taille, h = R.epaisseur, d = R.fut, sig = m.rho * h, aire = reel(A + 4), nu21 = m.nu * m.E2 / m.E1;
        const float D = std::sqrt(m.E1 * m.E2) * h * h * h / (12 * (1 - m.nu * nu21));
        float s[NM], w2[NM], ph[PTS][NM], or_[2][NM];
        for (int k = 0; k < n; ++k) {
            const uint8_t* p = A + 8 + k * OCT;
            const float kk = std::sqrt(reel(p)) / L, k2 = kk * kk;
            s[k] = sig + 2 * AIR_RHO / kk;
            w2[k] = (R.tension * k2 + D * k2 * k2) / s[k];
            const float mp = reel(p + 4), kl = std::sqrt(w2[k]) * L / AIR_C;
            for (int j = 0; j < PTS; ++j) ph[j][k] = mp * (float)(int8_t)p[16 + j] / 127.f;
            const int8_t* ct = (const int8_t*)(A + 8 + NM * OCT) + 2 * k;
            for (int e = 0; e < 2; ++e) or_[e][k] = R.contact ? mp * (float)ct[e] / 127.f : oreille(p, e, kl);
        }
        if (d > 0) cavite(A, n, d, L, aire, s, w2, ph, or_);
        for (int k = 0; k < n; ++k) {
            const float w = std::sqrt(w2[k]), f = w / (2 * PI), kl = w * L / AIR_C;
            // Rayonnement d'un monopole de même débit, plafonné : proche de l'intégrale de l'app
            const float q = R.contact ? oreille(A + 8 + k * OCT, 0, kl) : .5f * (std::fabs(or_[0][k]) + std::fabs(or_[1][k]));
            const float rad = AIR_RHO * w * w * L * L * std::min(q * q * .75f, 2.f) * (4 * PI) / (8 * PI * PI * AIR_C * s[k]) * .5f;
            o.f[k] = f;
            o.a0sg[k] = 2 + m.a0 * .5f;
            o.retaille[k] = PI * f * m.eta * .35f + rad;
            for (int j = 0; j < PTS; ++j) o.frappe[j][k] = ph[j][k] / std::sqrt(s[k]);
            for (int e = 0; e < 2; ++e) o.sortie[e][k] = or_[e][k] * (R.contact ? 1.f : w) / std::sqrt(s[k]);
        }
        finir(o, n, R.sus);
    }

    /** L'air enfermé dans le fût relie les modes qui changent son volume : matrice diagonale + un seul vecteur, résolue par dichotomie. */
    static void cavite(const uint8_t* A, int n, float d, float L, float aire, float* s, float* w2, float (*ph)[NM], float (*or_)[NM]) {
        int id[NM], q = 0;
        float g[NM], mx = 0;
        const float fcav = AIR_C / (2 * std::max(d, L)), kap = AIR_RHO * AIR_C * AIR_C / (aire * d);
        for (int k = 0; k < n; ++k) {
            const float r = std::sqrt(w2[k]) / (2 * PI * fcav);
            g[k] = reel(A + 8 + k * OCT + 12) / (1 + r * r) / std::sqrt(s[k]);
            mx = std::max(mx, std::fabs(g[k]));
        }
        for (int k = 0; k < n && q < 24; ++k) if (std::fabs(g[k]) > 5e-3f * mx) id[q++] = k;
        std::sort(id, id + q, [&](int a, int b) { return w2[a] < w2[b]; });
        for (int i = 1; i < q; ++i) if (w2[id[i]] < w2[id[i - 1]] * 1.00001f) w2[id[i]] = w2[id[i - 1]] * 1.00001f;
        float w0[24], s0[24], z[24], p0[PTS][24], o0[2][24], tot = 0;
        for (int i = 0; i < q; ++i) {
            w0[i] = w2[id[i]]; s0[i] = s[id[i]]; z[i] = kap * g[id[i]] * g[id[i]]; tot += z[i];
            for (int j = 0; j < PTS; ++j) p0[j][i] = ph[j][id[i]];
            for (int e = 0; e < 2; ++e) o0[e][i] = or_[e][id[i]];
        }
        for (int c = 0; c < q; ++c) {
            double a = 0, b = c + 1 < q ? (double)w0[c + 1] - w0[c] : tot * 1.0001;  // écart à w0[c]
            for (int it = 0; it < 26; ++it) {
                const double x = .5 * (a + b);
                double t = 1;
                for (int i = 0; i < q; ++i) t += z[i] / ((double)w0[i] - w0[c] - x);
                (t < 0 ? a : b) = x;
            }
            const double mu = .5 * (a + b);
            float v[24], nn = 0, is = 0;
            for (int i = 0; i < q; ++i) {
                double e = (double)w0[i] - w0[c] - mu;
                if (std::fabs(e) < 1e-9 * w0[c]) e = e < 0 ? -1e-9 * w0[c] : 1e-9 * w0[c];
                v[i] = (float)(g[id[i]] / e);
                nn += v[i] * v[i];
            }
            nn = (v[c] < 0 ? -1.f : 1.f) / std::sqrt(nn);
            for (int i = 0; i < q; ++i) { v[i] *= nn; is += v[i] * v[i] / s0[i]; v[i] /= std::sqrt(s0[i]); }
            const float un = 1 / std::sqrt(is);
            const int k = id[c];
            for (int j = 0; j < PTS; ++j) { float t = 0; for (int i = 0; i < q; ++i) t += v[i] * p0[j][i]; ph[j][k] = t * un; }
            for (int e = 0; e < 2; ++e) { float t = 0; for (int i = 0; i < q; ++i) t += v[i] * o0[e][i]; or_[e][k] = t * un; }
            w2[k] = w0[c] + (float)mu;
            s[k] = 1 / is;
        }
    }

    static void finir(Objet& o, int n, float sus) {
        o.n = n;
        for (int k = 0; k < n; ++k) {
            o.a0sg[k] /= sus;
            o.retaille[k] /= sus;
            float a = 0;  // force moyenne sur les points de frappe
            for (int j = 0; j < PTS; ++j) a += o.frappe[j][k] * o.frappe[j][k];
            a = std::sqrt(a / PTS);
            o.amp[k] = a * std::sqrt(o.sortie[0][k] * o.sortie[0][k] + o.sortie[1][k] * o.sortie[1][k]);
        }
        noter(o, .5f, .0006f);
    }

public:
    /** Le mode entendu comme la note pour ce coup : le plus grave parmi ceux qui dominent, une fois l'objet ramené autour du do central. */
    static void noter(Objet& o, float point, float maillet) {
        const float p = std::min(std::max(point, 0.f), 1.f) * (PTS - 1);
        const int i = std::min((int)p, PTS - 2);
        float echelle = 1;
        for (int tour = 0; tour < 3 && o.n; ++tour) {
            float mieux = 0, v[NM], grave = 1e9f;
            for (int k = 0; k < o.n; ++k) {
                const float f = o.f[k] * echelle, e = f < 50 ? f * f / 2500 : f > 1500 ? 1500 / f : 1.f, q = 2 * f * maillet / std::sqrt(echelle);
                const float a = std::fabs(o.frappe[i][k] + (o.frappe[i + 1][k] - o.frappe[i][k]) * (p - (float)i)) * std::sqrt(o.sortie[0][k] * o.sortie[0][k] + o.sortie[1][k] * o.sortie[1][k]);
                v[k] = e * a / (1 + q * q) * std::sqrt(std::min(.25f, 1 / (o.a0sg[k] + o.retaille[k] * echelle)));
                mieux = std::max(mieux, v[k]);
            }
            for (int k = 0; k < o.n; ++k) if (v[k] > .45f * mieux && o.f[k] < grave) { grave = o.f[k]; o.note = k; }
            echelle = 261.63f / o.f[o.note];
        }
    }
};

struct Coup {               // ce qui change d'une frappe à l'autre
    float echelle = 1;      // objet entier rétréci d'autant : fréquences x echelle
    float point = .3f;      // 0 milieu, 1 bord
    float force = .8f;      // 0..1
    float maillet = .0008f; // durée du contact, secondes
    bool frotter = false, etouffe = false;
    float eclosion = 0;     // 0..1 : les aigus d'un grand métal frappé fort arrivent après le coup
    float chute = 0;        // demi-tons (peau)
    float timbre = 0;       // 0..1 (peau)
    int modes = 64;
    // Métamorphose
    bool morph = false, tient = true, boucle = false;
    float debut = 0, duree = 1, tailleFin = 1, fissure = 0;
};

struct Hasard {
    uint32_t s = 2027;
    float un() { s = s * 1664525u + 1013904223u; return (float)(s >> 8) * (1.f / 16777216.f); }
    float deux() { return 2 * un() - 1; }
};

class Voix {
public:
    int id = -1;           // note MIDI
    uint32_t age = 0, objetNo = 0;
    int m = 0;             // modes calculés, multiple de quatre
    bool vive = false, tenue = false;
    float niveau = 0, dernierG = 0, dernierD = 0;

    /** Nouvelle frappe. Même note et même objet : le coup s'ajoute à ce qui résonne encore, comme sur l'objet réel. */
    void frapper(const Objet& A, const Objet* B, const Coup& c, uint32_t no, bool reprise) {
        if (reprise) reveiller(); else preparer(A, B, c);
        objetNo = no;
        coup = c;
        gains(A, c);
        vive = tenue = true;
        etouffer = false;
        calme = 0;
        if (c.frotter) { archet = c.force; return; }
        // Demi-sinus d'aire 1 : plus fort veut dire plus bref
        const float nc = std::max(2.f, c.maillet * SR * (1.45f - .75f * c.force));
        pas = PI / nc;
        phase = 0;
        pic = norme * std::pow(c.force, 1.35f) * PI / (2 * nc);
        if (c.chute > 0) glisse = c.chute * (.35f + .65f * c.force);
    }
    void presser(float p) { if (coup.frotter && tenue) archet = std::max(coup.force * .5f, p); }
    void lacher() {
        tenue = false;
        archet = 0;
        if (coup.etouffe) etouffer = true;
    }
    void couper() { vive = tenue = false; id = -1; m = 0; niveau = 0; }

    void rendre(float* G, float* D, int n, Hasard& h) {
        if (!vive) return;
        v4 bg[BLOC], bd[BLOC];
        while (n > 0) {
            if (reste == 0) { bloc(h); reste = BLOC; }
            const int q = std::min(n, reste);
            float ex[BLOC];
            const bool pousse = exciter(ex, q, h), fixe = !coup.morph && coup.eclosion <= 0;
            for (int i = 0; i < q; ++i) bg[i] = bd[i] = tous(0);
            for (int k = 0; k < m; k += 4) {
                v4 X = lire(x + k), Y = lire(y + k), a = lire(ca + k), b = lire(sa + k), e = lire(gin + k);
                v4 g = lire(og + k), d = lire(od + k), dg = lire(pg + k), dd = lire(pd + k);
                if (pousse) for (int i = 0; i < q; ++i) { v4 t = a * X - b * Y + e * ex[i]; Y = b * X + a * Y; X = t; g += dg; d += dd; bg[i] += g * Y; bd[i] += d * Y; }
                else if (!fixe) for (int i = 0; i < q; ++i) { v4 t = a * X - b * Y; Y = b * X + a * Y; X = t; g += dg; d += dd; bg[i] += g * Y; bd[i] += d * Y; }
                else for (int i = 0; i < q; ++i) { v4 t = a * X - b * Y; Y = b * X + a * Y; X = t; bg[i] += g * Y; bd[i] += d * Y; }
                ecrire(x + k, X); ecrire(y + k, Y); ecrire(og + k, g); ecrire(od + k, d);
            }
            float pk = 0;
            for (int i = 0; i < q; ++i) {
                float l = somme(bg[i]), r = somme(bd[i]);
                if (coup.timbre > 0) ressorts(l, r, h);
                G[i] += l;
                D[i] += r;
                dernierG = l;
                dernierD = r;
                pk = std::max(pk, std::fabs(l) + std::fabs(r));
            }
            niveau = std::max(pk, niveau * .98f);
            calme = pk < 6e-5f && !tenue && !pousse && !(coup.morph && temps < coup.debut + coup.duree) ? calme + q : 0;
            if (calme > 2205) { couper(); return; }
            G += q; D += q; n -= q; reste -= q;
        }
    }

private:
    Coup coup;
    alignas(16) float x[NM], y[NM], ca[NM], sa[NM], gin[NM], og[NM], od[NM], pg[NM], pd[NM];
    alignas(16) float f0[NM], lf[NM], s0[NM], ls[NM], g0[NM], g1[NM], d0[NM], d1[NM], chuteF[NM], semis[NM], doux[NM], rendu[NM], perdu[NM], monte[NM], haut[NM];
    int rang[NM];
    float norme = 1, normeArchet = 1, pas = 0, phase = 9, pic = 0, archet = 0, arc = 0, b1 = 0, b2 = 0, glisse = 0, temps = 0, casse = 0, casseVers = 0, atteint = 0, mou = 1, lpArc = 0;
    float env = 0, lpt = 0, lo[2] = {}, hp[2] = {}, crete = 1e-9f;
    int tours = 0, reste = 0, calme = 0, eclats = 0, reels = 0;
    bool etouffer = false;

    bool fixeAuRepos() const { return !coup.morph && coup.eclosion <= 0 && !coup.frotter && phase >= PI; }
    static float filtre(float w, float contact) {
        const float u = w * contact / PI;
        return std::fabs(1 - u * u) < 1e-3f ? PI / 4 : std::fabs(std::cos(w * contact / 2) / (1 - u * u));
    }

    void preparer(const Objet& A, const Objet* B, const Coup& c) {
        // Les modes les plus présents pour ce maillet, sous 19 kHz
        float r[NM];
        int id_[NM], n = 0;
        const float nc = c.maillet * (1.45f - .75f * c.force);
        for (int k = 0; k < A.n; ++k) {
            const float f = A.f[k] * c.echelle;
            if (f > 19000 || f < 5) continue;
            const float q = 2 * PI * f * nc * .35f;
            r[k] = A.amp[k] / (1 + q * q) * (c.eclosion > 0 ? 1 + c.eclosion * 4 * std::min(1.f, q) : 1.f);
            if (c.frotter) r[k] /= std::sqrt(A.a0sg[k] + A.retaille[k] * c.echelle);
            id_[n++] = k;
        }
        const int voulu = std::min(n, std::min(c.modes, NM));
        std::partial_sort(id_, id_ + voulu, id_ + n, [&](int a, int b) { return r[a] > r[b]; });
        m = voulu;
        while (m > 4 && r[id_[m - 1]] < 1e-4f * r[id_[0]]) --m;
        std::memset(x, 0, sizeof x); std::memset(y, 0, sizeof y); std::memset(gin, 0, sizeof gin); std::memset(perdu, 0, sizeof perdu);
        std::memset(og, 0, sizeof og); std::memset(od, 0, sizeof od); std::memset(g0, 0, sizeof g0); std::memset(d0, 0, sizeof d0); std::memset(g1, 0, sizeof g1); std::memset(d1, 0, sizeof d1);
        for (int i = 0; i < NM; ++i) { f0[i] = 100; lf[i] = 0; s0[i] = 50; ls[i] = 0; chuteF[i] = semis[i] = monte[i] = haut[i] = 0; doux[i] = rendu[i] = 1; }
        float somme1 = 1e-20f, somme2 = 1e-20f, sf = 1e-20f, topA = 1e-20f, topB = 1e-20f;
        for (int i = 0; i < m; ++i) {
            const int k = rang[i] = id_[i];
            f0[i] = A.f[k] * c.echelle;
            s0[i] = A.a0sg[k] + A.retaille[k] * c.echelle;
            g0[i] = g1[i] = A.sortie[0][k];
            d0[i] = d1[i] = A.sortie[1][k];
            const float v = A.amp[k] * filtre(2 * PI * f0[i], c.maillet * .85f);
            somme1 += v; somme2 += v * v;
            const float g = std::exp(-1 / std::max(1.f, c.maillet * SR * .5f)), w = 2 * PI * f0[i] / SR, H2 = (1 - g) * (1 - g) / (1 - 2 * g * std::cos(w) + g * g);
            sf += A.amp[k] * A.amp[k] * H2 * SR / (4 * s0[i]) * .33f;
            topA = std::max(topA, A.amp[k]);
        }
        // Niveau proche de la crête ramenée à -1 dB par l'app, avec de la place pour plusieurs voix
        norme = .5f / (.35f * somme1 + .9f * std::sqrt(somme2));
        normeArchet = .16f / std::sqrt(sf);
        if (B && c.morph && B->n) {
            const float suite = c.echelle / c.tailleFin;
            const float z = c.tient ? A.f[A.note] / c.tailleFin / (B->f[std::min(A.note, B->n - 1)] / c.tailleFin) : 1.f, ech = suite * z;
            for (int k = 0; k < std::min(A.n, B->n); ++k) topB = std::max(topB, B->amp[k]);
            for (int k = 0; k < A.n; ++k) topA = std::max(topA, A.amp[k]);
            for (int i = 0; i < m; ++i) {
                const int k = rang[i];
                if (k >= B->n) { g1[i] = d1[i] = 0; continue; }
                const float f1 = B->f[k] * ech, s1 = B->a0sg[k] + B->retaille[k] * ech, q = topA / topB * std::sqrt(std::min(8.f, f0[i] / f1));
                lf[i] = std::log(f1 / f0[i]);
                ls[i] = std::log(s1 / s0[i]);
                // Rapport des frappes : B peut être plus ou moins sensible au même point
                const float amp = (A.amp[k] > 1e-20f ? B->amp[k] / std::max(1e-20f, std::sqrt(B->sortie[0][k] * B->sortie[0][k] + B->sortie[1][k] * B->sortie[1][k]))
                                   / (A.amp[k] / std::max(1e-20f, std::sqrt(A.sortie[0][k] * A.sortie[0][k] + A.sortie[1][k] * A.sortie[1][k]))) : 1.f) * q;
                g1[i] = B->sortie[0][k] * amp;
                d1[i] = B->sortie[1][k] * amp;
            }
        }
        for (int i = 0; i < m; ++i) {
            const float v = std::sin((float)(rang[i] + 1) * 12.9898f + 78.233f) * 43758.5453f;
            semis[i] = c.fissure * (.04f + .3f * (v - std::floor(v)));
            const float z = 2.2f * f0[i] * c.maillet;
            doux[i] = 1 / std::sqrt(1 + z * z);
            const float q = std::min(1.f, f0[i] / 5000);
            monte[i] = 1 - std::exp(-(float)BLOC / SR / (.06f + .5f * (1 - q)));
        }
        reels = pleins = m;
        m = (m + 3) & ~3;
        temps = casse = casseVers = atteint = arc = b1 = b2 = glisse = env = lpt = lpArc = 0;
        lo[0] = lo[1] = hp[0] = hp[1] = 0;
        crete = 1e-9f;
        mou = 1;
        phase = 9; pic = 0; archet = 0;
        reste = 0;
        eclats = c.morph && c.fissure > 0 ? (int)(3 + 42 * c.fissure * std::min(1.6f, std::sqrt(c.duree) + .3f)) : 0;
        neuf = true;
    }
    bool neuf = true;
    int pleins = 0;  // modes de l'objet, éteints compris

    /** Les modes devenus inaudibles ne sont plus calculés ; le prochain coup les réveille. */
    void trier() {
        for (int k = 0; k < reels;) {
            if ((x[k] * x[k] + y[k] * y[k]) * (og[k] * og[k] + od[k] * od[k]) > 1e-11f) { ++k; continue; }
            const int z = --reels;
            for (float* t : {x, y, ca, sa, gin, og, od, pg, pd, f0, lf, s0, ls, g0, g1, d0, d1, chuteF, semis, doux, rendu, perdu, monte, haut}) std::swap(t[k], t[z]);
            std::swap(rang[k], rang[z]);
            x[z] = y[z] = 0;
        }
        m = (reels + 3) & ~3;
    }
    void reveiller() {
        reels = pleins;
        m = (reels + 3) & ~3;
    }

    void gains(const Objet& A, const Coup& c) {
        const float p = std::min(std::max(c.point, 0.f), 1.f) * (PTS - 1);
        const int i = std::min((int)p, PTS - 2);
        const float u = p - (float)i;
        for (int k = 0; k < m; ++k) {
            if (k >= reels) { gin[k] = 0; continue; }
            gin[k] = A.frappe[i][rang[k]] * (1 - u) + A.frappe[i + 1][rang[k]] * u;
            // Éclosion : l'énergie passe peu à peu vers l'aigu, d'autant plus que le coup est fort
            haut[k] = c.eclosion * c.force * c.force * 5 * std::min(1.f, f0[k] / 1800);
        }
    }

    /** Une fois tous les 32 échantillons : hauteur, perte et niveau de chaque mode. */
    void bloc(Hasard& h) {
        const float dt = (float)BLOC / SR;
        float p = 0;
        if (coup.morph) {
            const float t = std::max(0.f, temps - coup.debut) / std::max(.02f, coup.duree), u = std::min(1.f, t);
            p = coup.boucle ? .5f - .5f * std::cos(PI * std::min(t, 1e4f)) : u * u * (3 - 2 * u);
            atteint = std::max(atteint, p);
            if (eclats > 0 && temps >= coup.debut && t < 1) {
                const float total = 3 + 42 * coup.fissure * std::min(1.6f, std::sqrt(coup.duree) + .3f);
                const bool premier = casseVers == 0;
                if (premier || h.un() < dt / coup.duree * total * 1.6f * (1.2f - t)) {
                    const float r = h.un(), v = premier ? 1.f : .05f + .95f * r * r * r * r;
                    const float force = .32f * coup.fissure * v * norme * std::pow(coup.force, 1.35f);
                    for (int k = 0; k < m; ++k) y[k] += force * std::fabs(gin[k]) * doux[k] * h.deux() / rendu[k];
                    casseVers = std::min(1.f, casseVers + (premier ? .25f : 1.6f * v / total * 2));
                    --eclats;
                }
            }
            if (coup.fissure > 0 && t >= 1 && !coup.boucle) casseVers = 1;
            casse += (casseVers - casse) * .12f;
        }
        if (etouffer) mou = std::min(60.f, mou + 3);
        const float gl = glisse > 1e-3f ? glisse : 0, demi = gl * .0577622650f;
        glisse *= std::exp(-dt / .055f);
        const float corde = arc * coup.eclosion;  // frotté fort, le métal s'ouvre aussi
        const v4 P = tous(p), W = tous(2 * PI / SR), dens = tous(-1.f / SR), k5 = tous(1 + 5 * coup.fissure * casse), cas = tous(casse);
        const float cap = atteint > 0 ? 3.2f / (atteint + .001f) : 1e9f, inv = 1.f / BLOC;
        for (int k = 0; k < m; k += 4) {
            v4 f = lire(f0 + k) * vexp(lire(lf + k) * P + demi) * (1.f - lire(semis + k) * cas);
            v4 sg = lire(s0 + k) * vexp(lire(ls + k) * P) * k5 + tous((mou - 1) * 1.2f);
            i4 muet = f > 19500.f;
            f = (v4)(((i4)f & ~muet) | ((i4)tous(19500.f) & muet));
            v4 w = f * W, s, c, r = vexp(sg * dens);
            vsincos(w, s, c);
            ecrire(ca + k, r * c);
            ecrire(sa + k, r * s);
            v4 g = lire(g0 + k) + (lire(g1 + k) - lire(g0 + k)) * P, d = lire(d0 + k) + (lire(d1 + k) - lire(d0 + k)) * P;
            v4 G = tous(1);
            if (coup.morph && !coup.frotter) {
                for (int i = 0; i < 4; ++i) {
                    const int j = k + i;
                    const bool monteSus = ls[j] < 0;
                    const float smin = monteSus ? s0[j] * std::exp(ls[j]) : s0[j];
                    perdu[j] += (sg[i] - smin) * dt;
                    const float l = std::min(200.f, perdu[j]), q = monteSus ? 1 - p : p;
                    G[i] = std::exp(std::min(5.f, std::max(0.f, l - std::min(l * q * q, monteSus || coup.boucle ? cap : 1e9f))));
                    rendu[j] = G[i];
                }
            }
            if (coup.eclosion > 0) {
                v4 a = lire(chuteF + k), but = coup.frotter ? tous(corde * 1.5f) * lire(haut + k) : lire(haut + k);
                a += (but - a) * lire(monte + k);
                ecrire(chuteF + k, a);
                G *= 1.f + a;
            }
            v4 vis = (v4)(~muet & (i4)tous(1.f));
            g *= G * vis; d *= G * vis;
            if (neuf) { ecrire(og + k, g); ecrire(od + k, d); }
            ecrire(pg + k, (g - lire(og + k)) * inv);
            ecrire(pd + k, (d - lire(od + k)) * inv);
        }
        neuf = false;
        temps += dt;
        if (++tours % 16 == 0 && fixeAuRepos()) trier();
    }

    bool exciter(float* ex, int n, Hasard& h) {
        bool oui = false;
        for (int i = 0; i < n; ++i) ex[i] = 0;
        if (phase < PI) {
            oui = true;
            for (int i = 0; i < n && phase < PI; ++i) { ex[i] = std::sin(phase + pas * .5f) * pic; phase += pas; }
        }
        if (coup.frotter && (archet > 0 || arc > 1e-5f)) {
            oui = true;
            const float g = std::exp(-1 / std::max(1.f, coup.maillet * SR * .5f)), k = archet > arc ? 1.f / (SR * .12f) : 1.f / (SR * .05f);
            for (int i = 0; i < n; ++i) {
                arc += (archet - arc) * k;
                b1 = b1 * g + (1 - g) * h.deux();
                b2 += (b1 - b2) * .5f;
                // La main n'est jamais régulière
                lpArc += (h.deux() - lpArc) * .0006f;
                ex[i] += (b1 - b2) * 3.4f * normeArchet * arc * (1 + std::max(-.6f, std::min(.6f, lpArc * 14)));
            }
        }
        return oui;
    }

    /** Timbre de caisse claire : des fils métalliques frappés par la peau. */
    void ressorts(float& l, float& r, Hasard& h) {
        const float t = coup.timbre;
        lpt += .082f * (l - lpt);
        crete = std::max(crete * .99997f, std::max(std::fabs(l), 1e-4f));
        const float a = std::max(0.f, std::fabs(lpt) / crete - .004f), v = std::sqrt(a);
        env = v > env ? env + (v - env) * .05f : env + (v - env) * (1.f / (SR * (.02f + .07f * t)));
        const float e = t * 1.1f * crete * env * (.55f + .45f * std::min(1.f, v * 2));
        float* s[2] = {&l, &r};
        for (int c = 0; c < 2; ++c) {
            lo[c] += .656f * (h.deux() - lo[c]);
            hp[c] += .215f * (lo[c] - hp[c]);
            *s[c] += e * (lo[c] - hp[c]);
        }
    }
};

/** Huit voix au plus et un nombre total de modes borné : c'est lui qui fixe la charge sur la MPC. */
class Orchestre {
public:
    Voix voix[VOIX];
    Hasard hasard;
    uint32_t temps = 0;

    void frapper(int id, const Objet& A, const Objet* B, const Coup& c, uint32_t no) {
        if (!A.n) return;
        ++temps;
        for (Voix& v : voix)
            if (v.vive && v.id == id && v.objetNo == no && !c.frotter && !c.morph) { v.age = temps; v.frapper(A, B, c, no, true); return; }
        Voix* libre = nullptr;
        for (Voix& v : voix) if (v.vive && v.id == id) { libre = &v; break; }
        if (!libre) for (Voix& v : voix) if (!v.vive) { libre = &v; break; }
        for (;;) {  // les plus vieilles ou les plus faibles laissent la place
            int total = c.modes;
            Voix* pire = nullptr;
            for (Voix& v : voix) if (v.vive && &v != libre) {
                total += v.m;
                if (!pire || note(v) < note(*pire)) pire = &v;
            }
            if (libre && total <= TOTAL) break;
            if (!pire) break;
            if (!libre) libre = pire; else { laisser(*pire); pire->couper(); }
        }
        if (libre->vive) laisser(*libre);
        libre->id = id;
        libre->age = temps;
        libre->frapper(A, B, c, no, false);
    }
    void lacher(int id) { for (Voix& v : voix) if (v.vive && v.id == id) v.lacher(); }
    void presser(int id, float p) { for (Voix& v : voix) if (v.vive && (id < 0 || v.id == id)) v.presser(p); }
    void couper() { for (Voix& v : voix) v.couper(); }
    void rendre(float* G, float* D, int n) {
        for (Voix& v : voix) v.rendre(G, D, n, hasard);
        for (int i = 0; i < n && std::fabs(finG) + std::fabs(finD) > 1e-6f; ++i) { G[i] += finG; D[i] += finD; finG *= .985f; finD *= .985f; }
    }

private:
    float finG = 0, finD = 0;  // une voix coupée net rejoint zéro en douceur, sans clic
    void laisser(Voix& v) { finG += v.dernierG; finD += v.dernierD; v.dernierG = v.dernierD = 0; }
    float note(const Voix& v) const { return v.niveau * (v.tenue ? 4.f : 1.f) / (1.f + .15f * (float)(temps - v.age)); }
};

}  // namespace fm
