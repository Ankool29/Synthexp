// Essai muet : le doigt sur un XYPad (ou des points posés un par un) dessine une forme montrée par une grille de carreaux.
// La grille est faite de blocs de 3 x 2 carreaux : un paramètre par bloc, une image par combinaison (64).
#include "../../../framework/mpc_plugin.h"
#include <algorithm>

namespace {
constexpr int COL = 30, LIG = 20, BC = COL / 3, BL = LIG / 2, NB_BLOCS = BC * BL, TC = 15, TL = 10, RIEN = TC * TL;
enum { VOLUME, X, Y, TOUCHE, EFFACER, REMPLIR, NB_POINTS, RYTHME, ECART, BLOCS };

class EssaiDessin : public mpc::Plugin {
public:
    static mpc::PluginInfo description() {
        mpc::PluginInfo i;
        i.name = "EssaiDessin"; i.vendor = "Ankool29"; i.uniqueId = MPC_FOURCC('A', 'k', 'D', 'e'); i.version = 1000;
        i.isInstrument = true; i.numInputs = 0; i.numOutputs = 2;
        return i;
    }
    EssaiDessin() : mpc::Plugin(description()) {
        using namespace mpc;
        addParam(floatParam("volume", "VOLUME", 0, 100, 70, "", 0));
        addParam(floatParam("x", "X", 0, 1, .5f));
        addParam(floatParam("y", "Y", 0, 1, .5f));
        std::vector<std::string> cases;  // des noms : l'écran de la MPC en a besoin pour ses boutons
        for (int i = 0; i < RIEN; ++i) cases.push_back("c" + std::to_string(i));
        cases.push_back("rien");
        addParam(choiceParam("touche", "TOUCHE", cases, RIEN));
        addParam(boolParam("effacer", "EFFACER", false));
        addParam(boolParam("remplir", "REMPLIR", false));
        addParam(intParam("points", "POINTS", 0, 5000, 0));
        addParam(intParam("rythme", "RYTHME", 0, 400, 0));
        addParam(intParam("ecart", "ECART", 0, 100, 0));
        for (int b = 0; b < NB_BLOCS; ++b) addParam(intParam(("b" + std::to_string(b)).c_str(), ("BLOC " + std::to_string(b)).c_str(), 0, 63, 0));
    }
    void reset() override { pret = false; }
    void parameterChanged(int i, float) override { if (i == X || i == Y) bouge.store(true, std::memory_order_release); }
    bool formatValue(int i, float x, std::string& s) override {
        char t[32];
        if (i == RYTHME) std::snprintf(t, sizeof t, "%.0f par seconde", (double)x);
        else if (i == ECART) std::snprintf(t, sizeof t, "%.0f %% de l'ecran", (double)x);
        else return false;
        s = t;
        return true;
    }

    void process(mpc::ProcessContext& c) override {
        const float dt = (float)c.numFrames / (float)c.sampleRate;
        temps += dt;
        if (!pret) {  // au chargement, X et Y sont rétablis sans que personne ne touche l'écran
            pret = true;
            bouge = false;
            px = get(X); py = get(Y);
            vider();
        }
        // X et Y arrivent l'un après l'autre : on attend 5 ms pour lire la paire complète
        if (bouge.exchange(false, std::memory_order_acquire) && attente <= 0) attente = .005f;
        if (attente > 0 && (attente -= dt) <= 0) {
            const float x = get(X), y = get(Y);
            if (x != px || y != py) doigt(px = x, py = y);
        }
        if (trace && temps - dernier > .4f) { trace = false; remplir(); }
        if (getBool(EFFACER)) { changer(EFFACER, 0); vider(); }
        if (getBool(REMPLIR)) { changer(REMPLIR, 0); remplir(); poses = false; }
        const int t = getInt(TOUCHE);
        if (t < RIEN) {
            changer(TOUCHE, RIEN);
            if (!poses) { vider(); poses = true; }
            ajouter(((float)(t % TC) + .5f) / TC, ((float)(t / TC) + .5f) / TL);
        }
        // Au plus huit blocs par passage : l'écran n'a pas besoin de plus
        int envois = 0;
        for (int k = 0; k < NB_BLOCS && envois < 8; ++k) {
            const int b = tour = (tour + 1) % NB_BLOCS;
            int v = 0;
            for (int j = 0; j < 6; ++j) v |= (int)carreau[b / BC * 2 + j / 3][b % BC * 3 + j % 3] << j;
            if (getInt(BLOCS + b) != v) { changer(BLOCS + b, (float)v); ++envois; }
        }
    }

private:
    void changer(int i, float x) { set(i, x); notifyHostParameterChanged(i); }
    void vider() {
        std::memset(carreau, 0, sizeof carreau);
        n = 0; pire = 0; trace = poses = false;
        mesurer(0);
    }
    void mesurer(int rythme) {
        const int v[3] = {n, std::min(rythme, 400), (int)std::lround(pire * 100)};
        for (int k = 0; k < 3; ++k) if (getInt(NB_POINTS + k) != v[k]) changer(NB_POINTS + k, (float)v[k]);
    }
    void doigt(float x, float y) {
        y = 1 - y;  // un XYPad compte vers le haut
        const float d = n ? std::hypot(x - tx[n - 1], y - ty[n - 1]) : 1;
        // Doigt immobile puis reparti du même endroit : même trait
        const bool suite = n > 0 && !poses && (trace || d < .04f);
        if (!suite) { vider(); debut = temps; }
        else pire = std::max(pire, d);
        trace = true;
        dernier = temps;
        ajouter(x, y);
        if (n > 5) mesurer((int)((float)(n - 1) / std::max(.01, temps - debut)));
    }
    void ajouter(float x, float y) {
        if (n >= MAXI) return;
        x = std::min(std::max(x, 0.f), 1.f); y = std::min(std::max(y, 0.f), 1.f);
        const float ax = n ? tx[n - 1] : x, ay = n ? ty[n - 1] : y;
        tx[n] = x; ty[n] = y; ++n;
        ligne(ax, ay, x, y);
        if (poses) mesurer(0);
    }
    void ligne(float ax, float ay, float bx, float by) {
        const int pas = 1 + (int)(4 * std::max(std::fabs(bx - ax) * COL, std::fabs(by - ay) * LIG));
        for (int i = 0; i <= pas; ++i) {
            const float u = (float)i / (float)pas;
            carreau[std::min(LIG - 1, (int)((ay + (by - ay) * u) * LIG))][std::min(COL - 1, (int)((ax + (bx - ax) * u) * COL))] = true;
        }
    }
    void remplir() {
        if (n < 3) return;
        ligne(tx[n - 1], ty[n - 1], tx[0], ty[0]);
        for (int l = 0; l < LIG; ++l) for (int c = 0; c < COL; ++c) {
            const float x = ((float)c + .5f) / COL, y = ((float)l + .5f) / LIG;
            bool d = false;
            for (int i = 0, j = n - 1; i < n; j = i++)
                if ((ty[i] > y) != (ty[j] > y) && x < (tx[j] - tx[i]) * (y - ty[i]) / (ty[j] - ty[i]) + tx[i]) d = !d;
            if (d) carreau[l][c] = true;
        }
    }

    static constexpr int MAXI = 5000;
    float tx[MAXI], ty[MAXI], px = 0, py = 0, attente = 0, pire = 0;
    bool carreau[LIG][COL] = {}, trace = false, poses = false, pret = false;
    int n = 0, tour = 0;
    double temps = 0, dernier = 0, debut = 0;
    std::atomic<bool> bouge{false};
};
}  // namespace

MPC_PLUGIN_ENTRY(EssaiDessin)
