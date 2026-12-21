// Delay v13 P5 (spec d'Anis §5) : temps des échos (divisions 1/32 à 1/1, T, D, tempo de l'hôte), feedback, Mono /
// Stereo / Ping Pong, Stereo Spread, Ducking, stabilité jusqu'à 90 %, changements de temps et d'état spatial sans clic,
// sommation mono, Clean net et Vintage coloré, Amount 0 % = sec exact, temps trop long divisé (jamais tronqué), migration.

#include "helpers/AudioTestHelpers.h"
#include "dsp/modules/Delay.h"
#include "state/UserPresets.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

namespace
{
    // Delay seul (Clean), Mix 100 %, filtres Off, sans Spread ni Ducking, un seul écho (feedback 0).
    std::unique_ptr<ChrysalisProcessor> cleanDelay()
    {
        auto p = makeProcessor();
        set (*p, "delay_on", 1.0f);
        set (*p, "delay_mix", 100.0f);
        set (*p, "delay_feedback", 0.0f);
        set (*p, "delay_lowcut", 20.0f);
        set (*p, "delay_highcut", 20000.0f);
        set (*p, "delay_width", 0.0f);
        set (*p, "delay_ducking", 0.0f);
        return p;
    }

    // Réponse à une impulsion (gauche, droite), après mise en route ; la latence du plugin est retirée.
    std::pair<std::vector<float>, std::vector<float>> impulseResponse (ChrysalisProcessor& p, double seconds,
                                                                       bool leftOnly = false)
    {
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;

        for (int b = 0; b < blocksFor (0.3); ++b)
        {
            buffer.clear();
            p.processBlock (buffer, midi);
        }

        std::vector<float> left, right;

        for (int b = 0; b < blocksFor (seconds); ++b)
        {
            buffer.clear();

            if (b == 0)
            {
                buffer.setSample (0, 0, 1.0f);

                if (! leftOnly)
                    buffer.setSample (1, 0, 1.0f);
            }

            p.processBlock (buffer, midi);

            for (int i = 0; i < defaultBlock; ++i)
            {
                left.push_back (buffer.getSample (0, i));
                right.push_back (buffer.getSample (1, i));
            }
        }

        const auto latency = (size_t) p.getLatencySamples();
        left.erase (left.begin(), left.begin() + (std::ptrdiff_t) latency);
        right.erase (right.begin(), right.begin() + (std::ptrdiff_t) latency);
        return { left, right };
    }

    // Position (en secondes) et hauteur de la crête la plus forte dans [from, to] secondes.
    std::pair<double, float> peakIn (const std::vector<float>& signal, double from, double to)
    {
        double at = 0.0;
        float peak = 0.0f;

        for (auto i = (size_t) (from * defaultRate); i < juce::jmin (signal.size(), (size_t) (to * defaultRate)); ++i)
        {
            if (std::abs (signal[i]) > peak)
            {
                peak = std::abs (signal[i]);
                at = (double) i / defaultRate;
            }
        }

        return { at, peak };
    }
}

TEST_CASE ("Delay : temps des échos (divisions, T, D) à 120 BPM", "[delay]")
{
    struct Case { const char* name; float division, triplet, dotted; double expected; };

    for (const auto& c : { Case { "1/32", 0.0f, 0.0f, 0.0f, 0.0625 }, Case { "1/8", 2.0f, 0.0f, 0.0f, 0.25 },
                           Case { "1/8 + T", 2.0f, 1.0f, 0.0f, 0.25 * 2.0 / 3.0 }, Case { "1/8 + D", 2.0f, 0.0f, 1.0f, 0.375 },
                           Case { "1/4", 3.0f, 0.0f, 0.0f, 0.5 }, Case { "1/1", 5.0f, 0.0f, 0.0f, 2.0 } })
    {
        auto p = cleanDelay();
        set (*p, "delay_division", c.division);
        set (*p, "delay_triplet", c.triplet);
        set (*p, "delay_dotted", c.dotted);

        const auto [left, right] = impulseResponse (*p, c.expected + 0.5);
        const auto [at, peak] = peakIn (left, 0.005, c.expected + 0.4);
        INFO (c.name << " : écho à " << at << " s (attendu " << c.expected << " s), crête " << peak);
        CHECK (std::abs (at - c.expected) < 0.0005);
        CHECK (peak > 0.5f);
    }
}

