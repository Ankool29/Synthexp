// Forme et matière pour MPC : un objet virtuel sous les pads. On choisit sa forme, son volume et sa matière, puis on le frappe ou on le frotte.
//
// Trajet du son : maillet ou frottement > 16 à 96 résonances de l'objet (stéréo) > timbre (peaux) > volume > limiteur doux.
// Les résonances viennent de Content/objets.bin, calculé par objets.cjs avec le moteur de l'app ; moteur.h les met à l'échelle.
#include "../../../framework/mpc_plugin.h"
#include "dessin.h"
#include "moteur.h"
#include "atelier.h"

#include <memory>

namespace {

const std::vector<std::string> FORMES = {"Disque", "Barre", "Goutte", "Etoile", "Anneau", "Diapason", "Spirale", "Eclat", "Cloche", "Bol", "Dessin"};
const std::vector<std::string> CORPS = {"Plaque", "Gong", "Bombe", "Tourne", "Plein", "Peau"};
const std::vector<std::string> MATS = {"Acier", "Bronze", "Alu", "Verre", "Ceramique", "Granit", "Ardoise", "Glace", "Palissandre", "Epicea", "Plexi", "Peau", "Mylar", "Caoutchouc"};
enum { ACIER, BRONZE, ALU, VERRE, CERAMIQUE, GRANIT, ARDOISE, GLACE, PALISSANDRE, EPICEA, PLEXI, CUIR, MYLAR, CAOUTCHOUC };
enum { NOTES, TAILLES, POINTS };
constexpr int PAD_1 = 36;  // do du premier pad de la banque A

// Ne jamais changer l'ordre ni les identifiants : les projets enregistrés en dépendent. Ajouter à la fin.
enum { VOLUME, FORME, CORPS_, MATIERE, TAILLE, EPAISSEUR, MAILLET, RESONANCE, POINT, VARIATION, GESTE, MICRO, PADS, RELACHE, ACCORD, ECLOSION, MODES,
       TENSION, FUT, CHUTE, TIMBRE, VERS, TIENT, BOUCLE, DEBUT, DUREE, TAILLE_FIN, FISSURE, NB_SON, HASARD = NB_SON,
       OUTIL, DOIGT_X, DOIGT_Y, EFFACER, ANNULER, ETAT, BLOCS, NB = BLOCS + dessin::NB_BLOCS };

struct Reglage { int p; float v; };
struct Usine { const char* nom; std::vector<Reglage> r; };
#include "presets.inc"

float expo(float v, float a, float b) { return a * std::pow(b / a, v / 100); }

class FormeMatiere : public mpc::Plugin {
public:
    static mpc::PluginInfo description() {
        mpc::PluginInfo i;
        i.name = "FormeMatiere";
        i.vendor = "Ankool29";
        i.uniqueId = MPC_FOURCC('A', 'k', 'F', 'M');
        i.version = 1000;
        i.isInstrument = true;
        i.numInputs = 0;
        i.numOutputs = 2;
        return i;
    }

