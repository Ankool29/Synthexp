// L'écran DESSIN : le trait du doigt devient une image, et un fil de fond en calcule les résonances.
// Fil audio : ni verrou ni allocation. Il remplit la commande, réveille l'ouvrier par un sémaphore, et recopie le résultat quand il est prêt.
#pragma once
#include <pthread.h>
#include <semaphore.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace dessin {

constexpr int COL = 30, LIG = 20, PAS = 8, W = COL * PAS, H = LIG * PAS, NB_BLOCS = 100, OCTETS = W * H / 8;
enum Outil { NOUVELLE, AJOUTER, FIL, PERCER };
enum Etat { VIDE, CALCUL, PRETE, TROP_PETITE };

struct Cle {
    uint32_t version = 0;  // du dessin ; 0 : aucun
    int corps = 0, matiere = 0, famille = 0;
    float finesse = 0;
    bool egale(const Cle& c) const { return version == c.version && corps == c.corps && famille == c.famille && std::fabs(finesse - c.finesse) <= .025f * (finesse + c.finesse) / 2; }
};
struct Table {
    Cle cle;
    bool bonne = false;
    uint8_t octets[fm::TAILLE_OBJET];
};

class Planche {
public:
    std::atomic<bool> bouge{false};  // le doigt a changé X ou Y

    Planche() : image(W, H), avant(W, H), etiquettes((size_t)(W * H)), pile((size_t)(W * H)), travail(W, H) {
        sem_init(&reveil, 0, 0);
        pthread_attr_t a;
        pthread_attr_init(&a);
        pthread_attr_setstacksize(&a, 512 * 1024);  // la MPC verrouille la mémoire : pas de pile de 8 Mo
        pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED);  // jamais la priorité du fil audio
        pthread_attr_setschedpolicy(&a, SCHED_OTHER);
        ouvrier = pthread_create(&fil, &a, [](void* p) -> void* { ((Planche*)p)->travailler(); return nullptr; }, this) == 0;
        pthread_attr_destroy(&a);
    }
    ~Planche() {
        quitter = stop = true;
        sem_post(&reveil);
        if (ouvrier) pthread_join(fil, nullptr);
        sem_destroy(&reveil);
    }
    Planche(const Planche&) = delete;
    Planche& operator=(const Planche&) = delete;

    // ---------- fil audio ----------
    void oublierDoigt(float x, float y) { px = x; py = y; bouge = false; repos = 0; trace = false; finition = 0; nettoyer(); }
    bool pleine() const { return surface >= W * H / 300; }

    /** Suit le doigt. Vrai quand un trait vient d'être achevé, ou que le dessin a changé. */
    bool avancer(float dt, float x, float y, int outil) {
        temps += dt;
        if (finition) { achever(); const bool r = change; change = false; return r; }
        // X et Y arrivent l'un après l'autre : on attend 5 ms pour lire la paire complète
        if (bouge.exchange(false, std::memory_order_acquire) && repos <= 0) repos = .005f;
        if (repos > 0 && (repos -= dt) <= 0 && (x != px || y != py)) {
            px = x; py = y;
            if (!trace) { trace = true; n = 0; outilTrait = outil; nettoyer(); }
            ajouter(x * W, (1 - y) * H);
            dernier = temps;
        }
        if (trace && temps - dernier > .35) { trace = false; finition = 1; }
        const bool r = change;
        change = false;
        return r;
    }
    void effacer() { garder(); std::fill(image.a.begin(), image.a.end(), (uint8_t)0); nettoyer(); trace = false; finition = 0; nouvelle(); }
    void annuler() { image.a.swap(avant.a); nettoyer(); trace = false; finition = 0; nouvelle(); }

    /** Six carreaux : ce que montre l'écran, le trait en cours compris. */
    int bloc(int b) const {
        int v = 0;
        for (int j = 0; j < 6; ++j) {
            const int l = b / 10 * 2 + j / 3, c = b % 10 * 3 + j % 3;
            bool d = compte[l][c] >= PAS * PAS * 3 / 10;
            if (trait[l][c]) d = outilTrait != PERCER;
            else if ((trace || finition) && outilTrait == NOUVELLE) d = false;
            v |= (int)d << j;
        }
        return v;
    }
    int etat() const { return !surface ? VIDE : !pleine() || refuse() ? TROP_PETITE : voulu[0].version != version ? CALCUL : !actif || bonne(0) ? PRETE : CALCUL; }
    const Table* table(int k) const { return tables[k].bonne && surface ? &tables[k] : nullptr; }

    /** Ce qu'il faut pouvoir jouer : l'objet, et celui qu'il devient. */
    void vouloir(Cle a, Cle b, bool utile) {
        a.version = b.version = version;
        voulu[0] = a; voulu[1] = b;
        actif = utile && pleine();
        if (etape.load(std::memory_order_acquire) == OCCUPE && !(actif && (commande.egale(a) || commande.egale(b)))) stop = true;
        lancer();
    }
    /** Vrai si une table vient d'arriver. */
    bool recolter() {
        if (etape.load(std::memory_order_acquire) != FINI) return false;
        bool neuf = false;
        if (resultat.bonne) for (int k = 0; k < 2; ++k) if (voulu[k].egale(resultat.cle)) { tables[k] = resultat; neuf = true; }
        if (!resultat.bonne && !stop) { refusVersion = resultat.cle.version; refusCorps = resultat.cle.corps; }
        etape.store(LIBRE, std::memory_order_release);
        lancer();
        return neuf;
    }
    /** Vrai tant que rien n'a été dessiné depuis l'ouverture du projet : la grille enregistrée est déjà la bonne. */
    bool intacte() const { return versionLue == version && !trace && !finition; }
    void recharger() {
        if (!arrive.exchange(false, std::memory_order_acquire)) return;
        for (int i = 0; i < W * H; ++i) image.a[(size_t)i] = attente[i / 8] >> (i % 8) & 1 ? 255 : 0;
        nouvelle();
        versionLue = version;
    }

    // ---------- fil d'interface : projet enregistré ou ouvert ----------
    void enregistrer(std::vector<uint8_t>& o) const {
        o.assign(1 + OCTETS, 0);
        o[0] = 1;
        for (int i = 0; i < W * H; ++i) if (image.a[(size_t)i] > 127) o[(size_t)(1 + i / 8)] |= (uint8_t)(1 << (i % 8));
    }
    void lire(const uint8_t* d, size_t taille) {
        if (taille < 1 + OCTETS || d[0] != 1) return;
        std::memcpy(attente, d + 1, OCTETS);
        arrive.store(true, std::memory_order_release);
    }