TEST_CASE ("Delay : chaque répétition = Feedback x 0,95 de la précédente, dosée par Amount", "[delay]")
{
    auto p = cleanDelay();
    set (*p, "delay_feedback", 50.0f);
    set (*p, "delay_division", 3.0f);  // 1/4 = 0,5 s

    const auto [left, right] = impulseResponse (*p, 1.7);
    const auto first = peakIn (left, 0.4, 0.6).second;
    const auto second = peakIn (left, 0.9, 1.1).second;
    const auto third = peakIn (left, 1.4, 1.6).second;
    INFO ("échos : " << first << ", " << second << ", " << third);
    CHECK (std::abs (second / first - 0.475f) < 0.03f);
    CHECK (std::abs (third / second - 0.475f) < 0.03f);

    // Amount 50 % : Feedback x (0,75 + 0,25 x 0,5).
    auto q = cleanDelay();
    set (*q, "delay_feedback", 50.0f);
    set (*q, "delay_division", 3.0f);
    set (*q, "delay_macro", 50.0f);
    const auto [l2, r2] = impulseResponse (*q, 1.2);
    const auto ratio = peakIn (l2, 0.9, 1.1).second / peakIn (l2, 0.4, 0.6).second;
    INFO ("Amount 50 % : rapport " << ratio);
    CHECK (std::abs (ratio - 0.475f * 0.875f) < 0.03f);
}

TEST_CASE ("Delay Ping Pong : les échos alternent gauche, droite", "[delay]")
{
    auto p = cleanDelay();
    set (*p, "delay_space", 2.0f);
    set (*p, "delay_feedback", 60.0f);
    set (*p, "delay_division", 3.0f);  // 0,5 s

    const auto [left, right] = impulseResponse (*p, 1.7);
    const auto l1 = peakIn (left, 0.4, 0.6).second, r1 = peakIn (right, 0.4, 0.6).second;
    const auto l2 = peakIn (left, 0.9, 1.1).second, r2 = peakIn (right, 0.9, 1.1).second;
    INFO ("1er écho G " << l1 << " / D " << r1 << ", 2e écho G " << l2 << " / D " << r2);
    CHECK (l1 > 0.3f);
    CHECK (r1 < l1 * 0.01f);
    CHECK (r2 > 0.1f);
    CHECK (l2 < r2 * 0.01f);
}

TEST_CASE ("Delay : Mono centré et normalisé, Spread décale la droite seulement en Stereo", "[delay]")
{
    // Impulsion à gauche seulement : en Mono, l'écho est au centre, à moitié (pas de +6 dB), même avec Spread à fond.
    {
        auto p = cleanDelay();
        set (*p, "delay_space", 0.0f);
        set (*p, "delay_width", 100.0f);
        set (*p, "delay_division", 3.0f);
        const auto [left, right] = impulseResponse (*p, 0.8, true);
        const auto l = peakIn (left, 0.4, 0.7), r = peakIn (right, 0.4, 0.7);
        INFO ("Mono : G " << l.second << " à " << l.first << " s, D " << r.second << " à " << r.first << " s");
        CHECK (std::abs (l.second - 0.5f) < 0.03f);
        CHECK (std::abs (r.second - 0.5f) < 0.03f);
        CHECK (std::abs (l.first - r.first) < 0.0002);
    }

    // Stereo, impulsion des deux côtés : Spread 100 % = la droite 10 ms plus tard ; 0 % = au même instant.
    for (const auto spread : { 0.0f, 100.0f })
    {
        auto p = cleanDelay();
        set (*p, "delay_space", 1.0f);
        set (*p, "delay_width", spread);
        set (*p, "delay_division", 3.0f);
        const auto [left, right] = impulseResponse (*p, 0.8);
        const auto gap = peakIn (right, 0.4, 0.7).first - peakIn (left, 0.4, 0.7).first;
        INFO ("Spread " << spread << " : écart " << gap * 1000.0 << " ms");
        CHECK (std::abs (gap - spread * 0.0001) < 0.0003);
    }
}