    FormeMatiere() : mpc::Plugin(description()) {
        using namespace mpc;
        auto pc = [&](const char* id, const char* nom, float def) { addParam(floatParam(id, nom, 0, 100, def, "", 0)); };
        pc("volume", "VOLUME", 70);
        addParam(choiceParam("forme", "FORME", FORMES, 2));
        addParam(choiceParam("corps", "CORPS", CORPS, 0));
        addParam(choiceParam("matiere", "MATIERE", MATS, BRONZE));
        pc("taille", "TAILLE", 46);
        pc("epaisseur", "EPAISSEUR", 42);
        pc("maillet", "MAILLET", 62);
        addParam(floatParam("resonance", "RESONANCE", -100, 100, 0, "", 0));
        pc("point", "POINT", 60);
        pc("variation", "VARIATION", 15);
        addParam(choiceParam("geste", "GESTE", {"Frapper", "Frotter"}));
        addParam(choiceParam("micro", "MICRO", {"Air", "Contact"}));
        addParam(choiceParam("pads", "PADS", {"Notes", "Tailles", "Points"}));
        addParam(choiceParam("relache", "RELACHE", {"Resonne", "Etouffe"}));
        addParam(floatParam("accord", "ACCORD", -24, 24, 0, "", 1));
        pc("eclosion", "ECLOSION", 0);
        addParam(intParam("modes", "RICHESSE", 16, 96, 64));
        pc("tension", "TENSION", 50);
        pc("fut", "FUT", 45);
        pc("chute", "CHUTE", 20);
        pc("timbre", "TIMBRE", 0);
        std::vector<std::string> vers = {"Aucune", "Meme matiere"};
        vers.insert(vers.end(), MATS.begin(), MATS.end());
        addParam(choiceParam("vers", "DEVIENT", vers));
        addParam(choiceParam("tient", "NOTE", {"Suit", "Tient"}, 1));
        addParam(choiceParam("boucle", "PASSAGE", {"Une fois", "Va et vient"}));
        pc("debut", "DEBUT", 15);
        pc("duree", "DUREE", 50);
        addParam(floatParam("taillefin", "TAILLE FIN", -100, 100, 0, "", 0));
        pc("fissure", "FISSURE", 0);
        const int son = numParams();
        addParam(boolParam("hasard", "HASARD", false));  // hors des presets
        addParam(choiceParam("outil", "OUTIL", {"Nouvelle", "Ajouter", "Fil", "Percer"}));
        addParam(floatParam("doigtx", "DOIGT X", 0, 1, .5f));
        addParam(floatParam("doigty", "DOIGT Y", 0, 1, .5f));
        addParam(boolParam("effacer", "EFFACER", false));
        addParam(boolParam("annuler", "ANNULER", false));
        addParam(choiceParam("etat", "ETAT", {"Trace une forme", "Calcul en cours", "Prete", "Trop petite"}));
        for (int b = 0; b < dessin::NB_BLOCS; ++b) addParam(intParam(("b" + std::to_string(b)).c_str(), ("BLOC " + std::to_string(b)).c_str(), 0, 63, 0));
        for (const Usine& u : presetsUsine) {
            std::vector<float> v((size_t)son);
            for (int i = 0; i < son; ++i) v[(size_t)i] = param(i).def;
            for (const Reglage& r : u.r) v[(size_t)r.p] = r.v;
            addProgram(u.nom, v);
        }
        if (mpc::readFile(mpc::contentPath("objets.bin"), donnees) && donnees.size() >= fm::TAILLE_FICHIER) atelier.donnees = donnees.data();
        else mpc::log("Content/objets.bin manquant : le plugin restera muet");
    }

    void prepare(double, int) override {}
    void reset() override {
        orchestre.couper();
        planche.recharger();  // un projet vient peut-être d'apporter son dessin
        planche.oublierDoigt(get(DOIGT_X), get(DOIGT_Y));
        sale = verifier = true;
    }
    void parameterChanged(int i, float) override {
        if (i == DOIGT_X || i == DOIGT_Y) planche.bouge.store(true, std::memory_order_release);
        if (i == VOLUME || i >= NB_SON) return;  // la MPC bouscule le paramètre 0 à chaque chargement
        sale.store(true, std::memory_order_release);
        verifier.store(true, std::memory_order_release);
    }

    void saveExtraState(std::vector<uint8_t>& o) override { planche.enregistrer(o); }
    void loadExtraState(const uint8_t* d, size_t n) override { planche.lire(d, n); }

