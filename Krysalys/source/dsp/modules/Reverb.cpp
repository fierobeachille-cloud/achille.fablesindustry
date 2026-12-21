#include "Reverb.h"
#include "../../ui/fables/FablesTheme.h"

#include "../ParamFormat.h"

namespace
{
    // Room 0..100 % -> taille de 12 à 120 ms (longueur moyenne des lignes), exponentielle : chaque pas s'entend.
    // La macro Size peut ensuite aller jusqu'à 250 ms (ReverbNetwork::maxRoomSeconds).
    constexpr float roomFullScaleSeconds = 0.12f;

    float roomPercentToSeconds (float percent) noexcept
    {
        return roomFullScaleSeconds * std::pow (10.0f, (juce::jlimit (0.0f, 100.0f, percent) - 100.0f) * 0.01f);
    }

    constexpr float maxDecaySeconds = 60.0f;  // Decay 20 s + macro Size à fond (x 32), borné
}

Reverb::Reverb()
    : EffectModule ("reverb", "Reverb", Fables::reverb)
{
    auto mode = [] (float room, float decay, float predelay, float diffusion, float early, float lowcut, float highcut,
                    float modulation, float shimmer, float width, float mix)
    {
        return std::vector<std::pair<juce::String, float>> {
            { "room", room }, { "decay", decay }, { "predelay", predelay }, { "diffusion", diffusion }, { "early", early },
            { "lowcut", lowcut }, { "highcut", highcut }, { "modulation", modulation }, { "shimmer", shimmer },
            { "width", width }, { "mix", mix }, { "engine", 0.0f }, { "era", 2.0f }, { "lowdecay", 1.0f }, { "highdecay", 0.5f } };
    };

    // Modes du second moteur (v0.11) : mêmes réglages, plus le moteur, l'époque et le déclin par bande.
    auto eraMode = [] (float engineIndex, float eraIndex, float room, float decay, float predelay, float lowcut, float highcut,
                   float modulation, float lowDecay, float highDecay, float mix)
    {
        return std::vector<std::pair<juce::String, float>> {
            { "room", room }, { "decay", decay }, { "predelay", predelay }, { "diffusion", 100.0f }, { "early", 0.0f },
            { "lowcut", lowcut }, { "highcut", highcut }, { "modulation", modulation }, { "shimmer", 0.0f },
            { "width", 100.0f }, { "mix", mix }, { "engine", engineIndex }, { "era", eraIndex }, { "lowdecay", lowDecay },
            { "highdecay", highDecay } };
    };

    // Les modes ne touchent pas à Freeze : on change de couleur sans lâcher une queue tenue.
    declareModes ({
        { "Hall",    mode (60.0f, 2.5f, 15.0f, 85.0f, 30.0f, 80.0f, 8000.0f, 20.0f, 0.0f, 100.0f, 25.0f) },
        { "Room",    mode (25.0f, 0.8f, 5.0f, 70.0f, 60.0f, 120.0f, 9000.0f, 10.0f, 0.0f, 80.0f, 22.0f) },
        { "Plate",   mode (40.0f, 1.8f, 0.0f, 100.0f, 10.0f, 150.0f, 12000.0f, 15.0f, 0.0f, 100.0f, 25.0f) },
        { "Ambient", mode (100.0f, 8.0f, 40.0f, 100.0f, 0.0f, 200.0f, 5500.0f, 45.0f, 0.0f, 100.0f, 30.0f) },
        { "Shimmer", mode (80.0f, 6.0f, 20.0f, 100.0f, 0.0f, 300.0f, 9000.0f, 30.0f, 60.0f, 100.0f, 30.0f) },
        { "Vintage", mode (50.0f, 2.2f, 10.0f, 60.0f, 20.0f, 160.0f, 4200.0f, 70.0f, 0.0f, 70.0f, 28.0f) },
        // v0.11, repris de Reflekt. Ajoutés à la fin : les projets et presets existants gardent leur mode.
        { "Plate 78", eraMode (1.0f, 0.0f, 70.0f, 2.2f, 10.0f, 120.0f, 20000.0f, 20.0f, 1.0f, 0.55f, 27.0f) },
        { "Hall 86",  eraMode (2.0f, 1.0f, 70.0f, 3.2f, 25.0f, 100.0f, 20000.0f, 45.0f, 1.1f, 0.45f, 28.0f) },
        { "Cloud",    eraMode (3.0f, 2.0f, 90.0f, 10.0f, 60.0f, 180.0f, 14000.0f, 80.0f, 1.0f, 0.55f, 34.0f) },
    });

    // Noms longs : deux rangées (sur une seule, AMBIENT / SHIMMER / VINTAGE se touchent).
    declareModeRows (2);

    // Size : plus grande et plus longue (Room et Decay ensemble).
    declareMacro ("Size");
    declareCategory (ModuleCategory::space, false);

    // Fenêtre avancée en groupes (brief v11 §5).
    declareGroup ("Space", { "room", "decay", "predelay", "diffusion", "early", "freeze" });
    declareGroup ("Color", { "lowcut", "highcut", "modulation", "shimmer", "width", "mix" });
    declareGroup ("Engine", { "engine", "era", "lowdecay", "highdecay" });
}

