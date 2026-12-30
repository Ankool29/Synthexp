// Pilote le plugin entier comme un doigt sur l'écran : trace, attend le calcul, joue, enregistre, recharge.
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <unistd.h>
#include <string>
#include <vector>
#include "mpc_vst2_abi.h"
static VstIntPtr hote(AEffect*, VstInt32 o, VstInt32, VstIntPtr, void*, float) { return o == 1 ? 2400 : 0; }
typedef AEffect* (*Entree)(audioMasterCallback);
struct Mpc {
    AEffect* e;
    float G[128], D[128];
    explicit Mpc(Entree f) : e(f(hote)) { d(0); d(10, 0, 0, nullptr, 44100); d(11, 0, 128); d(12, 0, 1); bloc(20); }
    ~Mpc() { d(12, 0, 0); d(1); }
    VstIntPtr d(int o, int i = 0, VstIntPtr v = 0, void* p = nullptr, float x = 0) { return e->dispatcher(e, o, i, v, p, x); }
    int trouve(const char* n) { char t[256]; for (int i = 0; i < e->numParams; ++i) { d(8, i, 0, t); if (!std::strcmp(t, n)) return i; } std::fprintf(stderr, "absent : %s\n", n); assert(0); return -1; }
    void regle(const char* n, float v) { e->setParameter(e, trouve(n), v); }
    std::string texte(const char* n) { char t[256] = {}; d(7, trouve(n), 0, t); return t; }
    float bloc(int n) { float* s[2] = {G, D}; float p = 0; while (n--) { e->processReplacing(e, s, s, 128); for (float x : G) { assert(std::isfinite(x)); p = std::max(p, std::fabs(x)); } } return p; }
    void trait(float cx, float cy, float r, float ondes, float part = 1) {
        const int x = trouve("DOIGT X"), y = trouve("DOIGT Y");
        for (int i = 0; i <= 50; ++i) { const float t = (float)i / 50 * 6.283f * part, q = r * (1 + .4f * std::cos(ondes * t)); e->setParameter(e, x, cx + q * std::cos(t) / 1.5f); bloc(1); e->setParameter(e, y, cy + q * std::sin(t)); bloc(6); }
        bloc(180);
    }
    int attendre() { int ms = 0; while (texte("ETAT") == "Calcul en cours" && ms < 20000) { bloc(1); usleep(2000); ms += 2; } bloc(2); return ms; }
    void note(int n, int v) { VstMidiEvent m = {}; m.type = 1; m.byteSize = sizeof m; m.midiData[0] = (char)(v ? 0x90 : 0x80); m.midiData[1] = (char)n; m.midiData[2] = (char)v; VstEvents l = {}; l.numEvents = 1; l.events[0] = (VstEvent*)&m; d(25, 0, 0, &l); }
    int carreaux() { int s = 0; for (int b = 0; b < 100; ++b) { const std::string n = "BLOC " + std::to_string(b); s += __builtin_popcount((unsigned)std::lround(e->getParameter(e, trouve(n.c_str())) * 63)); } return s; }
};
int main(int, char** a) {
    void* h = dlopen(a[1], RTLD_NOW);
    if (!h) { std::puts(dlerror()); return 1; }
    const Entree f = (Entree)dlsym(h, "VSTPluginMain");
    std::vector<char> projet;
    int n0;
    {
        Mpc m(f);
        assert(m.texte("ETAT") == "Trace une forme");
        for (int corps = 0; corps < 6; ++corps) {
            m.regle("CORPS", (float)corps / 5);
            m.regle("OUTIL", 0);
            m.trait(.5f, .5f, .3f, 3);
            const int ms = m.attendre();
            assert(m.texte("FORME") == "Dessin" && m.texte("ETAT") == "Prete");
            m.note(60, 110);
            const float p = m.bloc(100);
            std::fprintf(stderr, "corps %d : %d carreaux, calcul %d ms, crete %.2f\n", corps, m.carreaux(), ms, p);
            assert(p > .01f && m.carreaux() > 60);
        }
        const int plein = m.carreaux();
        m.regle("OUTIL", 1);  m.trait(.5f, .5f, .08f, 0); m.attendre();
        const int troue = m.carreaux();
        m.regle("ANNULER", 1); m.bloc(60);
        const int rendu = m.carreaux();
        m.regle("OUTIL", 2.f / 3); m.trait(.5f, .5f, .2f, 0, .5f); m.attendre();
        std::fprintf(stderr, "plein %d, perce %d, annule %d, avec un fil %d\n", plein, troue, rendu, m.carreaux());
        assert(troue < plein && rendu == plein && m.carreaux() > plein);
        // Tout bouge pendant le calcul : l'ancien s'arrête, le bon arrive
        for (int i = 0; i < 40; ++i) { m.regle("CORPS", (float)(i % 6) / 5); m.regle("TAILLE", (float)i / 40); m.note(60, 90); m.bloc(20 + 40 * (i % 4)); usleep(15000); }
        m.regle("CORPS", .4f); m.regle("DEVIENT", 10.f / 15); m.bloc(100); m.attendre();
        assert(m.texte("ETAT") == "Prete");
        m.note(62, 100);
        assert(m.bloc(400) > .01f);
        n0 = m.carreaux();
        void* c = nullptr;
        const VstIntPtr t = m.d(23, 0, 0, &c);
        projet.assign((char*)c, (char*)c + t);
        m.trait(.5f, .5f, .3f, 5);  // on ferme en plein calcul
    }
    Mpc m(f);
    m.d(24, 0, (VstIntPtr)projet.size(), projet.data());
    m.bloc(150); m.attendre(); m.note(60, 100);
    const float p = m.bloc(100);
    std::fprintf(stderr, "projet rouvert : %d carreaux sur %d, %s, crete %.2f\n", m.carreaux(), n0, m.texte("ETAT").c_str(), p);
    assert(m.carreaux() == n0 && m.texte("ETAT") == "Prete" && p > .01f);
    m.d(2, 0, 3); m.bloc(150);  // un preset garde le dessin
    assert(m.carreaux() == n0 && m.texte("FORME") != "Dessin");
    m.regle("EFFACER", 1); m.bloc(40);
    assert(m.carreaux() == 0);
    std::puts("OK dessin");
}