    bool formatValue(int i, float x, std::string& s) override {
        char t[40] = {};
        const bool peau = getInt(CORPS_) == fm::PEAU;
        switch (i) {
            case TAILLE: { const float c = expo(x, 3, 200); std::snprintf(t, sizeof t, c < 10 ? "%.1f cm" : "%.0f cm", (double)c); break; }
            case EPAISSEUR:
                if (getInt(CORPS_) == fm::PLEIN) std::snprintf(t, sizeof t, "bloc plein");
                else std::snprintf(t, sizeof t, peau ? "%.2f mm" : "%.1f mm", (double)(peau ? expo(x, .05f, 2) : expo(x, .5f, 50)));
                break;
            case MAILLET: { const float c = expo(x, 6, .12f); std::snprintf(t, sizeof t, "%s", c > 3 ? "mousse" : c > 1.5f ? "feutre" : c > .7f ? "caoutchouc" : c > .3f ? "bois" : "acier"); break; }
            case RESONANCE: { const float r = std::pow(8.f, x / 100); if (std::fabs(r - 1) < .03f) std::snprintf(t, sizeof t, "reelle"); else std::snprintf(t, sizeof t, "x %.2f", (double)r); break; }
            case POINT: std::snprintf(t, sizeof t, x < 4 ? "milieu" : x > 96 ? "bord" : "%.0f %%", (double)x); break;
            case ACCORD: std::snprintf(t, sizeof t, "%+.1f", (double)x); break;
            case MODES: std::snprintf(t, sizeof t, "%.0f modes", (double)x); break;
            case TENSION: std::snprintf(t, sizeof t, "%.0f N/m", (double)expo(x, 150, 15000)); break;
            case FUT: if (x < .5f) std::snprintf(t, sizeof t, "sans fond"); else std::snprintf(t, sizeof t, "%.0f cm", (double)expo(x, 3, 80)); break;
            case CHUTE: std::snprintf(t, sizeof t, "%.1f dt", (double)(12 * std::pow(x / 100, 1.5f))); break;
            case DEBUT: std::snprintf(t, sizeof t, "%.2f s", (double)(2 * x * x / 1e4f)); break;
            case DUREE: std::snprintf(t, sizeof t, "%.2f s", (double)expo(x, .05f, 8)); break;
            case TAILLE_FIN: { const float r = std::pow(4.f, x / 100); if (std::fabs(r - 1) < .02f) std::snprintf(t, sizeof t, "inchangee"); else std::snprintf(t, sizeof t, r > 1 ? "x %.2f" : "/ %.2f", (double)(r > 1 ? r : 1 / r)); break; }
            case VOLUME: case VARIATION: case ECLOSION: case TIMBRE: case FISSURE: std::snprintf(t, sizeof t, "%.0f %%", (double)x); break;
            default: return false;
        }
        s = t;
        return true;
    }

    void process(mpc::ProcessContext& c) override {
        if (getBool(HASARD)) tirer();
        dessiner((float)c.numFrames / (float)c.sampleRate);
        const float v = get(VOLUME) / 100, but = v * v * 2;
        float *G = c.outputs[0], *D = c.outputs[c.numOutputs > 1 ? 1 : 0];
        int fait = 0;
        for (int k = 0; k <= c.numMidiEvents; ++k) {
            const int ici = k < c.numMidiEvents ? std::min(std::max(c.midi[k].sampleOffset, fait), c.numFrames) : c.numFrames;
            while (fait < ici) {
                const int n = std::min(ici - fait, 64);
                float g[64] = {}, d[64] = {};
                orchestre.rendre(g, d, n);
                for (int i = 0; i < n; ++i) {
                    gain += (but - gain) * .003f;
                    G[fait + i] = limiter(g[i] * gain);
                    D[fait + i] = limiter(d[i] * gain);
                }
                fait += n;
            }
            if (k < c.numMidiEvents) evenement(c.midi[k]);
        }
    }

private:
    static float limiter(float x) {  // intact sous 0,7, puis de plus en plus doux jusqu'à 1
        const float a = std::fabs(x);
        if (a <= .7f) return x;
        const float u = (a - .7f) / .3f, y = .7f + .3f * u / (1 + u);
        return x < 0 ? -y : y;
    }

    void evenement(const mpc::MidiEvent& e) {
        if (e.isNoteOn()) frapper(e.note(), (float)e.velocity() / 127.f);
        else if (e.isNoteOff()) orchestre.lacher(e.note());
        else if (e.status() == 0xA0 && e.size == 3) orchestre.presser(e.data[1], (float)e.data[2] / 127.f);
        else if (e.isAftertouch()) orchestre.presser(-1, (float)e.data[1] / 127.f);
        else if (e.isAllNotesOff()) { if (e.data[1] == 120) orchestre.couper(); else for (fm::Voix& v : orchestre.voix) v.lacher(); }
    }