void Reverb::addModuleParameters (juce::AudioProcessorParameterGroup& group)
{
    addKnob (group, "room", "Room", 60.0f);
    addKnob (group, "decay", "Decay", ParamFormat::skewed (0.2f, 20.0f, 2.0f), 2.5f, ParamFormat::seconds);
    addKnob (group, "predelay", "Pre-delay", ParamFormat::skewed (0.0f, 250.0f, 40.0f), 15.0f, ParamFormat::ms);
    addKnob (group, "diffusion", "Diffusion", 85.0f);
    addKnob (group, "early", "Early", 30.0f);
    addChoice (group, "freeze", "Freeze", { "Off", "Hold" }, 0);
    addKnob (group, "lowcut", "Low cut", ParamFormat::skewed (20.0f, 1000.0f, 150.0f), 80.0f, ParamFormat::hz);
    addKnob (group, "highcut", "High cut", ParamFormat::skewed (1000.0f, 20000.0f, 5000.0f), 8000.0f, ParamFormat::hz);
    addKnob (group, "modulation", "Modulation", 20.0f);
    addKnob (group, "shimmer", "Shimmer", 0.0f);
    addKnob (group, "width", "Width", 100.0f);

    auto factor = [] (float v) { return "x" + juce::String (v, 2); };
    addChoice (group, "engine", "Engine", { "Modern", "Plate", "Hall", "Cloud" }, 0);
    addChoice (group, "era", "Era", { "1978", "1986", "Now" }, 2);
    addKnob (group, "lowdecay", "Low decay", juce::NormalisableRange<float> (0.5f, 2.0f, 0.01f), 1.0f, factor);
    addKnob (group, "highdecay", "High decay", juce::NormalisableRange<float> (0.1f, 1.0f, 0.01f), 0.5f, factor);
}

void Reverb::attachModule (juce::AudioProcessorValueTreeState& apvts)
{
    auto raw = [&] (const char* suffix) { return apvts.getRawParameterValue (paramId (suffix)); };
    roomParam = raw ("room");
    decayParam = raw ("decay");
    preDelayParam = raw ("predelay");
    diffusionParam = raw ("diffusion");
    earlyParam = raw ("early");
    freezeParam = raw ("freeze");
    lowCutParam = raw ("lowcut");
    highCutParam = raw ("highcut");
    modulationParam = raw ("modulation");
    shimmerParam = raw ("shimmer");
    widthParam = raw ("width");
    engineParam = raw ("engine");
    eraParam = raw ("era");
    lowDecayParam = raw ("lowdecay");
    highDecayParam = raw ("highdecay");
}

void Reverb::prepareModule (const juce::dsp::ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;
    network.prepare (sampleRate);
    era.prepare (sampleRate);
    engineFadeStep = (float) (1.0 / (0.025 * sampleRate));

    decaySeconds.reset (sampleRate, 0.1);
    dampingHz.reset (sampleRate, 0.05);
    lowCutHz.reset (sampleRate, 0.05);

    for (auto* s : { &diffusion, &early, &modulation, &shimmer, &width })
        s->reset (sampleRate, 0.05);

    freeze.reset (sampleRate, 0.1);
    sizeGain.reset (sampleRate, 0.1);
}

int Reverb::engineTarget() const noexcept
{
    const auto space = juce::jlimit (0, 3, juce::roundToInt (engineParam->load()));
    return space == 0 ? 0 : space + 4 * juce::jlimit (0, 2, juce::roundToInt (eraParam->load()));
}

float Reverb::sizeAmount() const noexcept
{
    return 2.0f * (getMacro() - 0.5f);
}

float Reverb::sizeGrowth() const noexcept
{
    const auto up = juce::jmax (0.0f, sizeAmount());
    return up * up;
}