TEST_CASE ("Delay : Ducking baisse les échos tant que l'entrée joue, OFF = aucun effet", "[delay]")
{
    auto level = [] (float ducking)
    {
        auto p = cleanDelay();
        set (*p, "delay_feedback", 60.0f);
        set (*p, "delay_ducking", ducking);
        set (*p, "delay_duck", 100.0f);
        Source saw;
        saw.saw = true;
        Stats playing;
        process (*p, &saw, blocksFor (2.0), playing);
        return playing.outSquares;
    };

    const auto off = level (0.0f), on = level (1.0f);
    INFO ("énergie des échos pendant le jeu : OFF " << off << ", ON " << on);
    CHECK (on < off * 0.4);
}

TEST_CASE ("Delay : stable jusqu'à 90 % (toutes les couleurs ; Mono, Stereo, Ping Pong)", "[delay]")
{
    for (int mode = 0; mode < 5; ++mode)
        for (int space = 0; space < 3; ++space)
        {
            auto p = makeProcessor();
            const auto index = p->getRack().indexOf ("delay");
            set (*p, "delay_on", 1.0f);
            p->selectMode (index, mode);
            set (*p, "delay_space", (float) space);
            set (*p, "delay_feedback", 90.0f);
            set (*p, "delay_macro", 100.0f);
            set (*p, "delay_division", 0.0f);  // 1/32 : beaucoup de passages dans la boucle
            set (*p, "delay_dotted", 0.0f);

            Source saw;
            saw.saw = true;
            Stats playing, after;
            process (*p, &saw, blocksFor (3.0), playing);
            process (*p, nullptr, blocksFor (3.0), after);

            INFO ("mode " << mode << ", espace " << space << " : crête " << playing.peak << " puis " << after.peak);
            CHECK (playing.finite);
            CHECK (after.finite);
            CHECK (playing.peak < 2.0f);
            CHECK (after.peak < playing.peak);  // les répétitions finissent par décroître : pas d'auto-oscillation
        }
}

TEST_CASE ("Delay : changer le temps ou l'état spatial ne fait pas de clic", "[delay][clicks]")
{
    for (const auto mode : { 0, 1, 2, 3, 4 })
    {
        auto setup = [mode] (ChrysalisProcessor& q)
        {
            set (q, "delay_on", 1.0f);
            q.selectMode (q.getRack().indexOf ("delay"), mode);
            set (q, "delay_division", 2.0f);
        };

        bool finite = true;
        auto ratio = transitionRatio (setup, [] (ChrysalisProcessor& q) { set (q, "delay_division", 3.0f); }, finite);
        INFO ("couleur " << mode << ", temps : x" << ratio);
        CHECK (finite);
        CHECK (ratio < clickThreshold);

        for (const auto space : { 0.0f, 2.0f })
        {
            ratio = transitionRatio (setup, [space] (ChrysalisProcessor& q) { set (q, "delay_space", space); }, finite);
            INFO ("couleur " << mode << ", état spatial " << space << " : x" << ratio);
            CHECK (finite);
            CHECK (ratio < clickThreshold);
        }
    }
}

TEST_CASE ("Delay : sommation mono (perte mesurée, jamais d'annulation)", "[delay][mono]")
{
    for (const auto& [name, space, spread] : { std::tuple { "Mono", 0.0f, 100.0f }, std::tuple { "Stereo, Spread 0", 1.0f, 0.0f },
                                               std::tuple { "Stereo, Spread 100", 1.0f, 100.0f }, std::tuple { "Ping Pong", 2.0f, 40.0f } })
    {
        auto p = makeProcessor();
        set (*p, "delay_on", 1.0f);
        set (*p, "delay_mix", 100.0f);
        set (*p, "delay_space", space);
        set (*p, "delay_width", spread);

        Source saw;
        saw.saw = true;
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        double stereoPower = 0.0, monoPower = 0.0;

        for (int b = 0; b < blocksFor (4.0); ++b)
        {
            saw.fill (buffer, defaultBlock);
            buffer.copyFrom (1, 0, buffer, 0, 0, defaultBlock);  // même signal sur L et R
            p->processBlock (buffer, midi);

            if (b > blocksFor (1.0))
                for (int i = 0; i < defaultBlock; ++i)
                {
                    const auto l = (double) buffer.getSample (0, i), r = (double) buffer.getSample (1, i);
                    stereoPower += 0.5 * (l * l + r * r);
                    monoPower += 0.25 * (l + r) * (l + r);
                }
        }

        const auto lossDb = 10.0 * std::log10 (monoPower / juce::jmax (1.0e-30, stereoPower));
        INFO (name << " : " << lossDb << " dB en mono");
        CHECK (lossDb > -4.0);
    }
}