    void frapper(int note, float force) {
        if (sale.exchange(false, std::memory_order_acquire)) preparer();
        const int pads = getInt(PADS);
        fm::Coup c = coup;
        const float juste = std::pow(2.f, get(ACCORD) / 12);
        if (pads == NOTES) c.echelle = A.n ? mpc::noteToHz((float)note) / A.f[A.note] : 1;
        else if (pads == TAILLES) c.echelle = std::pow(2.f, (float)(note - PAD_1) / 12);
        else c.point = ((float)((note - PAD_1 + 160) % 16) + .5f) / 16;
        c.echelle *= juste;
        c.maillet = std::min(.012f, std::max(4e-5f, c.maillet / std::sqrt(c.echelle)));
        c.force = std::max(.02f, force);
        const float jeu = get(VARIATION) / 100;
        if (jeu > 0) {  // la main ne retombe jamais au même endroit
            c.point = std::min(1.f, std::max(0.f, c.point + .22f * jeu * orchestre.hasard.deux()));
            c.maillet *= 1 + .3f * jeu * orchestre.hasard.deux();
        }
        orchestre.frapper(note, A, c.morph ? &B : nullptr, c, numero);
    }

    void preparer() {
        fm::Reglages r;
        r.forme = getInt(FORME);
        r.volume = getInt(CORPS_);
        const bool dessinee = r.forme == fm::NB_FORMES;
        const dessin::Table *T = dessinee ? planche.table(0) : nullptr, *U = dessinee ? planche.table(1) : nullptr;
        if (T) {  // tant que le nouveau calcul n'est pas fini, on joue l'ancien, avec le corps pour lequel il a été fait
            r.volume = T->cle.corps;
            r.dessin = T->octets;
        } else if (dessinee) r.forme = 2;
        const bool peau = r.volume == fm::PEAU;
        r.taille = expo(get(TAILLE), .03f, 2);
        r.epaisseur = peau ? expo(get(EPAISSEUR), .00005f, .002f) : expo(get(EPAISSEUR), .0005f, .05f);
        r.sus = std::pow(8.f, get(RESONANCE) / 100);
        r.tension = expo(get(TENSION), 150, 15000);
        r.fut = get(FUT) < .5f ? 0 : expo(get(FUT), .03f, .8f);
        r.contact = getInt(MICRO) == 1;
        const int mat = getInt(MATIERE), vers = getInt(VERS);
        ++numero;
        atelier.construire(A, r, mat);
        coup = fm::Coup();
        coup.point = get(POINT) / 100;
        coup.maillet = expo(get(MAILLET), .006f, .00012f);
        fm::Atelier::noter(A, coup.point, coup.maillet);
        coup.frotter = getInt(GESTE) == 1;
        coup.etouffe = getInt(RELACHE) == 1;
        coup.eclosion = peau ? 0 : get(ECLOSION) / 100;
        coup.modes = getInt(MODES);
        coup.chute = peau ? 12 * std::pow(get(CHUTE) / 100, 1.5f) : 0;
        coup.timbre = peau ? get(TIMBRE) / 100 : 0;
        coup.tailleFin = std::pow(4.f, get(TAILLE_FIN) / 100);
        coup.fissure = get(FISSURE) / 100;
        coup.morph = vers >= 2 || (vers == 1 && (std::fabs(coup.tailleFin - 1) > .01f || coup.fissure > 0));
        if (coup.morph) {
            coup.tient = getInt(TIENT) == 1 && vers >= 2;
            coup.boucle = getInt(BOUCLE) == 1;
            const float d = get(DEBUT) / 100;
            coup.debut = 2 * d * d;
            coup.duree = expo(get(DUREE), .05f, 8);
            if (T && U && U->cle.corps == r.volume && fm::MATIERES[vers >= 2 ? vers - 2 : mat].famille == U->cle.famille) r.dessin = U->octets;
            atelier.construire(B, r, vers >= 2 ? vers - 2 : mat);
        }
    }