float Reverb::roomTarget() const noexcept
{
    // Macro Size : de -20 à +20 points de Room autour du réglage, puis au-dessus du milieu la pièce grandit encore
    // jusqu'à x 2,2 (250 ms au plus) : à fond, une salle démesurée.
    const auto room = roomPercentToSeconds (roomParam->load() + 20.0f * sizeAmount());
    return juce::jmin ((float) ReverbNetwork::maxRoomSeconds, room * (1.0f + 1.2f * sizeGrowth()));
}

// Decay x 2^(1,5 z + 3,5 z³) au-dessus du milieu (z de 0 à 1) : Size 62 % : x 1,35 ; 75 % : x 2,3 ; 88 % : x 6 ;
// x 32 à fond ; en dessous du milieu, comme avant (jusqu'à x 0,35).
float Reverb::decayMultiplier() const noexcept
{
    const auto z = sizeAmount();
    const auto up = juce::jmax (0.0f, z);
    return std::exp2 (1.5f * z + 3.5f * up * up * up);
}

// Avec Shimmer, le chemin à l'octave rend un peu d'énergie à chaque tour : au-delà d'une vingtaine de secondes, la
// décroissance ne suffit plus et la queue se maintient (un larsen discret, mesuré vers -73 dB). Decay est donc borné
// selon Shimmer : 60 s sans Shimmer, 14 s / racine (Shimmer) avec (18 s à 60 %, 14 s à 100 %).
float Reverb::decayLimit() const noexcept
{
    const auto amount = juce::jlimit (0.0f, 1.0f, shimmerParam->load() * 0.01f);
    return amount > 0.0f ? juce::jmin (maxDecaySeconds, 14.0f / std::sqrt (amount)) : maxDecaySeconds;
}

float Reverb::decayTarget() const noexcept
{
    return juce::jlimit (0.2f, decayLimit(), decayParam->load() * decayMultiplier());
}

double Reverb::getTailSeconds() const noexcept
{
    if (decayParam == nullptr)
        return 0.0;

    // Shimmer rallonge la queue (l'octave remonte l'énergie) : jusqu'à 2,4 x Decay au lieu de 1,4.
    const auto shimmerAmount = (double) juce::jlimit (0.0f, 1.0f, shimmerParam->load() * 0.01f);
    // Second moteur : Low decay allonge le grave.
    const auto low = engineTarget() > 0 ? juce::jmax (1.0, (double) lowDecayParam->load()) : 1.0;
    return (1.4 + shimmerAmount) * low * (double) decayTarget() + (double) preDelayParam->load() * 0.001 + 0.09 * (double) sizeGrowth() + 0.2;
}

ReverbNetwork::Control Reverb::currentControl() noexcept
{
    ReverbNetwork::Control c;
    c.roomSeconds = roomNow;
    c.decaySeconds = decaySeconds.getCurrentValue();
    c.dampingHz = dampingHz.getCurrentValue();
    c.modulation = modulation.getCurrentValue();
    return c;
}

// Ce que la macro Size ajoute au-dessus du milieu (g = sizeGrowth, 0..1) : pré-délai +90 ms, diffusion et densité
// vers 100 %, modulation +35 points, aigus moins amortis (High cut x 2,5, jusqu'à 18 kHz) ; et un gain qui retire
// une partie de la montée de niveau due à la durée (le réseau en compense déjà la moitié).
namespace
{
    struct SizeTargets
    {
        float preDelaySeconds, diffusion, modulation, dampingHz, gain;
    };

    SizeTargets sizeTargets (float growth, float decayMultiplier, float preDelayMs, float diffusion01, float modulation01,
                             float highCutHz) noexcept
    {
        return { (preDelayMs + 90.0f * growth) * 0.001f,
                 diffusion01 + (1.0f - diffusion01) * std::sqrt (growth),
                 juce::jmin (1.0f, modulation01 + 0.35f * growth),
                 juce::jmin (18000.0f, highCutHz * std::exp2 (1.3f * growth)),
                 decayMultiplier > 1.0f ? std::pow (decayMultiplier, -0.15f) : 1.0f };
    }
}

