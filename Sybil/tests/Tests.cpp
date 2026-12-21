#include "PluginEditor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

// Voix de test : voyelle harmonique à 150 Hz ; toutes les 0,5 s un S (bruit 5,5 à 9 kHz, 90 ms), un sur deux fort.
namespace
{
using Range = std::pair<int, int>;
struct Signal { std::vector<float> x; std::vector<Range> loud, soft, vowels; };

Signal makeVoice (double sr, double seconds, float gain = 1.0f)
{
    Signal s;
    const int n = (int) (seconds * sr), period = (int) (0.5 * sr), ess = (int) (0.09 * sr);
    s.x.assign ((size_t) n, 0.0f);
    juce::Random random (7);
    juce::IIRFilter hp, lp;
    hp.setCoefficients (juce::IIRCoefficients::makeHighPass (sr, 5500.0));
    lp.setCoefficients (juce::IIRCoefficients::makeLowPass (sr, 9000.0));
    const float noiseGain = (float) std::sqrt (sr / 48000.0);
    for (int i = 0; i < n; ++i)
    {
        const int t = i % period, k = i / period;
        const float noise = noiseGain * lp.processSingleSampleRaw (hp.processSingleSampleRaw (random.nextFloat() * 2.0f - 1.0f));
        if (t < ess)
            s.x[(size_t) i] = gain * noise * (k % 2 == 0 ? 0.6f : 0.04f) * std::sin ((float) t / (float) ess * 3.14159f);
        else
        {
            float v = 0.0f;
            for (int h = 1; h < 24; ++h)
                v += (float) std::sin (6.283185307 * 150.0 * h * (i / sr)) / (float) (h * h);
            const float edge = juce::jmin (1.0f, (float) (t - ess) / (0.02f * (float) sr), (float) (period - t) / (0.02f * (float) sr));
            s.x[(size_t) i] = gain * 0.12f * v * edge;
        }
    }
    for (int k = 0; (k + 1) * period <= n; ++k)
    {
        (k % 2 == 0 ? s.loud : s.soft).push_back ({ k * period, k * period + ess });
        s.vowels.push_back ({ k * period + ess + (int) (0.04 * sr), (k + 1) * period - (int) (0.04 * sr) });
    }
    return s;
}

double energyDb (const std::vector<float>& x, Range r)
{
    double e = 1.0e-20;
    for (int i = r.first; i < r.second; ++i)
        e += (double) x[(size_t) i] * x[(size_t) i];
    return 10.0 * std::log10 (e);
}

double changeDb (const std::vector<float>& y, const std::vector<float>& x, Range r) { return energyDb (y, r) - energyDb (x, r); }

std::vector<float> run (sybil::Engine& e, const std::vector<float>& x, int block = 512)
{
    auto y = x;
    y.resize (x.size() + (size_t) e.getLatency(), 0.0f);
    for (size_t i = 0; i < y.size(); i += (size_t) block)
        e.process (y.data() + i, nullptr, (int) juce::jmin ((size_t) block, y.size() - i));
    return { y.begin() + e.getLatency(), y.end() };
}

std::vector<float> learnAndRun (const Signal& s, double sr, sybil::Settings settings, int block = 512)
{
    auto e = std::make_unique<sybil::Engine>();
    e->prepare (sr);
    e->startListening();
    run (*e, s.x);
    REQUIRE (e->finishListening());
    e->setSettings (settings);
    e->reset();
    return run (*e, s.x, block);
}

void setParam (SybilProcessor& p, const char* id, float v)
{
    auto* param = p.state.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (v));
}

std::vector<float> play (SybilProcessor& p, const std::vector<float>& x)
{
    juce::MidiBuffer midi;
    std::vector<float> out;
    for (size_t i = 0; i + 512 <= x.size(); i += 512)
    {
        juce::AudioBuffer<float> b (2, 512);
        b.copyFrom (0, 0, x.data() + i, 512);
        b.copyFrom (1, 0, x.data() + i, 512);
        p.processBlock (b, midi);
        out.insert (out.end(), b.getReadPointer (0), b.getReadPointer (0) + 512);
    }
    return out;
}
}