TEST_CASE ("Delay Clean : échos nets, le 4e garde la forme du 1er ; Vintage colore", "[delay]")
{
    // Netteté d'un écho : crête / racine de l'énergie de la fenêtre (1 = une impulsion intacte).
    auto crest = [] (const std::vector<float>& s, double from, double to)
    {
        double energy = 0.0;
        float peak = 0.0f;

        for (auto i = (size_t) (from * defaultRate); i < juce::jmin (s.size(), (size_t) (to * defaultRate)); ++i)
        {
            energy += (double) s[i] * s[i];
            peak = juce::jmax (peak, std::abs (s[i]));
        }

        return std::pair { (double) peak / std::sqrt (energy + 1.0e-30), energy };
    };

    double crests[2] {};

    for (const auto mode : { 0, 1 })  // Clean, Vintage
    {
        auto p = makeProcessor();
        set (*p, "delay_on", 1.0f);
        p->selectMode (p->getRack().indexOf ("delay"), mode);
        set (*p, "delay_mix", 100.0f);
        set (*p, "delay_feedback", 50.0f);
        set (*p, "delay_division", 3.0f);  // 1/4 = 0,5 s
        set (*p, "delay_dotted", 0.0f);

        const auto [left, right] = impulseResponse (*p, 2.2);
        const auto [crest1, energy1] = crest (left, 0.45, 0.6);
        const auto [crest4, energy4] = crest (left, 1.95, 2.1);
        INFO ("mode " << mode << " : netteté écho 1 " << crest1 << ", écho 4 " << crest4
                      << ", écho 4 / écho 1 " << 10.0 * std::log10 (energy4 / energy1) << " dB");
        crests[mode] = crest4;

        if (mode == 0)
        {
            CHECK (crest4 > 0.85 * crest1);                                                   // forme gardée
            CHECK (std::abs (10.0 * std::log10 (energy4 / energy1) - 20.0 * 3.0 * std::log10 (0.475)) < 1.0);  // aucun timbre perdu
        }
    }

    CHECK (crests[0] > crests[1]);  // Vintage arrondit ses échos
}

TEST_CASE ("Delay : Amount 0 % = sec exact ; temps trop long divisé par deux, jamais tronqué", "[delay][amount]")
{
    auto p = makeProcessor();
    set (*p, "delay_on", 1.0f);
    set (*p, "delay_macro", 0.0f);

    // Le sec est retardé de la latence fixe du plugin (31 échantillons depuis la v0.10.3, suréchantillonnage de la
    // Distortion) : on le compare à l'entrée retardée d'autant.
    const auto latency = p->getLatencySamples();
    std::vector<float> history[2];
    Source saw;
    saw.saw = true;
    juce::AudioBuffer<float> buffer (2, defaultBlock);
    juce::MidiBuffer midi;
    float maxDiff = 0.0f;

    for (int b = 0; b < blocksFor (2.0); ++b)
    {
        saw.fill (buffer, defaultBlock);

        for (int ch = 0; ch < 2; ++ch)
            history[ch].insert (history[ch].end(), buffer.getReadPointer (ch), buffer.getReadPointer (ch) + defaultBlock);

        p->processBlock (buffer, midi);

        if (b > blocksFor (0.2))
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < defaultBlock; ++i)
                    maxDiff = juce::jmax (maxDiff, std::abs (buffer.getSample (ch, i) - history[ch][(size_t) (b * defaultBlock + i - latency)]));
    }

    CHECK (maxDiff == 0.0f);

    // 1/1 pointée à 20 BPM = 18 s > 12 s : l'écho arrive à 9 s (moitié), pas en silence.
    struct SlowHost : juce::AudioPlayHead
    {
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (20.0);
            info.setIsPlaying (true);
            return info;
        }
    } host;

    auto q = cleanDelay();
    q->setPlayHead (&host);
    set (*q, "delay_division", 5.0f);
    set (*q, "delay_dotted", 1.0f);
    const auto [left, right] = impulseResponse (*q, 9.5);
    q->setPlayHead (nullptr);
    const auto [at, peak] = peakIn (left, 0.1, 9.4);
    INFO ("écho à " << at << " s, crête " << peak);
    CHECK (std::abs (at - 9.0) < 0.002);
    CHECK (peak > 0.5f);
}