void Reverb::resetModule() noexcept
{
    const auto size = sizeTargets (sizeGrowth(), decayMultiplier(), preDelayParam->load(), diffusionParam->load() * 0.01f,
                                   modulationParam->load() * 0.01f, highCutParam->load());
    roomNow = roomGoal = roomTarget();
    decaySeconds.setCurrentAndTargetValue (decayTarget());
    dampingHz.setCurrentAndTargetValue (size.dampingHz);
    lowCutHz.setCurrentAndTargetValue (lowCutParam->load());
    diffusion.setCurrentAndTargetValue (size.diffusion);
    early.setCurrentAndTargetValue (earlyParam->load() * 0.01f);
    modulation.setCurrentAndTargetValue (size.modulation);
    sizeGain.setCurrentAndTargetValue (size.gain);
    shimmer.setCurrentAndTargetValue (shimmerParam->load() * 0.01f);
    width.setCurrentAndTargetValue (widthParam->load() * 0.01f);
    freeze.setCurrentAndTargetValue (freezeParam->load() >= 0.5f ? 1.0f : 0.0f);

    network.setPreDelay (size.preDelaySeconds);
    network.reset();
    network.setControl (currentControl(), false);
    lowCutCoeffs = Svf::coeffs (lowCutHz.getCurrentValue(), sampleRate);

    for (auto& f : lowCut)
        f.reset();

    for (auto& f : highCut)
        f.reset();

    highCutCoeffs = Svf::coeffs (juce::jmin (dampingHz.getCurrentValue(), 0.45f * (float) sampleRate), sampleRate);
    era.reset();
    engine = engineTarget();
    engineGain = 1.0f;
}

void Reverb::processWet (juce::dsp::AudioBlock<float> block) noexcept
{
    const auto numChannels = juce::jmin ((int) block.getNumChannels(), 2);
    const auto numSamples = (int) block.getNumSamples();

    if (numChannels == 0)
        return;

    const auto size = sizeTargets (sizeGrowth(), decayMultiplier(), preDelayParam->load(), diffusionParam->load() * 0.01f,
                                   modulationParam->load() * 0.01f, highCutParam->load());
    roomGoal = roomTarget();
    decaySeconds.setTargetValue (decayTarget());
    dampingHz.setTargetValue (size.dampingHz);
    lowCutHz.setTargetValue (lowCutParam->load());
    network.setPreDelay (size.preDelaySeconds);
    diffusion.setTargetValue (size.diffusion);
    early.setTargetValue (earlyParam->load() * 0.01f);
    modulation.setTargetValue (size.modulation);
    sizeGain.setTargetValue (size.gain);
    shimmer.setTargetValue (shimmerParam->load() * 0.01f);
    width.setTargetValue (widthParam->load() * 0.01f);
    freeze.setTargetValue (freezeParam->load() >= 0.5f ? 1.0f : 0.0f);

    auto* left = block.getChannelPointer (0);
    auto* right = numChannels == 2 ? block.getChannelPointer (1) : nullptr;

    // Par morceaux de 32 : le moteur actif, puis le fondu de changement de moteur. Au silence, l'autre repart à vide.
    for (int offset = 0; offset < numSamples; offset += ReverbNetwork::maxChunk)
    {
        const auto n = juce::jmin (ReverbNetwork::maxChunk, numSamples - offset);
        const auto wanted = engineTarget();
        auto* l = left + offset;
        auto* r = right != nullptr ? right + offset : nullptr;

        if (wanted != engine && engineGain <= 0.0f)
        {
            engine = wanted;

            if (engine == 0)
            {
                network.reset();
                network.setControl (currentControl(), false);
            }
            else
                era.reset();
        }

        const auto goal = wanted == engine ? 1.0f : 0.0f;

        if (engine == 0)
            processNetwork (l, r, n);
        else
            processEra (l, r, n);

        if (engineGain != goal || goal < 1.0f)
            for (int t = 0; t < n; ++t)
            {
                engineGain = goal > engineGain ? juce::jmin (goal, engineGain + engineFadeStep) : juce::jmax (goal, engineGain - engineFadeStep);
                const auto g = engineGain * engineGain * (3.0f - 2.0f * engineGain);
                l[t] *= g;

                if (r != nullptr)
                    r[t] *= g;
            }
    }
}