TEST_CASE ("Avant l'ecoute, pendant l'ecoute et a 0 % : sortie identique au bit pres")
{
    const auto s = makeVoice (48000.0, 6.0);
    auto e = std::make_unique<sybil::Engine>();
    e->prepare (48000.0);
    CHECK (run (*e, s.x) == s.x);
    e->reset();
    e->startListening();
    CHECK (run (*e, s.x) == s.x);
    sybil::Settings zero;
    zero.amount = 0.0f;
    CHECK (learnAndRun (s, 48000.0, zero) == s.x);
}

TEST_CASE ("Les S forts baissent, les S doux et les voyelles ne bougent pas, a toutes les frequences")
{
    for (const double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        INFO (sr);
        const auto s = makeVoice (sr, 8.0);
        const auto y = learnAndRun (s, sr, {});
        for (size_t k = 1; k < s.loud.size(); ++k)
        {
            CHECK (changeDb (y, s.x, s.loud[k]) < -2.5);
            CHECK (changeDb (y, s.x, s.loud[k]) > -12.6);
        }
        for (size_t k = 1; k + 1 < s.soft.size(); ++k)
            CHECK (changeDb (y, s.x, s.soft[k]) > -0.5);
        for (const auto& v : s.vowels)
            CHECK (std::equal (y.begin() + v.first, y.begin() + v.second, s.x.begin() + v.first));
    }
}

TEST_CASE ("Le resultat ne depend ni du niveau de la piste ni de la taille des blocs")
{
    const auto s = makeVoice (48000.0, 8.0), quiet = makeVoice (48000.0, 8.0, 0.125f);
    const auto y = learnAndRun (s, 48000.0, {}), q = learnAndRun (quiet, 48000.0, {});
    for (size_t k = 1; k < s.loud.size(); ++k)
        CHECK (changeDb (y, s.x, s.loud[k]) == Catch::Approx (changeDb (q, quiet.x, s.loud[k])).margin (0.7));
    CHECK (learnAndRun (s, 48000.0, {}, 37) == y);
}

TEST_CASE ("Une note aigue et brillante n'est pas un S ; un Z voise en est un")
{
    constexpr double sr = 48000.0;
    sybil::Profile profile;
    profile.ready = true;
    profile.voiceDb = -22.0f;
    sybil::Settings settings;
    settings.amount = 1.0f;

    // Soprano à 700 Hz avec vibrato, aigus plus forts que le corps : l'ancien critère y voyait un S.
    std::vector<float> sung (96000), z (96000), body (96000);
    double phase = 0.0;
    juce::Random random (5);
    juce::IIRFilter hp;
    hp.setCoefficients (juce::IIRCoefficients::makeHighPass (sr, 5000.0));
    for (int i = 0; i < 96000; ++i)
    {
        const double t = i / sr, edge = juce::jmin (1.0, t / 0.05, (2.0 - t) / 0.05);
        phase += 6.283185307 * 700.0 * (1.0 + 0.01 * std::sin (6.283185307 * 5.5 * t)) / sr;
        double v = 0.05 * std::sin (phase);
        for (int h = 4; h < 8; ++h)
            v += 0.1 * std::sin (phase * h);
        sung[(size_t) i] = (float) (edge * v);

        // Z : grave périodique à 150 Hz, aigus bruités pendant 100 ms.
        body[(size_t) i] = (float) (edge * 0.05 * std::sin (6.283185307 * 150.0 * t));
        const float noise = hp.processSingleSampleRaw (random.nextFloat() * 2.0f - 1.0f);
        z[(size_t) i] = body[(size_t) i] + (i >= 48000 && i < 52800 ? 0.3f * noise : 0.0f);
    }
    auto render = [&] (const std::vector<float>& x)
    {
        auto e = std::make_unique<sybil::Engine>();
        e->prepare (sr);
        e->setProfile (profile);
        e->setSettings (settings);
        return run (*e, x);
    };
    CHECK (render (sung) == sung);
    CHECK (changeDb (render (z), z, { 48000, 52800 }) < -2.5);
}

