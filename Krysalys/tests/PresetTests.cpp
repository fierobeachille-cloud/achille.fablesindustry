#include "helpers/AudioTestHelpers.h"

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <set>

using namespace TestAudio;

TEST_CASE ("Chaque preset garde un niveau proche de l'entrée", "[presets]")
{
    auto p = makeProcessor();

    for (int i = 0; i < p->getPresets().getNumPresets(); ++i)
    {
        p->getPresets().load (i);
        Source sine, saw;
        saw.saw = true;
        Stats a, b;
        process (*p, &sine, blocksFor (2.0), a);
        process (*p, &saw, blocksFor (2.0), b);

        INFO ("preset " << p->getPresets().getName (i).toStdString() << " : sinus " << a.gainDb() << " dB, scie "
                        << b.gainDb() << " dB, crête " << juce::jmax (a.peak, b.peak));
        CHECK (a.finite);
        CHECK (b.finite);
        CHECK (std::abs (a.gainDb()) < 4.5);
        CHECK (std::abs (b.gainDb()) < 4.5);
        CHECK (juce::jmax (a.peak, b.peak) < 1.5f);
    }
}

TEST_CASE ("Passer d'un preset à l'autre ne fait pas de clic", "[presets][clicks]")
{
    auto p = makeProcessor();
    const auto count = p->getPresets().getNumPresets();

    for (int i = 0; i < count; ++i)
    {
        const auto from = i, to = (i + 1) % count;
        bool finite = true;
        const auto ratio = transitionRatio ([from] (ChrysalisProcessor& q) { q.getPresets().load (from); },
                                            [to] (ChrysalisProcessor& q) { q.getPresets().load (to); }, finite);

        INFO (p->getPresets().getName (from).toStdString() << " -> " << p->getPresets().getName (to).toStdString()
                                                           << " : x" << ratio);
        CHECK (finite);
        CHECK (ratio < clickThreshold);
    }
}

// Bug v8 : dans FL, après un changement de preset il fallait recliquer sur le plugin. Côté audio : 100
// changements rapides (parfois au milieu d'un fondu), à plusieurs fréquences et tailles de bloc, ne doivent
// jamais laisser plus de 100 ms de silence, ni de NaN, et le son doit revenir à son niveau ensuite.
TEST_CASE ("100 changements de preset rapides : pas de silence durable ni de NaN", "[presets][stress]")
{
    for (const auto& [rate, blockSize] : { std::pair { 48000.0, 256 }, std::pair { 44100.0, 1024 }, std::pair { 48000.0, 33 } })
    {
        auto p = makeProcessor (rate, blockSize);
        const auto count = p->getPresets().getNumPresets();
        juce::Random random (42);
        Source source;
        source.sampleRate = rate;

        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;
        bool finite = true;
        int silentSamples = 0, longestSilence = 0;

        auto runBlocks = [&] (int numBlocks)
        {
            for (int b = 0; b < numBlocks; ++b)
            {
                source.fill (buffer, blockSize);
                p->processBlock (buffer, midi);

                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < blockSize; ++i)
                        finite = finite && std::isfinite (buffer.getSample (ch, i));

                const auto rms = buffer.getRMSLevel (0, 0, blockSize);
                silentSamples = rms < 1.0e-3f ? silentSamples + blockSize : 0;
                longestSilence = juce::jmax (longestSilence, silentSamples);
            }
        };

        for (int change = 0; change < 100; ++change)
        {
            p->getPresets().load (random.nextInt (count));

            // Parfois un seul bloc avant le suivant (en plein fondu), parfois ~150 ms.
            const auto wait = random.nextBool() ? 1 : (int) (0.15 * rate / blockSize);
            runBlocks (juce::jmax (1, wait));
        }

        runBlocks ((int) (0.5 * rate / blockSize));

        Stats after;
        Source steady;
        steady.sampleRate = rate;
        process (*p, &steady, (int) (1.0 * rate / blockSize), after, blockSize);

        INFO (rate << " Hz, blocs de " << blockSize << " : plus long silence " << longestSilence / rate * 1000.0
                    << " ms, niveau final " << after.gainDb() << " dB");
        CHECK (finite);
        CHECK (after.finite);
        CHECK (longestSilence / rate < 0.1);
        CHECK (std::abs (after.gainDb()) < 6.0);
    }
}

TEST_CASE ("Charger un preset ne prévient l'hôte que pour ce qui change, dans des gestes", "[presets][host]")
{
    // Hôte factice : compte les changements de paramètres et les gestes, comme FL les reçoit.
    struct CountingHost : juce::AudioProcessorListener
    {
        int changes = 0, gestureBegins = 0, gestureEnds = 0, openGestures = 0, changesOutsideGesture = 0;
        std::map<int, int> onToggles;  // index -> nombre de passages de « On »
        std::set<int> onParameters;

        void audioProcessorParameterChanged (juce::AudioProcessor*, int index, float) override
        {
            ++changes;

            if (openGestures == 0)
                ++changesOutsideGesture;

            if (onParameters.count (index) > 0)
                ++onToggles[index];
        }

        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
        void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int) override { ++gestureBegins; ++openGestures; }
        void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int) override { ++gestureEnds; --openGestures; }
    };

    auto p = makeProcessor();
    CountingHost host;

    for (const auto& module : p->getRack().getModules())
        host.onParameters.insert (p->apvts.getParameter (module->getInfo().onParamId)->getParameterIndex());

    loadPreset (*p, "Dark Orchidae");
    p->addListener (&host);
    loadPreset (*p, "Midnight Bloom");  // chorus et distorsion restent allumés, l'EQ s'éteint, le phaser s'allume
    p->removeListener (&host);

    INFO (host.changes << " changements, " << host.gestureBegins << " gestes");
    CHECK (host.changes > 0);
    CHECK (host.changes < 60);  // bien moins que le nombre total de paramètres
    CHECK (host.changesOutsideGesture == 0);
    CHECK (host.gestureBegins == host.gestureEnds);

    // Aucun module n'est éteint puis rallumé : au plus un changement de « On » par module.
    for (const auto& [index, toggles] : host.onToggles)
        CHECK (toggles <= 1);

    // Recharger le même preset ne change rien, donc ne prévient pas l'hôte.
    CountingHost again;
    p->addListener (&again);
    loadPreset (*p, "Midnight Bloom");
    p->removeListener (&again);
    CHECK (again.changes == 0);
}

