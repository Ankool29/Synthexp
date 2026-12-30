// Du dessin au doigt à l'objet qui sonne : contour, maillage, éléments finis, puis la même table que dans objets.bin.
// Portage en C++ de engine.js (maillage, plaque DKT, coque, solide, peau) et de calculer() dans objets.cjs. Maillages allégés pour la MPC.
// Tourne sur un fil à part, jamais sur le fil audio ; [stop] interrompt le calcul en cours.
#pragma once
#include <array>
#include <atomic>
#include <numeric>
#include <unordered_map>
#include <vector>
#include "moteur.h"

namespace fm {

/** L'image du dessin : 0 ou 255. Vingt fois trente carreaux de 8 points sur la MPC. */
struct Image {
    int W = 0, H = 0;
    std::vector<uint8_t> a;
    Image(int w, int h) : W(w), H(h), a((size_t)(w * h), 0) {}
    int plein() const { int n = 0; for (uint8_t v : a) n += v > 127; return n; }
    /** Ne garde que le plus grand morceau : ce qui est montré est ce qui sonne. */
    void unSeulMorceau(std::vector<int>& lab, std::vector<int>& pile) {
        std::fill(lab.begin(), lab.end(), 0);
        int best = 0, bestN = 0, n = 0;
        for (int s = 0; s < W * H; ++s) if (a[(size_t)s] > 127 && !lab[(size_t)s]) {
            int sp = 0, c = 0;
            pile[(size_t)sp++] = s; lab[(size_t)s] = ++n;
            while (sp) {
                const int p = pile[(size_t)--sp], x = p % W;
                ++c;
                const int v[4] = {x ? p - 1 : -1, x < W - 1 ? p + 1 : -1, p - W, p + W};
                for (int q : v) if (q >= 0 && q < W * H && a[(size_t)q] > 127 && !lab[(size_t)q]) { lab[(size_t)q] = n; pile[(size_t)sp++] = q; }
            }
            if (c > bestN) { bestN = c; best = n; }
        }
        for (int p = 0; p < W * H; ++p) if (lab[(size_t)p] != best) a[(size_t)p] = 0;
    }
};

class Resolveur {
public:
    typedef std::vector<double> Vd;
    typedef std::vector<int> Vi;
    typedef std::array<double, 3> V3;
    typedef std::array<double, 2> P2;
    typedef double M9[81];

    const std::atomic<bool>* stop = nullptr;
    bool fini() const { return stop && stop->load(std::memory_order_relaxed); }

    /** Remplit une table de TAILLE_OBJET octets. Faux : forme trop petite, ou calcul interrompu. */
    bool calculer(const Image& im, int vol, int matiere, double fin, uint8_t* table, bool bol = false, double ouvert = .4) {
        const Matiere& m = MATIERES[matiere];
        Modes r;
        std::vector<V3> X;
        Vd aire, N;
        Maillage me;
        if (vol != TOURNE && !mailler(im, vol == PLAQUE ? 700 : vol == PEAU ? 900 : vol == PLEIN ? 95 : 520, me)) return false;
        if (vol == PLAQUE || vol == PEAU) {
            r = vol == PEAU ? peau(me, aire) : plaque(me, m, aire);
            double cx = 0, cy = 0, s = 0;
            const size_t n = me.X.size();
            for (size_t i = 0; i < n; ++i) { cx += aire[i] * me.X[i]; cy += aire[i] * me.Y[i]; s += aire[i]; }
            for (size_t i = 0; i < n; ++i) X.push_back({(me.X[i] - cx / s) / me.size, (me.Y[i] - cy / s) / me.size, 0});
        } else {
            Vd P;
            Vi T;
            V3 fib = {1, 0, 0};
            if (vol == PLEIN) r = solide(me, m, .285, P, T);
            else {
                if (vol == TOURNE) { if (!tourner(im, ouvert, 520, P, T)) return false; fib = {0, 1, 0}; }
                else bomber(me, vol == GONG ? .07 : .3, P, T);
                r = coque(P, T, fib, m, fin);
            }
            surface(P, T, N, aire);
            for (size_t i = 0; i < P.size() / 3; ++i) X.push_back({P[3 * i], P[3 * i + 1], P[3 * i + 2]});
        }
        if (fini() || r.lam.size() < 8) return false;
        return ranger(r, X, aire, N, vol, bol, table);
    }

    struct Modes { Vd lam; std::vector<Vd> v; };  // v : un déplacement par nœud (plaque, peau) ou trois (coque, solide)

private:
    struct Maillage { Vd X, Y; Vi T; double size = 1; };