TEST_CASE ("L'attaque d'un K est prise des son debut ; un debut de voyelle est laisse ; stereo en opposition de phase")
{
    for (const double sr : { 44100.0, 48000.0, 96000.0 })
    {
        INFO (sr);
        auto at = [sr] (double seconds) { return (int) (seconds * sr); };
        sybil::Profile profile;
        profile.ready = true;
        profile.voiceDb = -20.0f;
        sybil::Settings settings;
        settings.transients = 1.0f;

        // Mots de 0,5 s séparés par 0,3 s de silence ; avec K : bruit de 800 à 2000 Hz pendant 12 ms, puis la voix 15 ms après.
        auto words = [&] (bool withK)
        {
            std::vector<float> x ((size_t) at (4.0));
            juce::Random random (9);
            juce::IIRFilter hp, lp;
            hp.setCoefficients (juce::IIRCoefficients::makeHighPass (sr, 800.0));
            lp.setCoefficients (juce::IIRCoefficients::makeLowPass (sr, 2000.0));
            for (int i = 0; i < (int) x.size(); ++i)
            {
                const double t = i / sr, u = std::fmod (t, 0.8) - 0.3;
                const float noise = lp.processSingleSampleRaw (hp.processSingleSampleRaw (random.nextFloat() * 2.0f - 1.0f));
                double v = 0.0;
                if (withK && u >= 0.0 && u < 0.012)
                    v = 1.2 * std::sqrt (sr / 48000.0) * noise;
                if (u >= 0.015)
                    for (int h = 1; h < 20; ++h)
                        v += 0.12 * std::sin (6.283185307 * 140.0 * h * t) / (h * h) * juce::jmin (1.0, (u - 0.015) / 0.004);
                x[(size_t) i] = (float) v;
            }
            return x;
        };
        auto e = std::make_unique<sybil::Engine>();
        e->prepare (sr);
        e->setProfile (profile);
        e->setSettings (settings);
        const auto k = words (true), plain = words (false);
        const auto y = run (*e, k);
        for (int w = 0; w < 4; ++w)
        {
            const int start = at (0.8 * w + 0.3);
            CHECK (changeDb (y, k, { start, start + at (0.003) }) < -3.0);   // les 3 premières millisecondes
            CHECK (changeDb (y, k, { start, start + at (0.012) }) < -3.0);
            CHECK (std::equal (y.begin() + start + at (0.04), y.begin() + start + at (0.45), k.begin() + start + at (0.04)));
        }
        e->reset();
        CHECK (run (*e, plain) == plain);

        // Canaux opposés : même correction qu'en mono.
        e->reset();
        auto l = k, r = k;
        for (auto& v : r) v = -v;
        l.resize (k.size() + (size_t) e->getLatency());
        r.resize (l.size());
        e->process (l.data(), r.data(), (int) l.size());
        CHECK (std::equal (y.begin(), y.end(), l.begin() + e->getLatency()));
    }
}

TEST_CASE ("Gain fixe pendant le S : ce n'est pas un compresseur")
{
    const auto s = makeVoice (48000.0, 8.0);
    sybil::Settings settings;
    settings.focus = 0.0f;
    const auto y = learnAndRun (s, 48000.0, settings);
    const int a = s.loud[4].first, part = (s.loud[4].second - a) / 6;
    const double early = changeDb (y, s.x, { a + part, a + 2 * part }), middle = changeDb (y, s.x, { a + 3 * part, a + 4 * part });
    CHECK (middle < -2.5);
    CHECK (early == Catch::Approx (middle).margin (0.1));
}

TEST_CASE ("Le retire plus la sortie redonnent l'entree")
{
    const auto s = makeVoice (48000.0, 6.0);
    sybil::Settings settings;
    const auto y = learnAndRun (s, 48000.0, settings);
    settings.delta = true;
    const auto d = learnAndRun (s, 48000.0, settings);
    float worst = 0.0f;
    for (size_t i = 0; i < s.x.size(); ++i)
        worst = juce::jmax (worst, std::abs (y[i] + d[i] - s.x[i]));
    CHECK (worst < 1.0e-5f);
}