TEST_CASE ("Ordre de la chaîne", "[presets][order]")
{
    auto p = makeProcessor();
    loadPreset (*p, "Dark Orchidae");
    p->moveModule (p->getRack().indexOf ("chorus"), 1);

    CHECK (p->apvts.state.getProperty (StateIDs::chain).toString().startsWith ("dist chorus"));
    CHECK (p->getRack().getOrder().front() == p->getRack().indexOf ("dist"));

    SECTION ("inverser l'ordre ne fait pas de clic")
    {
        bool finite = true;
        const auto ratio = transitionRatio ([] (ChrysalisProcessor& q) { loadPreset (q, "Dark Orchidae"); },
                                            [] (ChrysalisProcessor& q) { q.moveModule (q.getRack().indexOf ("chorus"), 1); },
                                            finite);
        CHECK (finite);
        CHECK (ratio < clickThreshold);
    }
}

// Changement d'ordre avec un Delay : le fondu s'applique aussi à l'entrée de la chaîne, donc la ligne du Delay
// n'enregistre pas l'ancien signal puis le nouveau (la cassure ressortirait en écho 0,5 s plus tard).
TEST_CASE ("Changer l'ordre ne laisse pas de cassure rejouée par un écho", "[presets][order]")
{
    auto p = makeProcessor();
    set (*p, "eq_on", 1.0f);
    set (*p, "eq_low", 12.0f);    // l'EQ (avant le Delay) multiplie le niveau : la ligne enregistre un vrai saut
    set (*p, "eq_lowfreq", 2000.0f);
    set (*p, "delay_on", 1.0f);
    set (*p, "delay_division", 3.0f);  // 1/4 = 0,5 s à 120 BPM
    set (*p, "delay_feedback", 0.0f);
    set (*p, "delay_mix", 50.0f);

    Source source;
    Stats settle, before;
    process (*p, &source, blocksFor (1.5), settle);
    before.continueFrom (settle);
    process (*p, &source, blocksFor (0.5), before);

    // Delay en tête de chaîne, avant l'EQ.
    auto order = p->getRack().getOrder();
    const auto delayIndex = p->getRack().indexOf ("delay");
    order.erase (std::find (order.begin(), order.end(), delayIndex));
    order.insert (order.begin(), delayIndex);
    p->setChainOrder (order);

    Stats during, echo, after;
    during.continueFrom (before);
    process (*p, &source, blocksFor (0.4), during);
    echo.continueFrom (during);
    process (*p, &source, blocksFor (0.3), echo);  // l'écho du moment du changement (0,5 s plus tard)
    after.continueFrom (echo);
    process (*p, &source, blocksFor (1.0), after);

    const auto steady = juce::jmax (before.maxCurvature, after.maxCurvature);
    INFO ("pendant x" << during.maxCurvature / steady << ", écho x" << echo.maxCurvature / steady);
    CHECK (during.maxCurvature / steady < clickThreshold);
    CHECK (echo.maxCurvature / steady < clickThreshold);
}

// Avec de gros blocs, le changement d'ordre a lieu au milieu du bloc, là où le silence est atteint : jamais un bloc
// entier muet, même si l'on change de preset à chaque bloc.
TEST_CASE ("Gros blocs : un changement d'ordre ne rend jamais un bloc muet", "[presets][order]")
{
    const double rate = 44100.0;
    const int blockSize = 2048;
    auto p = makeProcessor (rate, blockSize);
    Source source;
    source.sampleRate = rate;
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    float quietest = 1.0f;

    for (int b = 0; b < 20; ++b)
    {
        if (b >= 4)
            loadPreset (*p, b % 2 == 0 ? "Dark Orchidae" : "Glass Iris");  // ordres différents

        source.fill (buffer, blockSize);
        p->processBlock (buffer, midi);

        if (b >= 4)
            quietest = juce::jmin (quietest, buffer.getRMSLevel (0, 0, blockSize));
    }

    INFO ("bloc le plus calme : rms " << quietest);
    CHECK (quietest > 1.0e-2f);
}

TEST_CASE ("Nouvelle instance : un preset affiche ses effets allumés, même cachés par défaut", "[presets]")
{
    auto p = makeProcessor();
    REQUIRE (! p->apvts.state.hasProperty (StateIDs::visible));
    loadPreset (*p, "Crushed Dahlia");  // Bitcrusher et Granular : cachés dans une nouvelle instance
    const auto visible = p->getVisibleModules();

    for (const auto* id : { "bitcrusher", "granular" })
    {
        INFO (id);
        CHECK (visible[(size_t) p->getRack().indexOf (id)]);
    }

    CHECK (visible[(size_t) p->getRack().indexOf ("chorus")]);  // les effets déjà affichés le restent
}