TEST_CASE ("Delay v0.11 : Reel a trois têtes, BBD s'assombrit avec le temps, Diffuse étale les échos", "[delay][engines]")
{
    auto inMode = [] (int mode, float division)
    {
        auto p = cleanDelay();
        p->selectMode (p->getRack().indexOf ("delay"), mode);
        set (*p, "delay_mix", 100.0f);
        set (*p, "delay_feedback", 0.0f);
        set (*p, "delay_width", 0.0f);
        set (*p, "delay_dotted", 0.0f);
        set (*p, "delay_division", division);
        return p;
    };

    // Reel : une impulsion, trois échos (T, 2T, 3T) même sans feedback ; Vintage : un seul.
    for (const auto mode : { 1, 2 })
    {
        auto p = inMode (mode, 2.0f);  // 1/8 = 0,25 s
        const auto [left, right] = impulseResponse (*p, 1.2);
        const auto first = peakIn (left, 0.2, 0.3).second, second = peakIn (left, 0.45, 0.55).second, third = peakIn (left, 0.7, 0.8).second;
        INFO ("mode " << mode << " : têtes " << first << ", " << second << ", " << third);
        CHECK (first > 0.05f);

        if (mode == 2)
        {
            CHECK (second > 0.4f * first);
            CHECK (third > 0.3f * first);
        }
        else
            CHECK (second < 0.01f * first);
    }

    // BBD : aigus restants (pente / énergie) au premier écho, temps court contre temps long.
    double brightness[2] {};

    for (int i = 0; i < 2; ++i)
    {
        auto p = inMode (3, i == 0 ? 1.0f : 4.0f);  // 1/16 = 0,125 s ; 1/2 = 1 s
        const auto [left, right] = impulseResponse (*p, 1.4);
        double slope = 0.0, energy = 1.0e-30;

        for (size_t n = 1; n < left.size(); ++n)
        {
            slope += (left[n] - left[n - 1]) * (left[n] - left[n - 1]);
            energy += left[n] * left[n];
        }

        brightness[i] = slope / energy;
    }

    INFO ("BBD : aigus à 1/16 " << brightness[0] << ", à 1/2 " << brightness[1]);
    CHECK (brightness[1] < 0.6 * brightness[0]);

    // Diffuse : la crête du premier écho est bien plus basse à énergie égale (étalé), rien n'est perdu.
    double crest[2] {};

    for (int i = 0; i < 2; ++i)
    {
        auto p = inMode (i == 0 ? 1 : 4, 3.0f);
        set (*p, "delay_lowcut", 20.0f);
        set (*p, "delay_highcut", 20000.0f);
        const auto [left, right] = impulseResponse (*p, 1.4);
        double energy = 1.0e-30;

        for (const auto x : left)
            energy += x * x;

        crest[i] = peakIn (left, 0.3, 1.3).second / std::sqrt (energy);
    }

    INFO ("netteté : Vintage " << crest[0] << ", Diffuse " << crest[1]);
    CHECK (crest[1] < 0.5 * crest[0]);
}

