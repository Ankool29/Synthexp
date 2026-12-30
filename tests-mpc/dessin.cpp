// dessin <masque W x H octets> <W> <H> <volume> <matiere> <finesse> <ouvert> <sortie> : une table, comme le fait la MPC.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include "../mpc/src/dessin.h"
using namespace fm;
int main(int, char** a) {
    Image im(atoi(a[2]), atoi(a[3]));
    FILE* f = std::fopen(a[1], "rb");
    if (!f || std::fread(im.a.data(), 1, im.a.size(), f) != im.a.size()) return 2;
    std::fclose(f);
    std::vector<uint8_t> t(TAILLE_OBJET);
    Resolveur r;
    const auto t0 = std::chrono::steady_clock::now();
    const bool ok = r.calculer(im, atoi(a[4]), atoi(a[5]), atof(a[6]), t.data(), false, atof(a[7]));
    std::printf("%.0f", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() * 1000);
    f = std::fopen(a[8], "wb");
    std::fwrite(t.data(), 1, t.size(), f);
    std::fclose(f);
    return !ok;
}