private:
    enum { LIBRE, OCCUPE, FINI };
    static constexpr int MAXI = 4000;
    fm::Image image, avant;
    std::vector<int> etiquettes, pile;
    bool trait[LIG][COL] = {}, trace = false, change = false, actif = false;
    int compte[LIG][COL] = {}, n = 0, outilTrait = 0, surface = 0, finition = 0, suite = 0;
    float tx[MAXI], ty[MAXI], px = .5f, py = .5f, repos = 0;
    double temps = 0, dernier = 0;
    uint32_t version = 0, refusVersion = 0, versionLue = 0xffffffffu;
    int refusCorps = 0;
    Cle voulu[2];
    bool refuse() const { return version && refusVersion == version && refusCorps == voulu[0].corps; }
    Table tables[2];
    uint8_t attente[OCTETS] = {};
    std::atomic<bool> arrive{false};

    // Entre les deux fils : [etape] dit à qui appartiennent commande, travail et resultat
    Cle commande;
    fm::Image travail;
    Table resultat;
    std::atomic<int> etape{LIBRE};
    std::atomic<bool> stop{false}, quitter{false};
    sem_t reveil;
    pthread_t fil;
    bool ouvrier = false;

    bool bonne(int k) const { return tables[k].bonne && tables[k].cle.egale(voulu[k]); }
    void lancer() {
        if (!actif || !ouvrier || refuse() || etape.load(std::memory_order_acquire) != LIBRE) return;
        for (int k = 0; k < 2; ++k) if (!bonne(k)) {
            if (bonne(1 - k) && voulu[k].egale(voulu[1 - k])) { tables[k] = tables[1 - k]; continue; }
            commande = voulu[k];
            travail.a = image.a;  // même taille : pas d'allocation
            stop = false;
            etape.store(OCCUPE, std::memory_order_release);
            sem_post(&reveil);
            return;
        }
    }
    void travailler() {
        setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
        fm::Resolveur r;
        r.stop = &stop;
        for (;;) {
            while (sem_wait(&reveil) != 0) {}
            if (quitter) return;
            if (etape.load(std::memory_order_acquire) != OCCUPE) continue;
            resultat.cle = commande;
            try { resultat.bonne = r.calculer(travail, commande.corps, commande.matiere, commande.finesse, resultat.octets); }
            catch (...) { resultat.bonne = false; }  // mémoire pleine : la MPC ne doit pas tomber
            etape.store(FINI, std::memory_order_release);
        }
    }

    void nettoyer() { std::memset(trait, 0, sizeof trait); }
    void garder() { avant.a = image.a; }
    void nouvelle() {
        ++version;
        change = true;
        surface = 0;
        std::memset(compte, 0, sizeof compte);
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) if (image.a[(size_t)(y * W + x)] > 127) { ++surface; ++compte[y / PAS][x / PAS]; }
    }
    void ajouter(float x, float y) {
        if (n >= MAXI) return;
        x = std::min(std::max(x, 0.f), W - .01f); y = std::min(std::max(y, 0.f), H - .01f);
        const float ax = n ? tx[n - 1] : x, ay = n ? ty[n - 1] : y;
        tx[n] = x; ty[n] = y; ++n;
        const int pas = 1 + (int)(std::max(std::fabs(x - ax), std::fabs(y - ay)) / 2);
        for (int i = 0; i <= pas; ++i) { const float u = (float)i / (float)pas; trait[(int)(ay + (y - ay) * u) / PAS][(int)(ax + (x - ax) * u) / PAS] = true; }
    }
    /** Le trait devient surface, un peu à chaque passage : le fil audio n'a que trois millisecondes devant lui. */
    void achever() {
        const int k = finition++;
        if (k == 1) {
            garder();
            if (outilTrait == NOUVELLE) std::fill(image.a.begin(), image.a.end(), (uint8_t)0);
            suite = n < 3 && outilTrait != FIL ? 1 << 20 : 0;
        } else if (k == 2) {
            if (outilTrait == FIL) for (int q = 0; q < 6 && suite < n; ++q) tige(suite++);
            else for (int q = 0; q < 20 && suite < H; ++q) remplir(suite++);
            if (suite < (outilTrait == FIL ? n : H)) finition = 2;
        } else if (k == 3) image.unSeulMorceau(etiquettes, pile);
        else { finition = 0; nettoyer(); nouvelle(); }
    }
    void tige(int i) {
        const float r = 6.5f, ax = tx[i ? i - 1 : 0], ay = ty[i ? i - 1 : 0], dx = tx[i] - ax, dy = ty[i] - ay, l = dx * dx + dy * dy + 1e-9f;
        const int x0 = std::max(0, (int)(std::min(ax, tx[i]) - r)), x1 = std::min(W - 1, (int)(std::max(ax, tx[i]) + r)), y0 = std::max(0, (int)(std::min(ay, ty[i]) - r)), y1 = std::min(H - 1, (int)(std::max(ay, ty[i]) + r));
        for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
            const float qx = (float)x + .5f - ax, qy = (float)y + .5f - ay, u = std::min(1.f, std::max(0.f, (qx * dx + qy * dy) / l)), ex = qx - u * dx, ey = qy - u * dy;
            if (ex * ex + ey * ey < r * r) image.a[(size_t)(y * W + x)] = 255;
        }
    }
    void remplir(int y) {
        const float v = (float)y + .5f;
        for (int i = 0, j = n - 1; i < n; j = i++) if ((ty[i] > v) != (ty[j] > v)) {  // chaque bord croisé inverse le dedans et le dehors
            const int x0 = std::max(0, (int)std::ceil((tx[j] - tx[i]) * (v - ty[i]) / (ty[j] - ty[i]) + tx[i] - .5f));
            if (x0 < W) ligne[x0] ^= 1;
        }
        bool dedans = false;
        for (int x = 0; x < W; ++x) { dedans ^= ligne[x] != 0; if (dedans) image.a[(size_t)(y * W + x)] = outilTrait == PERCER ? 0 : 255; ligne[x] = 0; }
    }
    uint8_t ligne[W] = {};
};

}  // namespace dessin