TEST_CASE ("Entrees extremes : sortie finie ; ecoute du silence refusee")
{
    auto e = std::make_unique<sybil::Engine>();
    e->prepare (48000.0);
    e->startListening();
    run (*e, std::vector<float> (96000, 0.0f));
    CHECK_FALSE (e->finishListening());
    std::vector<float> bad (48000, 0.0f);
    juce::Random r (3);
    for (auto& v : bad)
        v = r.nextFloat() * 20.0f - 10.0f;
    bad[1000] = std::numeric_limits<float>::quiet_NaN();
    bad[2000] = std::numeric_limits<float>::infinity();
    sybil::Profile p;
    p.ready = true;
    e->setProfile (p);
    for (const float v : run (*e, bad))
        REQUIRE (std::isfinite (v));
}

TEST_CASE ("Plugin : fin d'ecoute automatique, etat, bypass, retard")
{
    SybilProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    CHECK (p.getLatencySamples() == 5760);
    p.startListening();
    const auto s = makeVoice (48000.0, 16.0);
    play (p, s.x);
    CHECK_FALSE (p.isListening());
    REQUIRE (p.getProfile().ready);

    juce::MemoryBlock data;
    p.getStateInformation (data);
    SybilProcessor q;
    q.setPlayConfigDetails (2, 2, 48000.0, 512);
    q.setStateInformation (data.getData(), (int) data.getSize());
    q.prepareToPlay (48000.0, 512);
    CHECK (q.getProfile().voiceDb == Catch::Approx (p.getProfile().voiceDb));
    const auto a = play (q, s.x);
    CHECK_FALSE (std::equal (a.begin() + 5760, a.end(), s.x.begin()));
    setParam (q, "bypass", 1.0f);
    q.prepareToPlay (48000.0, 512);
    const auto b = play (q, s.x);
    CHECK (std::equal (b.begin() + 5760, b.end(), s.x.begin()));
}

TEST_CASE ("Fenetre : depart, ecoute, simple, avancee, toutes tailles")
{
    const auto dir = juce::SystemStats::getEnvironmentVariable ("SYBIL_SNAPSHOT_DIR", {});
    auto shot = [&dir] (juce::AudioProcessorEditor& e, const char* name)
    {
        const auto image = e.createComponentSnapshot (e.getLocalBounds(), true, 2.0f);
        REQUIRE (image.isValid());
        if (dir.isEmpty())
            return;
        const auto file = juce::File (dir).getChildFile (name);
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (image, out);
    };
    auto voice = makeVoice (48000.0, 14.0).x;
    if (dir.isNotEmpty())
        if (juce::MemoryBlock m; juce::File (dir).getChildFile ("voice.f32").loadFileAsData (m))
            voice.assign (static_cast<const float*> (m.getData()), static_cast<const float*> (m.getData()) + m.getSize() / 4);

    SybilProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    auto& sybilEditor = dynamic_cast<SybilEditor&> (*editor);
    auto playAndDraw = [&] (size_t from, size_t to)
    {
        for (size_t k = from; k + 24000 <= to; k += 24000)
        {
            play (p, { voice.begin() + (std::ptrdiff_t) k, voice.begin() + (std::ptrdiff_t) k + 24000 });
            juce::MessageManager::getInstance()->runDispatchLoopUntil (60);
        }
    };
    juce::MessageManager::getInstance()->runDispatchLoopUntil (60);
    shot (*editor, "1-depart.png");
    p.startListening();
    playAndDraw (0, 240000);
    CHECK (p.isListening());
    shot (*editor, "2-ecoute.png");
    playAndDraw (240000, voice.size());
    p.finishListening();
    playAndDraw (0, 480000);
    REQUIRE (p.getProfile().ready);
    shot (*editor, "3-simple.png");
    sybilEditor.setAdvanced (true);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (60);
    shot (*editor, "4-avance.png");
    CHECK (editor->getHeight() == SybilEditor::advancedH);
    for (const float scale : { 0.75f, 1.5f, 2.0f })
    {
        editor->setSize (juce::roundToInt (420.0f * scale), juce::roundToInt (604.0f * scale));
        CHECK (editor->createComponentSnapshot (editor->getLocalBounds()).isValid());
    }
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI gui;
    return Catch::Session().run (argc, argv);
}