    /** Le doigt, les boutons de l'écran DESSIN, la grille, et les calculs à demander au fil d'à côté. */
    void dessiner(float dt) {
        if (getBool(EFFACER)) { changer(EFFACER, 0); planche.effacer(); }
        if (getBool(ANNULER)) { changer(ANNULER, 0); planche.annuler(); }
        const bool termine = planche.avancer(dt, get(DOIGT_X), get(DOIGT_Y), getInt(OUTIL));
        if (termine) {
            if (getInt(FORME) != fm::NB_FORMES && planche.pleine()) changer(FORME, (float)fm::NB_FORMES);
            demander();
        }
        for (int envois = 0, k = 0; k < dessin::NB_BLOCS && envois < 8 && !planche.intacte(); ++k) {
            const int b = tour = (tour + 1) % dessin::NB_BLOCS, v = planche.bloc(b);
            if (getInt(BLOCS + b) != v) { changer(BLOCS + b, (float)v); ++envois; }
        }
        if (planche.recolter()) { sale = true; verifier = true; }
        if (verifier.exchange(false, std::memory_order_acquire)) attente = .2f;  // un bouton qu'on tourne : on attend qu'il s'arrête
        if (attente > 0 && (attente -= dt) <= 0) demander();
        const int e = planche.etat();
        if (getInt(ETAT) != e) changer(ETAT, (float)e);
    }
    void demander() {
        const int mat = getInt(MATIERE), vers = getInt(VERS), corps = getInt(CORPS_);
        const bool coque = corps == fm::GONG || corps == fm::BOMBE || corps == fm::TOURNE;
        dessin::Cle c;
        c.corps = corps;
        c.matiere = mat;
        c.famille = corps == fm::PEAU ? 0 : fm::MATIERES[mat].famille;
        c.finesse = coque ? std::min(.12f, std::max(.0015f, expo(get(EPAISSEUR), .0005f, .05f) / expo(get(TAILLE), .03f, 2))) : 0;
        dessin::Cle d = c;
        if (vers >= 2 && corps != fm::PEAU) { d.matiere = vers - 2; d.famille = fm::MATIERES[vers - 2].famille; }
        planche.vouloir(c, d, getInt(FORME) == fm::NB_FORMES);
    }

    void changer(int i, float x) { set(i, x); notifyHostParameterChanged(i); }
    /** Un objet tiré au sort. Les réglages de jeu (PADS, RELACHE, RICHESSE, ACCORD, VOLUME) ne bougent pas. */
    void tirer() {
        fm::Hasard& h = orchestre.hasard;
        const bool peau = h.un() < .2f;
        const int corps = peau ? (int)fm::PEAU : (int)(h.un() * 5);
        changer(HASARD, 0);
        changer(FORME, std::floor(h.un() * 9.99f));
        changer(CORPS_, (float)corps);
        changer(MATIERE, peau ? (h.un() < .6f ? CUIR : MYLAR) : std::floor(h.un() * 10.99f));
        changer(TAILLE, corps == fm::PLEIN ? 60 + 35 * h.un() : 25 + 60 * h.un());
        changer(EPAISSEUR, 15 + 55 * h.un());
        changer(MAILLET, 25 + 70 * h.un());
        changer(RESONANCE, h.un() < .5f ? 0 : std::round(60 * h.deux()));
        changer(POINT, std::round(100 * h.un()));
        changer(GESTE, h.un() < .12f ? 1 : 0);
        changer(ECLOSION, !peau && h.un() < .35f ? std::round(80 * h.un()) : 0);
        changer(TENSION, 20 + 70 * h.un());
        changer(FUT, h.un() < .2f ? 0 : 20 + 70 * h.un());
        changer(CHUTE, 45 * h.un());
        changer(TIMBRE, h.un() < .3f ? 30 + 60 * h.un() : 0);
        const bool mue = !peau && h.un() < .25f;
        changer(VERS, mue ? 2 + std::floor(h.un() * 10.99f) : 0);
        changer(DEBUT, 30 * h.un());
        changer(DUREE, 20 + 60 * h.un());
        changer(TAILLE_FIN, h.un() < .5f ? 0 : std::round(50 * h.deux()));
        changer(FISSURE, h.un() < .3f ? 70 * h.un() : 0);
        sale = true;
    }

    std::vector<uint8_t> donnees;
    fm::Atelier atelier;
    fm::Orchestre orchestre;
    fm::Objet A, B;
    fm::Coup coup;
    std::atomic<bool> sale{true}, verifier{true};
    dessin::Planche planche;
    float attente = 0;
    int tour = 0;
    uint32_t numero = 0;
    float gain = .5f;
};

}  // namespace

MPC_PLUGIN_ENTRY(FormeMatiere)
