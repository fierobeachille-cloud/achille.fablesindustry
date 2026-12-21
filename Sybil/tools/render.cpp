// Outil de mesure : render entree.f32 sortie.f32 sampleRate amount focus delta [transients] -> écoute toute la piste, puis la traite.
// Entrée et sortie : float 32 bits mono brut. Imprime le profil et la liste des événements.
#include "../source/SybilEngine.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>

int main (int argc, char** argv)
{
    if (argc < 7) return 1;
    std::ifstream in (argv[1], std::ios::binary | std::ios::ate);
    std::vector<float> x ((size_t) in.tellg() / 4);
    in.seekg (0);
    in.read ((char*) x.data(), (std::streamsize) (x.size() * 4));
    static sybil::Engine e;
    e.prepare (std::atof (argv[3]));
    sybil::Settings s;
    s.amount = (float) std::atof (argv[4]);
    s.focus = (float) std::atof (argv[5]);
    s.delta = std::atoi (argv[6]) != 0;
    if (argc > 7) s.transients = (float) std::atof (argv[7]);
    e.setSettings (s);
    const auto lat = (size_t) e.getLatency();
    auto y = x;
    y.resize (x.size() + lat);
    sybil::LoggedEvent ev;
    sybil::Peak pk;
    e.startListening();
    auto z = y;
    for (size_t i = 0; i < z.size(); i += 512)
    {
        e.process (z.data() + i, nullptr, (int) std::min<size_t> (512, z.size() - i));
        while (e.log.pop (ev)) {}
        while (e.peaks.pop (pk)) {}
    }
    const int n = e.getEssCount();
    const bool ok = e.finishListening();
    const auto p = e.getProfile();
    std::printf ("P %d %d %.2f %.2f %.2f %.0f\n", ok, n, p.voiceDb, p.splitDb, p.essDb, p.essHz);
    e.reset();
    const auto t0 = std::chrono::steady_clock::now();
    for (size_t i = 0; i < y.size(); i += 512)
    {
        e.process (y.data() + i, nullptr, (int) std::min<size_t> (512, y.size() - i));
        while (e.log.pop (ev))
            std::printf ("E %lld %lld %d %.2f %.2f\n", (long long) ev.start, (long long) ev.end, (int) ev.kind, ev.cutDb, ev.levelDb);
        while (e.peaks.pop (pk)) {}
    }
    const double cpu = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("C %.5f\n", cpu / ((double) y.size() / std::atof (argv[3])));
    std::ofstream out (argv[2], std::ios::binary);
    out.write ((const char*) (y.data() + lat), (std::streamsize) (x.size() * 4));
}