// Second moteur (EraReverb) : mêmes réglages Room, Decay, Pre-delay, Low / High cut, Modulation, Width et macro Size.
void Reverb::processEra (float* left, float* right, int n) noexcept
{
    decaySeconds.skip (n);
    dampingHz.skip (n);
    lowCutHz.skip (n);
    modulation.skip (n);
    diffusion.skip (n);
    early.skip (n);
    shimmer.skip (n);
    freeze.skip (n);
    roomNow = roomGoal;
    lowCutCoeffs = Svf::coeffs (lowCutHz.getCurrentValue(), sampleRate);
    highCutCoeffs = Svf::coeffs (juce::jmin (dampingHz.getCurrentValue(), 0.45f * (float) sampleRate), sampleRate);

    const auto growth = sizeGrowth();
    EraReverb::Settings settings;
    settings.space = (EraReverb::Space) (engine % 4 - 1);
    settings.era = (EraReverb::Era) (engine / 4);
    settings.decaySeconds = decaySeconds.getCurrentValue();
    settings.lowDecay = lowDecayParam->load();
    settings.highDecay = highDecayParam->load();
    settings.size = 0.01f * (roomParam->load() + 20.0f * sizeAmount()) + 0.3f * growth;
    settings.modulation = modulation.getCurrentValue();
    settings.preDelaySeconds = preDelayParam->load() * 0.001f + 0.09f * growth;
    settings.freeze = freezeParam->load() >= 0.5f;

    std::array<float, ReverbNetwork::maxChunk> wetL, wetR;
    era.process (left, right != nullptr ? right : left, wetL.data(), wetR.data(), n, settings);
    const auto w = width.skip (n);
    const auto gain = sizeGain.skip (n);
    const bool cutHighs = dampingHz.getCurrentValue() < 19900.0f;

    for (int t = 0; t < n; ++t)
    {
        auto l = lowCut[0].highPass (wetL[(size_t) t], lowCutCoeffs), r = lowCut[1].highPass (wetR[(size_t) t], lowCutCoeffs);

        if (cutHighs)
        {
            l = highCut[0].lowPass (l, highCutCoeffs);
            r = highCut[1].lowPass (r, highCutCoeffs);
        }

        const auto mid = 0.5f * (l + r) * gain, side = 0.5f * (l - r) * w * gain;
        left[t] = right != nullptr ? mid + side : mid;

        if (right != nullptr)
            right[t] = mid - side;
    }
}

void Reverb::processNetwork (float* left, float* right, int numSamples) noexcept
{
    // Mono : la même entrée des deux côtés.
    const auto* inputRight = right != nullptr ? right : left;

    // Par paquets de 32 échantillons (taux de contrôle) : longueurs, gains et filtres recalculés seulement quand
    // quelque chose glisse ; Diffusion, Early, Shimmer, Freeze et Width avancent d'un pas par paquet.
    for (int offset = 0; offset < numSamples; offset += ReverbNetwork::maxChunk)
    {
        const auto n = juce::jmin (ReverbNetwork::maxChunk, numSamples - offset);

        const auto roomMoving = roomNow != roomGoal;

        if (roomMoving || decaySeconds.isSmoothing() || dampingHz.isSmoothing() || modulation.isSmoothing())
        {
            // Room glisse à vitesse limitée : les lignes changent de longueur d'au plus 10 % du temps qui passe
            // (la plus longue fait 1,9 x Room), soit une hauteur qui bouge d'au plus 10 % pendant le glissé.
            const auto maxStep = maxRoomSpeed * (float) n / (float) sampleRate;
            roomNow += juce::jlimit (-maxStep, maxStep, roomGoal - roomNow);
            decaySeconds.skip (n);
            dampingHz.skip (n);
            modulation.skip (n);
            network.setControl (currentControl());
        }

        if (lowCutHz.isSmoothing())
            lowCutCoeffs = Svf::coeffs (lowCutHz.skip (n), sampleRate);

        std::array<float, ReverbNetwork::maxChunk> wetL, wetR;
        network.processChunk (left + offset, inputRight + offset, wetL.data(), wetR.data(), n, diffusion.skip (n),
                              early.skip (n), shimmer.skip (n), freeze.skip (n));

        // Width : 0 = queue au centre (mono), 100 % = queue décorrélée pleine largeur. Gain de Size en pente sur le paquet.
        const auto w = width.skip (n);
        const auto gainStart = sizeGain.getCurrentValue();
        const auto gainStep = (sizeGain.skip (n) - gainStart) / (float) n;

        for (int t = 0; t < n; ++t)
        {
            const auto outL = lowCut[0].highPass (wetL[(size_t) t], lowCutCoeffs);
            const auto outR = lowCut[1].highPass (wetR[(size_t) t], lowCutCoeffs);
            const auto g = gainStart + gainStep * (float) (t + 1);
            const auto mid = 0.5f * (outL + outR) * g, side = 0.5f * (outL - outR) * w * g;

            if (right != nullptr)
            {
                left[offset + t] = mid + side;
                right[offset + t] = mid - side;
            }
            else
            {
                left[offset + t] = mid;
            }
        }
    }
}