    static double pdt(const double* a, const double* b, int n) {  // quatre sommes de front : le processeur de la MPC n'attend pas
        double s = 0, t = 0, u = 0, v = 0;
        int i = 0;
        for (; i + 4 <= n; i += 4) { s += a[i] * b[i]; t += a[i + 1] * b[i + 1]; u += a[i + 2] * b[i + 2]; v += a[i + 3] * b[i + 3]; }
        for (; i < n; ++i) s += a[i] * b[i];
        return s + t + u + v;
    }
    static void plus(double* a, const double* b, double k, int n) { for (int i = 0; i < n; ++i) a[i] += k * b[i]; }
    static V3 croix(const V3& a, const V3& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
    static double pt(const V3& a, const V3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
    static V3 moins(const V3& a, const V3& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
    static V3 unite(V3 a) { double l = std::sqrt(pt(a, a)); if (l == 0) l = 1; return {a[0] / l, a[1] / l, a[2] / l}; }
    static uint64_t arete(int a, int b) { return (uint64_t)std::min(a, b) << 32 | (uint32_t)std::max(a, b); }

    // ---------- contour et maillage ----------
    static std::vector<std::vector<P2>> contours(const Image& im) {
        const double iso = 127.5;
        const int W = im.W, H = im.H;
        auto V = [&](int x, int y) { return x < 0 || y < 0 || x >= W || y >= H ? 0. : (double)im.a[(size_t)(y * W + x)]; };
        std::unordered_map<int, P2> pts;
        std::unordered_map<int, int> suiv;
        Vi ordre;
        auto P = [&](int x, int y, int v) {
            const int k = ((y + 1) * (W + 2) + (x + 1)) * 2 + v;
            if (!pts.count(k)) {
                const double p = V(x, y), q = v ? V(x, y + 1) : V(x + 1, y), t = (iso - p) / (q - p);
                pts[k] = v ? P2{(double)x, y + t} : P2{x + t, (double)y};
            }
            return k;
        };
        auto lien = [&](int p, int q) { suiv[p] = q; ordre.push_back(p); };
        for (int y = -1; y < H; ++y) for (int x = -1; x < W; ++x) {
            const int c = (V(x, y) > iso) | (V(x + 1, y) > iso) << 1 | (V(x + 1, y + 1) > iso) << 2 | (V(x, y + 1) > iso) << 3;
            if (!c || c == 15) continue;
            auto T = [&] { return P(x, y, 0); }; auto B = [&] { return P(x, y + 1, 0); }; auto L = [&] { return P(x, y, 1); }; auto R = [&] { return P(x + 1, y, 1); };
            switch (c) {
                case 1: lien(T(), L()); break; case 2: lien(R(), T()); break; case 4: lien(B(), R()); break; case 8: lien(L(), B()); break;
                case 3: lien(R(), L()); break; case 6: lien(B(), T()); break; case 12: lien(L(), R()); break; case 9: lien(T(), B()); break;
                case 14: lien(L(), T()); break; case 13: lien(T(), R()); break; case 11: lien(R(), B()); break; case 7: lien(B(), L()); break;
                case 5: lien(T(), L()); lien(B(), R()); break; case 10: lien(R(), T()); lien(L(), B()); break;
            }
        }
        std::vector<std::vector<P2>> boucles;
        for (int s : ordre) {
            std::vector<P2> l;
            for (auto it = suiv.find(s); it != suiv.end(); it = suiv.find(s)) { l.push_back(pts[s]); s = it->second; suiv.erase(it); }
            if (l.size() > 7) boucles.push_back(l);
        }
        for (auto& l : boucles) for (int t = 0; t < 5; ++t) {
            const std::vector<P2> o = l;
            const size_t n = l.size();
            for (size_t j = 0; j < n; ++j) for (int k = 0; k < 2; ++k) l[j][(size_t)k] = (o[(j + n - 1) % n][(size_t)k] + 2 * o[j][(size_t)k] + o[(j + 1) % n][(size_t)k]) / 4;
        }
        return boucles;
    }

    static std::vector<P2> espacer(const std::vector<P2>& l, double h) {
        const size_t m = l.size();
        Vd d(m + 1, 0);
        for (size_t i = 0; i < m; ++i) d[i + 1] = d[i] + std::hypot(l[(i + 1) % m][0] - l[i][0], l[(i + 1) % m][1] - l[i][1]);
        const int n = std::max(6, (int)std::lround(d[m] / h));
        std::vector<P2> o;
        size_t j = 0;
        for (int i = 0; i < n; ++i) {
            const double t = d[m] * i / n;
            while (j + 1 < m && d[j + 1] < t) ++j;
            const double e = d[j + 1] - d[j], u = e > 0 ? (t - d[j]) / e : 0;
            const P2 &a = l[j], &b = l[(j + 1) % m];
            o.push_back({a[0] + u * (b[0] - a[0]), a[1] + u * (b[1] - a[1])});
        }
        return o;
    }

    /** Delaunay point par point (Bowyer-Watson) : quelques centaines de points, inutile de faire plus fin. */
    static Vi delaunay(const std::vector<P2>& pts, double h) {
        struct Tri { int a, b, c; double x, y, r; };
        std::vector<P2> p = pts;
        const int n = (int)p.size();
        uint32_t g = 7;
        for (P2& q : p) for (double& v : q) { g = g * 1664525u + 1013904223u; v += h * 1e-5 * ((double)g / 4294967296. - .5); }
        p.push_back({-1e5, -1e5}); p.push_back({3e5, -1e5}); p.push_back({-1e5, 3e5});
        auto faire = [&](int a, int b, int c) {
            const double bx = p[(size_t)b][0] - p[(size_t)a][0], by = p[(size_t)b][1] - p[(size_t)a][1], cx = p[(size_t)c][0] - p[(size_t)a][0], cy = p[(size_t)c][1] - p[(size_t)a][1];
            const double d = 2 * (bx * cy - by * cx), b2 = bx * bx + by * by, c2 = cx * cx + cy * cy, x = (cy * b2 - by * c2) / d, y = (bx * c2 - cx * b2) / d;
            return Tri{a, b, c, p[(size_t)a][0] + x, p[(size_t)a][1] + y, x * x + y * y};
        };
        std::vector<Tri> t = {faire(n, n + 1, n + 2)};
        std::vector<std::pair<int, int>> bord;
        for (int i = 0; i < n; ++i) {
            const double x = p[(size_t)i][0], y = p[(size_t)i][1];
            bord.clear();
            for (size_t k = 0; k < t.size();) {
                const double dx = t[k].x - x, dy = t[k].y - y;
                if (dx * dx + dy * dy < t[k].r) {
                    const int s[3] = {t[k].a, t[k].b, t[k].c};
                    for (int e = 0; e < 3; ++e) {
                        const std::pair<int, int> q(s[e], s[(e + 1) % 3]), inv(q.second, q.first);
                        auto it = std::find(bord.begin(), bord.end(), inv);
                        if (it != bord.end()) { *it = bord.back(); bord.pop_back(); } else bord.push_back(q);
                    }
                    t[k] = t.back();
                    t.pop_back();
                } else ++k;
            }
            for (auto& q : bord) t.push_back(faire(q.first, q.second, i));
        }
        Vi T;
        for (const Tri& q : t) if (q.a < n && q.b < n && q.c < n) { T.push_back(q.a); T.push_back(q.b); T.push_back(q.c); }
        return T;
    }

    bool mailler(const Image& im, double cible, Maillage& o) const {
        if (im.plein() < im.W * im.H / 300) return false;
        const auto boucles = contours(im);
        if (boucles.empty()) return false;
        double aire = 0, per = 0;
        for (const auto& l : boucles) for (size_t i = 0; i < l.size(); ++i) {
            const P2 &a = l[i], &b = l[(i + 1) % l.size()];
            aire += (a[0] * b[1] - b[0] * a[1]) / 2;
            per += std::hypot(b[0] - a[0], b[1] - a[1]);
        }
        if (cible > 400 && cible < 820 && per * per > 60 * std::fabs(aire)) cible = 820;  // tiges fines : il faut des points au milieu
        const double q = 2 / std::sqrt(3.) * std::fabs(aire), b2 = per * .5, h = (b2 + std::sqrt(b2 * b2 + 4 * cible * q)) / (2 * cible);
        std::vector<std::vector<P2>> bl;
        std::vector<P2> xy;
        for (const auto& l : boucles) { bl.push_back(espacer(l, h)); xy.insert(xy.end(), bl.back().begin(), bl.back().end()); }
        auto dedans = [&](double x, double y) {
            bool c = false;
            for (const auto& l : bl) for (size_t i = 0, j = l.size() - 1; i < l.size(); j = i++) {
                const P2 &a = l[i], &b = l[j];
                if ((a[1] > y) != (b[1] > y) && x < (b[0] - a[0]) * (y - a[1]) / (b[1] - a[1]) + a[0]) c = !c;
            }
            return c;
        };
        const size_t nb = xy.size();
        double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
        for (const P2& p : xy) { x0 = std::min(x0, p[0]); x1 = std::max(x1, p[0]); y0 = std::min(y0, p[1]); y1 = std::max(y1, p[1]); }
        long long g = 7;
        auto hasard = [&] { g = g * 16807 % 2147483647; return (double)g / 2147483647. - .5; };
        int rangee = 0;
        for (double y = y0 + h * std::sqrt(3.) / 2 * .6; y < y1; y += h * std::sqrt(3.) / 2, ++rangee) for (double x = x0 + (rangee & 1 ? h * .5 : 0) + h * .3; x < x1; x += h) {
            const double px = x + hasard() * h * .12, py = y + hasard() * h * .12;
            if (!dedans(px, py)) continue;
            bool ok = true;
            for (size_t i = 0; i < nb && ok; ++i) { const double dx = xy[i][0] - px, dy = xy[i][1] - py; if (dx * dx + dy * dy < h * h * .42) ok = false; }
            if (ok) xy.push_back({px, py});
        }
        const Vi tri = delaunay(xy, h);
        Vi T;
        for (size_t i = 0; i + 2 < tri.size(); i += 3) {
            const int a = tri[i], b = tri[i + 1], c = tri[i + 2];
            const P2 &A = xy[(size_t)a], &B = xy[(size_t)b], &D = xy[(size_t)c];
            const double ar = ((B[0] - A[0]) * (D[1] - A[1]) - (D[0] - A[0]) * (B[1] - A[1])) / 2;
            if (std::fabs(ar) < h * h * .015 || !dedans((A[0] + B[0] + D[0]) / 3, (A[1] + B[1] + D[1]) / 3)) continue;
            T.push_back(a); T.push_back(ar > 0 ? b : c); T.push_back(ar > 0 ? c : b);
        }
        if (T.size() < 36) return false;
        // Le plus grand ensemble de triangles reliés par une arête
        const int nt = (int)T.size() / 3;
        Vi par((size_t)nt), cnt((size_t)nt, 0), carte(xy.size(), -1);
        std::iota(par.begin(), par.end(), 0);
        auto racine = [&](int i) { while (par[(size_t)i] != i) i = par[(size_t)i] = par[(size_t)par[(size_t)i]]; return i; };
        std::unordered_map<uint64_t, int> em;
        for (int t = 0; t < nt; ++t) for (int e = 0; e < 3; ++e) {
            const uint64_t k = arete(T[(size_t)(3 * t + e)], T[(size_t)(3 * t + (e + 1) % 3)]);
            auto it = em.find(k);
            if (it != em.end()) par[(size_t)racine(t)] = racine(it->second); else em[k] = t;
        }
        for (int t = 0; t < nt; ++t) ++cnt[(size_t)racine(t)];
        const int gros = (int)(std::max_element(cnt.begin(), cnt.end()) - cnt.begin());
        o = Maillage();
        for (int t = 0; t < nt; ++t) if (racine(t) == gros) for (int e = 0; e < 3; ++e) {
            const size_t p = (size_t)T[(size_t)(3 * t + e)];
            if (carte[p] < 0) { carte[p] = (int)o.X.size(); o.X.push_back(xy[p][0]); o.Y.push_back(xy[p][1]); }
            o.T.push_back(carte[p]);
        }
        o.size = std::max(x1 - x0, y1 - y0);
        return o.X.size() > 20;
    }

    static std::vector<uint8_t> bord(const Maillage& m) {
        std::unordered_map<uint64_t, int> c;
        for (size_t t = 0; t < m.T.size(); t += 3) for (size_t e = 0; e < 3; ++e) ++c[arete(m.T[t + e], m.T[t + (e + 1) % 3])];
        std::vector<uint8_t> o(m.X.size(), 0);
        for (auto& k : c) if (k.second == 1) o[(size_t)(k.first >> 32)] = o[(size_t)(uint32_t)k.first] = 1;
        return o;
    }

    // ---------- éléments finis ----------
    static void derivees(const double* x, const double* y, double& A2, double* bx, double* by) {
        A2 = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
        for (int i = 0; i < 3; ++i) { const int j = (i + 1) % 3, k = (i + 2) % 3; bx[i] = (y[j] - y[k]) / A2; by[i] = (x[k] - x[j]) / A2; }
    }

    /** Triangle quadratique à neuf inconnues : gx et gy donnent les deux champs aux six nœuds. Sert à la flexion comme à la membrane. */
    static void raideur(const double (*gx)[9], const double (*gy)[9], const double* bx, const double* by, double A2, const double* D, double* K) {
        static const double PG[3][3] = {{.5, .5, 0}, {0, .5, .5}, {.5, 0, .5}};
        std::fill(K, K + 81, 0.);
        for (const double* l : PG) {
            double dx[6], dy[6], k[3][9] = {};
            for (int i = 0; i < 3; ++i) {
                const int j = (i + 1) % 3;
                dx[i] = (4 * l[i] - 1) * bx[i]; dy[i] = (4 * l[i] - 1) * by[i];
                dx[3 + i] = 4 * (l[i] * bx[j] + l[j] * bx[i]); dy[3 + i] = 4 * (l[i] * by[j] + l[j] * by[i]);
            }
            for (int n = 0; n < 6; ++n) for (int q = 0; q < 9; ++q) { k[0][q] += dx[n] * gx[n][q]; k[1][q] += dy[n] * gy[n][q]; k[2][q] += dy[n] * gx[n][q] + dx[n] * gy[n][q]; }
            for (int i = 0; i < 9; ++i) for (int r = 0; r < 3; ++r) {
                const double s = A2 / 6 * (D[r * 3] * k[0][i] + D[r * 3 + 1] * k[1][i] + D[r * 3 + 2] * k[2][i]);
                for (int j = 0; j < 9; ++j) K[i * 9 + j] += s * k[r][j];
            }
        }
    }
    static void dkt(const double* x, const double* y, const double* D, double* K) {
        double A2, bx[3], by[3], gx[6][9] = {}, gy[6][9] = {};
        derivees(x, y, A2, bx, by);
        for (int i = 0; i < 3; ++i) gx[i][3 * i + 1] = gy[i][3 * i + 2] = 1;
        for (int i = 0; i < 3; ++i) {
            const int j = (i + 1) % 3;
            const double dx = x[j] - x[i], dy = y[j] - y[i], L = std::hypot(dx, dy), s = dx / L, c = dy / L;
            double gs[9] = {}, gn[9] = {};
            gs[3 * j] = 1.5 / L; gs[3 * i] = -1.5 / L;
            for (int n : {i, j}) { gs[3 * n + 1] = -.25 * s; gs[3 * n + 2] = -.25 * c; gn[3 * n + 1] = .5 * c; gn[3 * n + 2] = -.5 * s; }
            for (int k = 0; k < 9; ++k) { gx[3 + i][k] = s * gs[k] + c * gn[k]; gy[3 + i][k] = c * gs[k] - s * gn[k]; }
        }
        raideur(gx, gy, bx, by, A2, D, K);
    }
    static void allman(const double* x, const double* y, const double* C, double* K) {
        double A2, bx[3], by[3], U[6][9] = {}, V[6][9] = {}, g[9];
        derivees(x, y, A2, bx, by);
        for (int i = 0; i < 3; ++i) U[i][3 * i] = V[i][3 * i + 1] = 1;
        for (int i = 0; i < 3; ++i) {
            const int j = (i + 1) % 3;
            const double dx = x[j] - x[i], dy = y[j] - y[i];
            double *a = U[3 + i], *b = V[3 + i];
            a[3 * i] = a[3 * j] = .5; b[3 * i + 1] = b[3 * j + 1] = .5;
            a[3 * i + 2] = -dy / 8; a[3 * j + 2] = dy / 8; b[3 * i + 2] = dx / 8; b[3 * j + 2] = -dx / 8;
        }
        raideur(U, V, bx, by, A2, C, K);
        for (int i = 0; i < 3; ++i) { g[3 * i] = by[i] / 2; g[3 * i + 1] = -bx[i] / 2; g[3 * i + 2] = 1. / 3; }
        const double q = .02 * C[8] * A2 / 2;
        for (int i = 0; i < 9; ++i) for (int j = 0; j < 9; ++j) K[i * 9 + j] += q * g[i] * g[j];
    }

    /** Renumérotation qui rapproche les voisins (Cuthill-McKee inverse) ; els : paquets de [k] nœuds. */
    static Vi renumeroter(int n, const Vi& els, int k) {
        std::vector<Vi> adj((size_t)n);
        for (size_t e = 0; e < els.size(); e += (size_t)k) for (int a = 0; a < k; ++a) for (int b = 0; b < k; ++b) if (a != b) adj[(size_t)els[e + (size_t)a]].push_back(els[e + (size_t)b]);
        for (Vi& v : adj) { std::sort(v.begin(), v.end()); v.erase(std::unique(v.begin(), v.end()), v.end()); }
        for (Vi& v : adj) std::stable_sort(v.begin(), v.end(), [&](int a, int b) { return adj[(size_t)a].size() < adj[(size_t)b].size(); });
        auto parcours = [&](int s) {
            Vi o = {s};
            std::vector<uint8_t> vu((size_t)n, 0);
            vu[(size_t)s] = 1;
            for (size_t i = 0; i < o.size(); ++i) for (int b : adj[(size_t)o[i]]) if (!vu[(size_t)b]) { vu[(size_t)b] = 1; o.push_back(b); }
            return o;
        };
        int s = 0;
        for (int i = 0; i < 3; ++i) s = parcours(s).back();
        Vi o = parcours(s), p((size_t)n, 0);
        std::reverse(o.begin(), o.end());
        for (size_t i = 0; i < o.size(); ++i) p[(size_t)o[i]] = (int)i;
        return p;
    }

    struct Systeme {
        int N;
        Vi debut, ptr;
        Vd A, M;
        Systeme(int n, int ddl, const Vi& els, int k, const Vi& p) : N(n * ddl), debut((size_t)N), ptr((size_t)N + 1, 0), M((size_t)N, 0) {
            std::iota(debut.begin(), debut.end(), 0);
            for (size_t e = 0; e < els.size(); e += (size_t)k) {
                int m = N;
                for (int a = 0; a < k; ++a) m = std::min(m, p[(size_t)els[e + (size_t)a]] * ddl);
                for (int a = 0; a < k; ++a) for (int d = 0; d < ddl; ++d) { int& f = debut[(size_t)(p[(size_t)els[e + (size_t)a]] * ddl + d)]; f = std::min(f, m); }
            }
            for (int i = 0; i < N; ++i) ptr[(size_t)i + 1] = ptr[(size_t)i] + i - debut[(size_t)i] + 1;
            A.assign((size_t)ptr[(size_t)N], 0);
        }
        double& operator()(int i, int j) { return A[(size_t)(ptr[(size_t)i] + j - debut[(size_t)i])]; }
    };

    static void tql2(Vd& d, Vd& e, int n, Vd& Z) {
        for (int i = 1; i < n; ++i) e[(size_t)i - 1] = e[(size_t)i];
        e[(size_t)n - 1] = 0;
        for (int l = 0; l < n; ++l) {
            for (int it = 0; it < 80; ++it) {
                int m = l;
                for (; m < n - 1; ++m) if (std::fabs(e[(size_t)m]) <= 1e-16 * (std::fabs(d[(size_t)m]) + std::fabs(d[(size_t)m + 1]))) break;
                if (m == l) break;
                double g = (d[(size_t)l + 1] - d[(size_t)l]) / (2 * e[(size_t)l]), r = std::hypot(g, 1.);
                g = d[(size_t)m] - d[(size_t)l] + e[(size_t)l] / (g + (g >= 0 ? r : -r));
                double s = 1, c = 1, p = 0;
                int i = m - 1;
                for (; i >= l; --i) {
                    double f = s * e[(size_t)i];
                    const double b = c * e[(size_t)i];
                    r = std::hypot(f, g);
                    e[(size_t)i + 1] = r;
                    if (r == 0) { d[(size_t)i + 1] -= p; e[(size_t)m] = 0; break; }
                    s = f / r; c = g / r; g = d[(size_t)i + 1] - p;
                    r = (d[(size_t)i] - g) * s + 2 * c * b;
                    p = s * r; d[(size_t)i + 1] = g + p; g = c * r - b;
                    double *a = &Z[(size_t)(i * n)], *q = a + n;
                    for (int k = 0; k < n; ++k) { f = q[k]; q[k] = s * a[k] + c * f; a[k] = c * a[k] - s * f; }
                }
                if (r == 0 && i >= l) continue;
                d[(size_t)l] -= p; e[(size_t)l] = g; e[(size_t)m] = 0;
            }
        }
    }

    /** Plus petits modes de K v = lam M v (Lanczos sur l'inverse décalé). Les vecteurs couvrent toutes les inconnues qui ont une masse, zéro ailleurs. */
    Modes propres(Systeme& S, const std::vector<Vd>& rigides, int voulu, double sigma) const {
        const int N = S.N;
        double* A = S.A.data();
        const int *deb = S.debut.data(), *ptr = S.ptr.data();
        for (int i = 0; i < N; ++i) A[ptr[i + 1] - 1] += sigma * S.M[(size_t)i];
        for (int i = 0; i < N; ++i) {
            if ((i & 31) == 0 && fini()) return {};
            const int fi = deb[i];
            double* oi = A + ptr[i] - fi;
            for (int j = fi; j < i; ++j) {
                const int fj = deb[j], k = std::max(fi, fj);
                const double* oj = A + ptr[j] - fj;
                oi[j] = (oi[j] - pdt(oi + k, oj + k, j - k)) / oj[j];
            }
            oi[i] = std::sqrt(std::max(oi[i] - pdt(oi + fi, oi + fi, i - fi), 1e-30));
        }
        Vi act;
        for (int i = 0; i < N; ++i) if (S.M[(size_t)i] > 0) act.push_back(i);
        // On travaille sur racine(M) v : les produits scalaires deviennent simples
        const int n = (int)act.size(), pas = std::min(n - (int)rigides.size(), (int)std::lround(voulu * 2.1) + 24);
        if (pas < 8) return {};
        Vd rm((size_t)n), al, be(1, 0), rhs((size_t)N);
        for (int i = 0; i < n; ++i) rm[(size_t)i] = std::sqrt(S.M[(size_t)act[(size_t)i]]);
        std::vector<Vd> base, Q;
        auto ortho = [&](Vd& v) { for (int r = 0; r < 2; ++r) for (auto* u : {&base, &Q}) for (const Vd& b : *u) plus(v.data(), b.data(), -pdt(v.data(), b.data(), n), n); };
        auto unir = [&](Vd& v) { const double l = 1 / std::sqrt(pdt(v.data(), v.data(), n)); for (double& x : v) x *= l; };
        for (const Vd& r : rigides) { Vd v((size_t)n); for (int i = 0; i < n; ++i) v[(size_t)i] = rm[(size_t)i] * r[(size_t)act[(size_t)i]]; ortho(v); unir(v); base.push_back(v); }
        Vd q((size_t)n);
        long long g = 12345;
        for (int i = 0; i < n; ++i) { g = g * 16807 % 2147483647; q[(size_t)i] = rm[(size_t)i] * ((double)g / 2147483647. - .5); }
        ortho(q); unir(q);
        for (int t = 0; t < pas; ++t) {
            if (fini()) return {};
            Q.push_back(q);
            std::fill(rhs.begin(), rhs.end(), 0.);
            for (int i = 0; i < n; ++i) rhs[(size_t)act[(size_t)i]] = rm[(size_t)i] * q[(size_t)i];
            for (int i = 0; i < N; ++i) { const double* o = A + ptr[i] - deb[i]; rhs[(size_t)i] = (rhs[(size_t)i] - pdt(o + deb[i], &rhs[(size_t)deb[i]], i - deb[i])) / o[i]; }
            for (int i = N - 1; i >= 0; --i) { const double* o = A + ptr[i] - deb[i]; const double v = rhs[(size_t)i] /= o[i]; plus(&rhs[(size_t)deb[i]], o + deb[i], -v, i - deb[i]); }
            Vd w((size_t)n);
            for (int i = 0; i < n; ++i) w[(size_t)i] = rm[(size_t)i] * rhs[(size_t)act[(size_t)i]];
            al.push_back(pdt(w.data(), q.data(), n));
            const double w0 = std::sqrt(pdt(w.data(), w.data(), n));
            ortho(w);
            const double l = std::sqrt(pdt(w.data(), w.data(), n));
            if (!(l >= 1e-13 * w0)) break;
            be.push_back(l);
            for (double& x : w) x /= l;
            q.swap(w);
        }
        const int st = (int)al.size();
        be.resize((size_t)st);
        Vd Z((size_t)(st * st), 0);
        for (int i = 0; i < st; ++i) Z[(size_t)(i * st + i)] = 1;
        tql2(al, be, st, Z);
        Vi ord((size_t)st);
        std::iota(ord.begin(), ord.end(), 0);
        std::sort(ord.begin(), ord.end(), [&](int a, int b) { return al[(size_t)a] > al[(size_t)b]; });
        ord.resize((size_t)std::min(voulu, st / 2));
        Modes r;
        for (int c : ord) {
            Vd v((size_t)n, 0), o((size_t)N, 0);
            for (int s = 0; s < st; ++s) plus(v.data(), Q[(size_t)s].data(), Z[(size_t)(c * st + s)], n);
            for (int i = 0; i < n; ++i) o[(size_t)act[(size_t)i]] = v[(size_t)i] / rm[(size_t)i];
            r.lam.push_back(1 / al[(size_t)c] - sigma);
            r.v.push_back(o);
        }
        return r;
    }

    Modes plaque(const Maillage& me, const Matiere& m, Vd& aire) const {
        const int n = (int)me.X.size();
        const double S = 1 / me.size, nu21 = m.nu * m.E2 / m.E1, den = 1 - m.nu * nu21, G = m.G > 0 ? m.G : m.E1 / (2 * (1 + m.nu));
        const double D[9] = {1, nu21, 0, nu21, m.E2 / m.E1, 0, 0, 0, G * den / m.E1};
        const Vi p = renumeroter(n, me.T, 3);
        Systeme s(n, 3, me.T, 3, p);
        for (size_t t = 0; t < me.T.size(); t += 3) {
            double x[3], y[3];
            M9 K;
            for (size_t i = 0; i < 3; ++i) { x[i] = me.X[(size_t)me.T[t + i]] * S; y[i] = me.Y[(size_t)me.T[t + i]] * S; }
            dkt(x, y, D, K);
            const double ar = ((x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])) / 2;
            for (int a = 0; a < 9; ++a) {
                const int i = p[(size_t)me.T[t + (size_t)(a / 3)]] * 3 + a % 3;
                if (a % 3 == 0) s.M[(size_t)i] += ar / 3;
                for (int b = 0; b < 9; ++b) { const int j = p[(size_t)me.T[t + (size_t)(b / 3)]] * 3 + b % 3; if (j <= i) s(i, j) += K[a * 9 + b]; }
            }
        }
        std::vector<Vd> rig(3, Vd((size_t)(3 * n), 0));
        aire.resize((size_t)n);
        for (int i = 0; i < n; ++i) {
            const size_t k = (size_t)(3 * p[(size_t)i]);
            rig[0][k] = 1; rig[1][k] = me.X[(size_t)i] * S; rig[2][k] = me.Y[(size_t)i] * S;
            aire[(size_t)i] = s.M[k];
        }
        return reduire(propres(s, rig, NM, 2), n, 3, 1, p);
    }

    static Modes reduire(Modes r, int n, int ddl, int garde, const Vi& p) {
        for (Vd& v : r.v) {
            Vd o((size_t)(n * garde));
            for (int i = 0; i < n; ++i) for (int d = 0; d < garde; ++d) o[(size_t)(i * garde + d)] = v[(size_t)(p[(size_t)i] * ddl + d)];
            v.swap(o);
        }
        return r;
    }

    Modes peau(const Maillage& me, Vd& aire) const {
        const int n = (int)me.X.size();
        const double S = 1 / me.size;
        const Vi p = renumeroter(n, me.T, 3);
        const std::vector<uint8_t> bd = bord(me);
        Systeme s(n, 1, me.T, 3, p);
        aire.assign((size_t)n, 0);
        double tot = 0;
        for (size_t t = 0; t < me.T.size(); t += 3) {
            const int* v = &me.T[t];
            double x[3], y[3];
            for (int i = 0; i < 3; ++i) { x[i] = me.X[(size_t)v[i]] * S; y[i] = me.Y[(size_t)v[i]] * S; }
            const double A2 = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
            tot += A2 / 2;
            for (int i = 0; i < 3; ++i) {
                aire[(size_t)v[i]] += A2 / 6;
                if (bd[(size_t)v[i]]) continue;
                const int I = p[(size_t)v[i]], a = (i + 1) % 3, b = (i + 2) % 3;
                s.M[(size_t)I] += A2 / 6;
                for (int j = 0; j < 3; ++j) if (!bd[(size_t)v[j]] && p[(size_t)v[j]] <= I) {
                    const int c = (j + 1) % 3, d = (j + 2) % 3;
                    s(I, p[(size_t)v[j]]) += ((y[a] - y[b]) * (y[c] - y[d]) + (x[b] - x[a]) * (x[d] - x[c])) / (2 * A2);
                }
            }
        }
        for (int i = 0; i < n; ++i) if (bd[(size_t)i]) s(p[(size_t)i], p[(size_t)i]) = 1;
        Modes r = reduire(propres(s, {}, NM, 2), n, 1, 1, p);
        const double h2 = tot * 2 / std::sqrt(3.) / n;
        for (double& l : r.lam) l *= 1 + l * h2 / 16;
        return r;
    }

    static std::vector<Vd> mouvements(int n, int ddl, const Vi& p, const Vd& P) {
        std::vector<Vd> r(6, Vd((size_t)(n * ddl), 0));
        for (int i = 0; i < n; ++i) {
            const size_t o = (size_t)(p[(size_t)i] * ddl);
            const V3 q = {P[(size_t)(3 * i)], P[(size_t)(3 * i + 1)], P[(size_t)(3 * i + 2)]};
            for (size_t k = 0; k < 3; ++k) {
                r[k][o + k] = 1;
                V3 a = {0, 0, 0};
                a[k] = 1;
                const V3 c = croix(a, q);
                for (size_t j = 0; j < 3; ++j) r[3 + k][o + j] = c[j];
            }
        }
        return r;
    }

    Modes coque(const Vd& P, const Vi& T, const V3& fib, const Matiere& m, double t) const {
        const int n = (int)P.size() / 3;
        const Vi p = renumeroter(n, T, 3);
        Systeme s(n, 6, T, 3, p);
        const double nu21 = m.nu * m.E2 / m.E1, den = 1 - m.nu * nu21, G = m.G > 0 ? m.G : m.E1 / (2 * (1 + m.nu));
        const double C0[9] = {1 / den, nu21 / den, 0, nu21 / den, m.E2 / m.E1 / den, 0, 0, 0, G / m.E1};
        for (size_t e = 0; e < T.size(); e += 3) {
            V3 g[3];
            for (size_t i = 0; i < 3; ++i) for (size_t k = 0; k < 3; ++k) g[i][k] = P[(size_t)(3 * T[e + i]) + k];
            const V3 ab = moins(g[1], g[0]), ac = moins(g[2], g[0]), e1 = unite(ab), cr = croix(ab, ac), e3 = unite(cr), e2 = croix(e3, e1);
            const double ar = std::sqrt(pt(cr, cr)) / 2, x[3] = {0, pt(ab, e1), pt(ac, e1)}, y[3] = {0, 0, pt(ac, e2)}, fx = pt(fib, e1), fy = pt(fib, e2), fl = std::hypot(fx, fy);
            const double c = fl > 1e-6 ? fx / fl : 1, d = fl > 1e-6 ? fy / fl : 0;
            const double R[9] = {c * c, d * d, c * d, d * d, c * c, -c * d, -2 * c * d, 2 * c * d, c * c - d * d};
            double C[9] = {};
            for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) for (int k = 0; k < 3; ++k) for (int l = 0; l < 3; ++l) C[i * 3 + j] += R[k * 3 + i] * C0[k * 3 + l] * R[l * 3 + j];
            M9 Kb, Km;
            dkt(x, y, C, Kb);
            allman(x, y, C, Km);
            // Inconnues du triangle en fonction de celles de l'espace : flexion puis membrane
            double tb[3][6] = {}, tm[3][6] = {};
            for (size_t k = 0; k < 3; ++k) { tb[0][k] = e3[k]; tb[1][3 + k] = -e2[k]; tb[2][3 + k] = e1[k]; tm[0][k] = e1[k]; tm[1][k] = e2[k]; tm[2][3 + k] = e3[k]; }
            const double kb = t * t * t / 12;
            for (int I = 0; I < 3; ++I) for (int k = 0; k < 3; ++k) s.M[(size_t)(p[(size_t)T[e + (size_t)I]] * 6 + k)] += ar * t / 3;
            for (int I = 0; I < 3; ++I) for (int J = 0; J < 3; ++J) for (int a = 0; a < 6; ++a) {
                const int gi = p[(size_t)T[e + (size_t)I]] * 6 + a;
                for (int b = 0; b < 6; ++b) {
                    const int gj = p[(size_t)T[e + (size_t)J]] * 6 + b;
                    if (gj > gi) continue;
                    double z = 0;
                    for (int q = 0; q < 3; ++q) for (int r = 0; r < 3; ++r) z += kb * tb[q][a] * Kb[(3 * I + q) * 9 + 3 * J + r] * tb[r][b] + t * tm[q][a] * Km[(3 * I + q) * 9 + 3 * J + r] * tm[r][b];
                    s(gi, gj) += z;
                }
            }
        }
        return reduire(propres(s, mouvements(n, 6, p, P), NM, t * t / 6), n, 6, 3, p);
    }

    // ---------- volumes ----------
    /** Gonflement : -lap(psi) = 1, zéro au bord, maximum 1. */
    static Vd gonfler(const Maillage& me, const std::vector<uint8_t>& bd) {
        const size_t n = me.X.size();
        struct Lien { size_t i, j; double k; };
        std::vector<Lien> E;
        Vd b(n, 0), dg(n, 0);
        const Vd &X = me.X, &Y = me.Y;
        for (size_t t = 0; t < me.T.size(); t += 3) {
            const size_t v[3] = {(size_t)me.T[t], (size_t)me.T[t + 1], (size_t)me.T[t + 2]};
            const double A2 = (X[v[1]] - X[v[0]]) * (Y[v[2]] - Y[v[0]]) - (X[v[2]] - X[v[0]]) * (Y[v[1]] - Y[v[0]]);
            for (int i = 0; i < 3; ++i) {
                b[v[i]] += A2 / 6;
                const size_t a = v[(i + 1) % 3], c = v[(i + 2) % 3];
                for (int j = 0; j < 3; ++j) {
                    const size_t d = v[(j + 1) % 3], e = v[(j + 2) % 3];
                    const double k = ((Y[a] - Y[c]) * (Y[d] - Y[e]) + (X[c] - X[a]) * (X[e] - X[d])) / (2 * A2);
                    if (!bd[v[i]] && !bd[v[j]]) E.push_back({v[i], v[j], k});
                    if (i == j) dg[v[i]] += k;
                }
            }
        }
        Vd x(n, 0), r(n), z(n), p, q(n);
        double rz = 0;
        for (size_t i = 0; i < n; ++i) { r[i] = bd[i] ? 0 : b[i]; z[i] = r[i] / dg[i]; rz += r[i] * z[i]; }
        p = z;
        const double r0 = rz;
        for (int it = 0; it < 400 && rz > 1e-14 * r0; ++it) {
            std::fill(q.begin(), q.end(), 0.);
            for (const Lien& l : E) q[l.i] += l.k * p[l.j];
            const double a = rz / pdt(p.data(), q.data(), (int)n);
            double w = 0;
            for (size_t i = 0; i < n; ++i) { x[i] += a * p[i]; r[i] -= a * q[i]; z[i] = r[i] / dg[i]; w += r[i] * z[i]; }
            for (size_t i = 0; i < n; ++i) p[i] = z[i] + w / rz * p[i];
            rz = w;
        }
        double mx = *std::max_element(x.begin(), x.end());
        if (mx <= 0) mx = 1;
        for (double& v : x) v = std::max(0., v / mx);
        return x;
    }

    static void bomber(const Maillage& me, double relief, Vd& P, Vi& T) {
        const Vd psi = gonfler(me, bord(me));
        const size_t n = me.X.size();
        const double cx = std::accumulate(me.X.begin(), me.X.end(), 0.) / (double)n, cy = std::accumulate(me.Y.begin(), me.Y.end(), 0.) / (double)n;
        P.clear();
        for (size_t i = 0; i < n; ++i) { P.push_back((me.X[i] - cx) / me.size); P.push_back((me.Y[i] - cy) / me.size); P.push_back(relief * (std::pow(psi[i], .7) - .4)); }
        T = me.T;
    }

    /** Objet tourné : la silhouette donne le rayon à chaque hauteur ; [ouvert] est la part coupée en bas. */
    static bool tourner(const Image& im, double ouvert, double cible, Vd& P, Vi& T) {
        if (im.plein() < im.W * im.H / 300) return false;
        std::vector<P2> pr;
        for (int y = 0; y < im.H; ++y) {
            int a = -1, b = -1;
            for (int x = 0; x < im.W; ++x) if (im.a[(size_t)(y * im.W + x)] > 127) { if (a < 0) a = x; b = x; }
            if (a >= 0) pr.push_back({(b - a + 1) / 2., (double)y});
        }
        const size_t h0 = pr.size();
        if (h0 < 12) return false;
        for (int r = 0; r < 4; ++r) {
            const std::vector<P2> o = pr;
            for (size_t i = 0; i < h0; ++i) pr[i][0] = (o[i ? i - 1 : 0][0] + 2 * o[i][0] + o[std::min(h0 - 1, i + 1)][0]) / 4;
        }
        if (ouvert > .01) pr.resize((size_t)std::max(8L, std::lround((double)h0 * (1 - ouvert)))); else pr.push_back({0, pr.back()[1] + .5});
        pr.insert(pr.begin(), {0, pr[0][1] - .5});
        double ar = 0, len = 0;
        for (size_t i = 1; i < pr.size(); ++i) { const double d = std::hypot(pr[i][0] - pr[i - 1][0], pr[i][1] - pr[i - 1][1]); len += d; ar += PI * (pr[i][0] + pr[i - 1][0]) * d; }
        const double h = std::sqrt(ar * 2 / std::sqrt(3.) / cible);
        const int m = std::max(4, (int)std::lround(len / (h * .87)));
        struct Anneau { int d, n; double o; };
        std::vector<Anneau> an;
        P.clear(); T.clear();
        size_t j = 0;
        double s = 0;
        for (int i = 0; i <= m; ++i) {
            const double t = len * i / m;
            double d;
            for (;;) { d = std::hypot(pr[j + 1][0] - pr[j][0], pr[j + 1][1] - pr[j][1]); if (s + d < t - 1e-9 && j + 2 < pr.size()) { s += d; ++j; } else break; }
            const double u = std::min(1., (t - s) / d), r = pr[j][0] + u * (pr[j + 1][0] - pr[j][0]), y = pr[j][1] + u * (pr[j + 1][1] - pr[j][1]);
            const int c = r < h * .3 ? 1 : std::max(5, (int)std::lround(2 * PI * r / h));
            an.push_back({(int)P.size() / 3, c, (i & 1) * .5});
            for (int q = 0; q < c; ++q) { const double a = 2 * PI * (q + (i & 1) * .5) / c; P.push_back(c == 1 ? 0 : r * std::cos(a)); P.push_back(y); P.push_back(c == 1 ? 0 : r * std::sin(a)); }
        }
        auto tri = [&](int a, int b, int c) { T.push_back(a); T.push_back(b); T.push_back(c); };
        for (size_t i = 0; i < (size_t)m; ++i) {
            const Anneau &A = an[i], &B = an[i + 1];
            if (A.n == 1 && B.n == 1) continue;
            if (A.n == 1) { for (int q = 0; q < B.n; ++q) tri(A.d, B.d + q, B.d + (q + 1) % B.n); continue; }
            if (B.n == 1) { for (int q = 0; q < A.n; ++q) tri(B.d, A.d + (q + 1) % A.n, A.d + q); continue; }
            int p = 0, q = 0;
            while (p < A.n || q < B.n) {
                if (q >= B.n || (p < A.n && (p + 1 + A.o) / A.n < (q + 1 + B.o) / B.n)) { tri(A.d + p % A.n, B.d + q % B.n, A.d + (p + 1) % A.n); ++p; }
                else { tri(A.d + p % A.n, B.d + q % B.n, B.d + (q + 1) % B.n); ++q; }
            }
        }
        // Centré, longueur 1, sans les points restés seuls
        double lo[3] = {1e9, 1e9, 1e9}, hi[3] = {-1e9, -1e9, -1e9};
        for (size_t i = 0; i < P.size(); ++i) { lo[i % 3] = std::min(lo[i % 3], P[i]); hi[i % 3] = std::max(hi[i % 3], P[i]); }
        const double L = std::max(hi[0] - lo[0], std::max(hi[1] - lo[1], hi[2] - lo[2]));
        Vi carte(P.size() / 3, -1);
        Vd o;
        for (int& t : T) {
            if (carte[(size_t)t] < 0) { carte[(size_t)t] = (int)o.size() / 3; for (size_t k = 0; k < 3; ++k) o.push_back((P[(size_t)(3 * t) + k] - (lo[k] + hi[k]) / 2) / L); }
            t = carte[(size_t)t];
        }
        P.swap(o);
        return P.size() > 60;
    }

    /** Bloc plein à bords arrondis : une couche de prismes, chacun en trois tétraèdres à dix nœuds. Renvoie la peau et ses mouvements. */
    Modes solide(const Maillage& me, const Matiere& m, double relief, Vd& P, Vi& T) const {
        const int nv = (int)me.X.size();
        const std::vector<uint8_t> bd = bord(me);
        const Vd psi = gonfler(me, bd);
        const double part = std::accumulate(bd.begin(), bd.end(), 0) > .62 * nv ? 1 : .35;
        const double cx = std::accumulate(me.X.begin(), me.X.end(), 0.) / nv, cy = std::accumulate(me.Y.begin(), me.Y.end(), 0.) / nv;
        std::vector<V3> V;
        for (int l = 0; l < 2; ++l) for (size_t i = 0; i < (size_t)nv; ++i) V.push_back({(me.X[i] - cx) / me.size, (me.Y[i] - cy) / me.size, relief * (part + (1 - part) * std::sqrt(psi[i])) * (l - .5)});
        std::unordered_map<uint64_t, int> milieux;
        auto mil = [&](int a, int b) {
            const uint64_t k = arete(a, b);
            auto it = milieux.find(k);
            if (it != milieux.end()) return it->second;
            const V3 A = V[(size_t)a], B = V[(size_t)b];
            V.push_back({(A[0] + B[0]) / 2, (A[1] + B[1]) / 2, (A[2] + B[2]) / 2});
            return milieux[k] = (int)V.size() - 1;
        };
        auto vol6 = [&](const int* q) { return pt(croix(moins(V[(size_t)q[1]], V[(size_t)q[0]]), moins(V[(size_t)q[2]], V[(size_t)q[0]])), moins(V[(size_t)q[3]], V[(size_t)q[0]])); };
        static const int AR[6][2] = {{0, 1}, {1, 2}, {2, 0}, {0, 3}, {1, 3}, {2, 3}};
        Vi els;
        for (size_t t = 0; t < me.T.size(); t += 3) {
            int a[3] = {me.T[t], me.T[t + 1], me.T[t + 2]};
            std::sort(a, a + 3);
            const int h[3] = {a[0] + nv, a[1] + nv, a[2] + nv};
            int q[3][4] = {{a[0], a[1], a[2], h[2]}, {a[0], a[1], h[1], h[2]}, {a[0], h[0], h[1], h[2]}};
            for (auto& e : q) {
                if (vol6(e) < 0) std::swap(e[0], e[1]);
                els.insert(els.end(), e, e + 4);
                for (auto& k : AR) els.push_back(mil(e[k[0]], e[k[1]]));
            }
        }
        const int n = (int)V.size();
        const Vi p = renumeroter(n, els, 10);
        Systeme s(n, 3, els, 10, p);
        const double e2 = m.E2 / m.E1, nu = m.nu, n23 = m.G > 0 ? .4 : nu, G = (m.G > 0 ? m.G : m.E1 / (2 * (1 + nu))) / m.E1, G23 = e2 / (2 * (1 + n23));
        const double b = -nu, c = 1 / e2, d = -n23 / e2, det = c * c - d * d - 2 * b * b * (c - d);
        double C[3][3] = {{(c * c - d * d) / det, -b * (c - d) / det, -b * (c - d) / det}, {0, (c - b * b) / det, (b * b - d) / det}, {0, 0, (c - b * b) / det}};
        C[1][0] = C[0][1]; C[2][0] = C[0][2]; C[2][1] = C[1][2];
        const double GG[3][3] = {{0, G, G}, {G, 0, G23}, {G, G23, 0}};
        for (size_t t = 0; t < els.size(); t += 10) {
            if (fini()) return {};
            const int* q = &els[t];
            const double six = vol6(q);
            V3 L[4];
            for (int i = 0; i < 4; ++i) {
                int o[3], k = 0;
                for (int j = 0; j < 4; ++j) if (j != i) o[k++] = q[j];
                const V3 O = V[(size_t)o[0]], g = croix(moins(V[(size_t)o[1]], O), moins(V[(size_t)o[2]], O));
                const double z = pt(g, moins(V[(size_t)q[i]], O));
                L[i] = {g[0] / z, g[1] / z, g[2] / z};
            }
            double K[30][30] = {};
            for (int gp = 0; gp < 4; ++gp) {
                double l[4];
                V3 D[10];
                for (int i = 0; i < 4; ++i) { l[i] = i == gp ? .58541020 : .13819660; for (size_t k = 0; k < 3; ++k) D[i][k] = L[i][k] * (4 * l[i] - 1); }
                for (int e = 0; e < 6; ++e) for (size_t k = 0; k < 3; ++k) D[4 + e][k] = 4 * (l[AR[e][0]] * L[AR[e][1]][k] + l[AR[e][1]] * L[AR[e][0]][k]);
                for (int I = 0; I < 10; ++I) for (int J = 0; J < 10; ++J) for (size_t u = 0; u < 3; ++u) for (size_t v = 0; v < 3; ++v) {
                    double z = C[u][v] * D[I][u] * D[J][v] + GG[u][v] * D[I][v] * D[J][u];
                    if (u == v) for (size_t k = 0; k < 3; ++k) z += GG[u][k] * D[I][k] * D[J][k];
                    K[3 * I + (int)u][3 * J + (int)v] += six / 24 * z;
                }
            }
            for (int I = 0; I < 10; ++I) for (int u = 0; u < 3; ++u) {
                const int gi = p[(size_t)q[I]] * 3 + u;
                s.M[(size_t)gi] += six / 6 * (I < 4 ? 1. / 36 : 4. / 27);
                for (int J = 0; J < 10; ++J) for (int v = 0; v < 3; ++v) { const int gj = p[(size_t)q[J]] * 3 + v; if (gj <= gi) s(gi, gj) += K[3 * I + u][3 * J + v]; }
            }
        }
        Vd plat;
        for (const V3& v : V) plat.insert(plat.end(), v.begin(), v.end());
        Modes r = propres(s, mouvements(n, 3, p, plat), 90, relief * relief / 6);
        // La peau : faces vues une seule fois, coupées en quatre
        struct Face { int a, b, c, vues; };
        std::vector<Face> F;
        std::unordered_map<uint64_t, size_t> ou;
        static const int FA[4][3] = {{0, 2, 1}, {0, 1, 3}, {1, 2, 3}, {2, 0, 3}};
        for (size_t t = 0; t < els.size(); t += 10) for (auto& f : FA) {
            const int a = els[t + (size_t)f[0]], bb = els[t + (size_t)f[1]], cc = els[t + (size_t)f[2]];
            int z[3] = {a, bb, cc};
            std::sort(z, z + 3);
            const uint64_t k = ((uint64_t)z[0] << 42) | ((uint64_t)z[1] << 21) | (uint64_t)z[2];
            auto it = ou.find(k);
            if (it == ou.end()) { ou[k] = F.size(); F.push_back({a, bb, cc, 1}); } else ++F[it->second].vues;
        }
        Vi carte((size_t)n, -1), inv;
        P.clear(); T.clear();
        for (const Face& f : F) if (f.vues == 1) {
            const int x = mil(f.a, f.b), y = mil(f.b, f.c), z = mil(f.c, f.a);
            for (int i : {f.a, x, z, x, f.b, y, z, y, f.c, x, y, z}) {
                if (carte[(size_t)i] < 0) { carte[(size_t)i] = (int)inv.size(); inv.push_back(i); P.insert(P.end(), V[(size_t)i].begin(), V[(size_t)i].end()); }
                T.push_back(carte[(size_t)i]);
            }
        }
        for (Vd& v : r.v) {
            Vd o(inv.size() * 3);
            for (size_t i = 0; i < inv.size(); ++i) for (size_t k = 0; k < 3; ++k) o[3 * i + k] = v[(size_t)(3 * p[(size_t)inv[i]]) + k];
            v.swap(o);
        }
        return r;
    }

    static void surface(const Vd& P, const Vi& T, Vd& N, Vd& aire) {
        N.assign(P.size(), 0);
        aire.assign(P.size() / 3, 0);
        for (size_t t = 0; t < T.size(); t += 3) {
            V3 g[3];
            for (size_t i = 0; i < 3; ++i) for (size_t k = 0; k < 3; ++k) g[i][k] = P[(size_t)(3 * T[t + i]) + k];
            const V3 x = croix(moins(g[1], g[0]), moins(g[2], g[0]));
            for (size_t i = 0; i < 3; ++i) { aire[(size_t)T[t + i]] += std::sqrt(pt(x, x)) / 6; for (size_t k = 0; k < 3; ++k) N[(size_t)(3 * T[t + i]) + k] += x[k]; }
        }
        for (size_t i = 0; i < N.size(); i += 3) { const V3 u = unite({N[i], N[i + 1], N[i + 2]}); N[i] = u[0]; N[i + 1] = u[1]; N[i + 2] = u[2]; }
    }

    // ---------- table : ce que le moteur a besoin de savoir de chaque mode (voir calculer() dans objets.cjs) ----------
    bool ranger(const Modes& r, const std::vector<V3>& X, const Vd& aire, const Vd& N, int vol, bool bol, uint8_t* t) const {
        const size_t n = X.size();
        const bool plat = vol == PLAQUE || vol == PEAU, tourne = vol == TOURNE;
        auto rayon = [&](size_t i) { return tourne ? X[i][1] : std::hypot(X[i][0], X[i][1]); };
        std::vector<size_t> cand;
        double r0 = 1e9, r1 = -1e9;
        size_t bout = 0;
        for (size_t i = 0; i < n; ++i) if (aire[i] > 0 && (tourne ? X[i][2] > -.02 : vol != PLEIN || X[i][2] >= 0)) {
            cand.push_back(i);
            const double q = rayon(i);
            r0 = std::min(r0, q);
            if (q > r1) { r1 = q; bout = i; }
        }
        if (cand.size() < 6) return false;
        const double dir = std::atan2(X[bout][1], X[bout][0]) + (plat ? .13 : 0);
        struct Touche { double w; size_t i; };
        std::vector<Touche> pts[PTS];
        for (int j = 0; j < PTS; ++j) {
            const double q = (j + .35) / (PTS - .3) * (vol == PEAU ? .93 : 1), rc = r0 + (r1 - r0) * (bol ? 1 - q : q);
            std::vector<Touche> sc;
            for (size_t i : cand) {
                double e;
                if (tourne) e = std::hypot(std::hypot(X[i][1] - rc, .5 * (X[i][0] - .2 * std::max(0., X[i][2]))), X[i][2] < 0 ? 1. : 0.);
                else {
                    double d = std::atan2(X[i][1], X[i][0]) - dir;
                    d = std::atan2(std::sin(d), std::cos(d));
                    e = std::hypot(std::hypot(rayon(i) - rc, .4 * d * std::max(.05, rayon(i))), vol == PLEIN ? .3 * (X[i][2] - .14) : 0.);
                }
                sc.push_back({e, i});
            }
            std::partial_sort(sc.begin(), sc.begin() + 3, sc.end(), [](const Touche& a, const Touche& b) { return a.w < b.w; });
            sc.resize(3);
            double s = 0;
            for (Touche& a : sc) { a.w = 1 / (a.w + .004); s += a.w; }
            for (Touche& a : sc) a.w /= s;
            pts[j] = sc;
        }
        size_t a0 = 0, b0 = 0;
        if (vol == PEAU) {
            double ma = 1e9, mb = 1e9;
            for (size_t i = 0; i < n; ++i) { const double a = std::hypot(X[i][0] + .2, X[i][1] - .12), b = std::hypot(X[i][0] - .2, X[i][1] - .12); if (a < ma) { ma = a; a0 = i; } if (b < mb) { mb = b; b0 = i; } }
        } else for (size_t i = 0; i < n; ++i) { const double u = X[i][0] + .31 * X[i][1]; if (u < X[a0][0] + .31 * X[a0][1]) a0 = i; if (u > X[b0][0] + .31 * X[b0][1]) b0 = i; }
        // Chemin de chaque nœud à chaque oreille, pour douze fréquences
        double at = 0;
        for (double a : aire) at += a;
        std::vector<float> co(2 * KL * n), si(2 * KL * n);
        for (int e = 0; e < 2; ++e) {
            const double dx = e ? .35 : -.35;
            Vd d(n);
            double rm = 0;
            for (size_t i = 0; i < n; ++i) {
                const V3& p = X[i];
                d[i] = vol == PEAU ? std::sqrt((p[0] - dx - .2) * (p[0] - dx - .2) + (p[1] + .4) * (p[1] + .4) + .35) : vol == PLAQUE ? std::sqrt((p[0] - dx) * (p[0] - dx) + (p[1] - .12) * (p[1] - .12) + .3)
                     : std::sqrt((p[0] - dx - .28) * (p[0] - dx - .28) + (p[1] + .5) * (p[1] + .5) + (p[2] - .62) * (p[2] - .62));
                rm += d[i] * aire[i] / at;
            }
            for (int q = 0; q < KL; ++q) {
                if (fini()) return false;
                const double kl = .1 * std::pow(4000., q / (KL - 1.));
                for (size_t i = 0; i < n; ++i) { const float w = (float)(kl * (d[i] - rm)), a = (float)(aire[i] / d[i]); const size_t o = (size_t)(e * KL + q) * n + i; co[o] = a * std::cos(w); si[o] = a * std::sin(w); }
            }
        }
        const int nm = std::min(NM, (int)r.lam.size());
        std::memset(t, 0, TAILLE_OBJET);
        auto reel = [&](size_t o, double v) { const float f = (float)v; std::memcpy(t + o, &f, 4); };
        const uint32_t nb = (uint32_t)nm;
        std::memcpy(t, &nb, 4);
        reel(4, at);
        std::vector<float> u(n);
        for (int k = 0; k < nm; ++k) {
            if (fini()) return false;
            const Vd& v = r.v[(size_t)k];
            double sn = 0, st = 0, vo = 0;
            for (size_t i = 0; i < n; ++i) {
                const double x = plat ? v[i] : v[3 * i] * N[3 * i] + v[3 * i + 1] * N[3 * i + 1] + v[3 * i + 2] * N[3 * i + 2];
                u[i] = (float)x;
                sn += x * x * aire[i];
                st += (plat ? x * x : v[3 * i] * v[3 * i] + v[3 * i + 1] * v[3 * i + 1] + v[3 * i + 2] * v[3 * i + 2]) * aire[i];
                vo += x * aire[i];
            }
            double p[PTS], g[2 * KL], mp = std::max(1e-9, (double)std::max(std::fabs(u[a0]), std::fabs(u[b0]))), mg = 1e-12;
            for (int j = 0; j < PTS; ++j) { p[j] = 0; for (const Touche& h : pts[j]) p[j] += h.w * u[h.i]; mp = std::max(mp, std::fabs(p[j])); }
            for (size_t q = 0; q < 2 * KL; ++q) {
                float re = 0, im = 0;
                const float *c = &co[q * n], *s = &si[q * n];
                for (size_t i = 0; i < n; ++i) { re += c[i] * u[i]; im += s[i] * u[i]; }
                g[q] = (re < 0 ? -1. : 1.) * std::hypot((double)re, (double)im);
                mg = std::max(mg, std::fabs(g[q]));
            }
            const size_t o = 8 + (size_t)k * OCT;
            reel(o, std::max(0., r.lam[(size_t)k])); reel(o + 4, mp); reel(o + 8, mg); reel(o + 12, vol == PEAU ? vo : sn / st);
            for (int j = 0; j < PTS; ++j) t[o + 16 + (size_t)j] = (uint8_t)(int8_t)std::lround(127 * p[j] / mp);
            for (size_t q = 0; q < 2 * KL; ++q) t[o + 32 + q] = (uint8_t)(int8_t)std::lround(127 * (g[q] < 0 ? -1 : 1) * std::sqrt(std::fabs(g[q]) / mg));
            const size_t ct = 8 + NM * OCT + 2 * (size_t)k;
            t[ct] = (uint8_t)(int8_t)std::lround(127 * u[a0] / mp);
            t[ct + 1] = (uint8_t)(int8_t)std::lround(127 * u[b0] / mp);
        }
        return true;
    }
};

}  // namespace fm