TEST_CASE ("Delay : anciens projets et anciens presets utilisateur convertis", "[delay][state]")
{
    juce::ValueTree state ("CHRYSALIS");
    state.setProperty (StateIDs::version, 7, nullptr);

    auto add = [&state] (const char* id, float value)
    {
        juce::ValueTree node ("PARAM");
        node.setProperty ("id", id, nullptr);
        node.setProperty ("value", value, nullptr);
        state.appendChild (node, nullptr);
    };

    add ("delay_on", 1.0f);
    add ("delay_mode", 4.0f);       // Dub
    add ("delay_macro", 40.0f);
    add ("delay_division", 6.0f);   // Free
    add ("delay_time", 250.0f);     // 250 ms = 1/8 à 120 BPM
    add ("delay_duck", 35.0f);

    juce::MemoryBlock block;
    juce::AudioProcessor::copyXmlToBinary (*state.createXml(), block);
    auto p = makeProcessor();
    p->setStateInformation (block.getData(), (int) block.getSize());
    auto value = [&p] (const char* id) { return p->apvts.getRawParameterValue (id)->load(); };
    CHECK (value ("delay_mode") == 1.0f);      // Vintage
    CHECK (value ("delay_space") == 2.0f);     // Dub gardait son Ping Pong
    CHECK (value ("delay_division") == 2.0f);  // 1/8
    CHECK (value ("delay_ducking") == 1.0f);
    CHECK (std::abs (value ("delay_macro") - 80.0f) < 0.05f);

    juce::XmlElement xml ("ChrysalisPreset");
    xml.setAttribute ("formatVersion", 5);
    xml.createNewChildElement ("Chain")->setAttribute ("order", "delay");
    auto* effect = xml.createNewChildElement ("Effect");
    effect->setAttribute ("id", "delay");
    effect->setAttribute ("on", 1);
    effect->setAttribute ("mode", "Ping-Pong");

    for (const auto& [id, v] : { std::pair { "division", 1.0 }, std::pair { "macro", 50.0 } })
    {
        auto* param = effect->createNewChildElement ("Param");
        param->setAttribute ("id", id);
        param->setAttribute ("value", v);
    }

    PresetFormat::Loaded loaded;
    REQUIRE (PresetFormat::read (xml, p->apvts, p->getRack(), loaded));
    std::map<juce::String, float> values;

    for (const auto& [id, v] : loaded.preset.values)
        values[id] = v;

    CHECK (values["delay_mode"] == 0.0f);      // Clean
    CHECK (values["delay_space"] == 2.0f);     // + Ping Pong
    CHECK (values["delay_division"] == 2.0f);  // 1/8
    CHECK (values["delay_macro"] == 100.0f);
}

#include "PluginEditor.h"

TEST_CASE ("Delay : le bouton d'état spatial fait Mono -> Stereo -> Ping Pong -> Mono, libellé = état actif", "[delay][ui]")
{
    auto p = makeProcessor();
    const auto index = p->getRack().indexOf ("delay");
    p->setModuleVisible (index, true);
    std::unique_ptr<ChrysalisEditor> editor (dynamic_cast<ChrysalisEditor*> (p->createEditorAndMakeActive()));
    REQUIRE (editor != nullptr);

    auto& strip = editor->getStripForTest (index);
    juce::Button* cycle = nullptr;
    juce::Button* duck = nullptr;

    for (auto* child : strip.getChildren())
        if (auto* button = dynamic_cast<juce::Button*> (child))
        {
            if (button->getButtonText() == "STEREO")
                cycle = button;
            else if (button->getButtonText() == "DUCK")
                duck = button;
        }

    REQUIRE (cycle != nullptr);  // défaut : Stereo
    REQUIRE (duck != nullptr);
    CHECK (! duck->getToggleState());  // Ducking OFF par défaut

    const juce::StringArray expected { "PING PONG", "MONO", "STEREO", "PING PONG" };
    const float spaces[] { 2.0f, 0.0f, 1.0f, 2.0f };

    for (int i = 0; i < expected.size(); ++i)
    {
        cycle->onClick();
        CHECK (p->apvts.getRawParameterValue ("delay_space")->load() == spaces[i]);
        CHECK (cycle->getButtonText() == expected[i]);
    }

    p->editorBeingDeleted (editor.get());
}
