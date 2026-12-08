#include "Granular.h"
#include "../../ui/fables/FablesTheme.h"

#include "../DspUtils.h"
#include "../ParamFormat.h"

namespace
{
    constexpr double maxPositionSeconds = 2.0, maxSpraySeconds = 1.0;
}

Granular::Granular()
    : EffectModule ("granular", "Granular", Fables::granular)
{
    auto mode = [] (float size, float density, float position, float spray, float pitch, float pitchSpray, float octave,
                    float reverse, float width, float mix)
    {
        return std::vector<std::pair<juce::String, float>> {
            { "size", size }, { "density", density }, { "position", position }, { "spray", spray }, { "pitch", pitch },
            { "pitchspray", pitchSpray }, { "octave", octave }, { "reverse", reverse }, { "width", width }, { "mix", mix } };
    };

    // Les modes ne touchent pas à Freeze : on change de texture sans lâcher un instant figé.
    declareModes ({
        { "Cloud",   mode (120.0f, 18.0f, 150.0f, 300.0f, 0.0f, 0.1f, 0.0f, 0.0f, 80.0f, 60.0f) },
        { "Shimmer", mode (90.0f, 24.0f, 100.0f, 200.0f, 12.0f, 0.05f, 25.0f, 0.0f, 90.0f, 45.0f) },
        { "Texture", mode (250.0f, 8.0f, 300.0f, 500.0f, 0.0f, 0.3f, 0.0f, 10.0f, 70.0f, 60.0f) },
        { "Glitch",  mode (35.0f, 12.0f, 80.0f, 600.0f, 0.0f, 0.0f, 10.0f, 40.0f, 100.0f, 60.0f) },
        { "Dust",    mode (15.0f, 45.0f, 50.0f, 150.0f, 0.0f, 0.5f, 0.0f, 20.0f, 100.0f, 40.0f) },
    });
    declareModeRows (1);

    // Chaos : plus de dispersion, de hauteurs au hasard et de grains à l'envers (à gauche : grains sages).
    declareMacro ("Chaos");
    declareCategory (ModuleCategory::creative, false);

    declareGroup ("Grains", { "size", "density", "position", "spray", "freeze" });
    declareGroup ("Color", { "pitch", "pitchspray", "octave", "reverse", "width", "mix" });
}

void Granular::addModuleParameters (juce::AudioProcessorParameterGroup& group)
{
    addKnob (group, "size", "Size", ParamFormat::skewed (10.0f, 500.0f, 80.0f), 120.0f, ParamFormat::ms);
    addKnob (group, "density", "Density", ParamFormat::skewed (1.0f, 60.0f, 12.0f), 18.0f,
             [] (float v) { return juce::String (v, 1) + " /s"; });
    addKnob (group, "position", "Position", ParamFormat::skewed (0.0f, (float) maxPositionSeconds * 1000.0f, 300.0f), 150.0f, ParamFormat::ms);
    addKnob (group, "spray", "Spray", ParamFormat::skewed (0.0f, (float) maxSpraySeconds * 1000.0f, 250.0f), 300.0f, ParamFormat::ms);
    addKnob (group, "pitch", "Pitch", juce::NormalisableRange<float> (-12.0f, 12.0f, 1.0f), 0.0f,
             [] (float v) { const auto n = juce::roundToInt (v); return (n > 0 ? "+" : "") + juce::String (n) + " st"; });
    addKnob (group, "pitchspray", "Pitch spray", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.1f,
             [] (float v) { return juce::String (v, 2) + " st"; });
    addKnob (group, "octave", "Octaves", 0.0f);
    addKnob (group, "reverse", "Reverse", 0.0f);
    addKnob (group, "width", "Width", 80.0f);
    addChoice (group, "freeze", "Freeze", { "Off", "Hold" }, 0);
}

void Granular::attachModule (juce::AudioProcessorValueTreeState& apvts)
{
    auto raw = [&] (const char* suffix) { return apvts.getRawParameterValue (paramId (suffix)); };
    sizeParam = raw ("size");
    densityParam = raw ("density");
    positionParam = raw ("position");
    sprayParam = raw ("spray");
    pitchParam = raw ("pitch");
    pitchSprayParam = raw ("pitchspray");
    octaveParam = raw ("octave");
    reverseParam = raw ("reverse");
    widthParam = raw ("width");
    freezeParam = raw ("freeze");
}

void Granular::prepareModule (const juce::dsp::ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;
    capture.prepare ((int) spec.numChannels, (int) std::ceil (captureSeconds * sampleRate));
    freezeAmount.reset (sampleRate, 0.05);
    normGain.reset (sampleRate, 0.1);
}

void Granular::resetModule() noexcept
{
    capture.reset();

    for (auto& g : grains)
        g = {};

    untilNextGrain = 0.0;
    freezeAmount.setCurrentAndTargetValue (freezeParam->load() >= 0.5f ? 1.0f : 0.0f);
    normGain.setCurrentAndTargetValue (1.0f);
}

void Granular::startGrain (float chaos) noexcept
{
    const auto slot = std::find_if (grains.begin(), grains.end(), [] (const Grain& g) { return ! g.active; });

    if (slot == grains.end())
        return;  // 32 grains déjà en vol : on saute celui-ci

    auto& g = *slot;
    const auto length = juce::jmax (16.0, (double) sizeParam->load() * 0.001 * sampleRate);

    // Chaos (-1..1) : au-dessus du milieu, plus de dispersion, de hauteurs au hasard, d'octaves et de grains à l'envers ;
    // en dessous, dispersion et hasard de hauteur réduits jusqu'à zéro.
    const auto wild = juce::jmax (0.0f, chaos), tame = juce::jmax (0.0f, -chaos);

    // Hauteur : réglage + hasard (Pitch spray) + parfois une octave au-dessus ou au-dessous.
    auto semitones = std::round (pitchParam->load())
                   + (random.nextFloat() * 2.0f - 1.0f) * pitchSprayParam->load() * (1.0f + 4.0f * wild) * (1.0f - tame);

    if (random.nextFloat() < octaveParam->load() * 0.01f * (1.0f + wild))
        semitones += random.nextBool() ? 12.0f : -12.0f;

    const auto speed = std::exp2 ((double) semitones / 12.0);
    const auto backwards = random.nextFloat() < juce::jmin (1.0f, reverseParam->load() * 0.01f + 0.4f * wild);

    // Départ : Position + dispersion (Spray), sans jamais lire le futur ni sortir du tampon.
    const auto spray = (double) sprayParam->load() * 0.001 * sampleRate * (1.0 + 2.0 * (double) wild) * (1.0 - (double) tame);
    auto start = (double) positionParam->load() * 0.001 * sampleRate + random.nextDouble() * spray;
    const auto travel = backwards ? 0.0 : juce::jmax (0.0, (speed - 1.0) * length);  // en avant plus vite : se rapproche
    const auto farthest = (double) capture.capacity() - (backwards ? (1.0 + speed) * length : 0.0) - 8.0;
    start = juce::jlimit (CaptureBuffer::minimumHermiteDelay + travel, juce::jmax (CaptureBuffer::minimumHermiteDelay + travel, farthest), start + travel);

    g.active = true;
    g.delay = start;
    g.delayStep = backwards ? 1.0 + speed : 1.0 - speed;
    g.length = (int) length;
    g.age = 0;

    // Place dans l'image : au hasard dans ± Width, à puissance constante.
    const auto pan = 0.5f + 0.5f * (random.nextFloat() * 2.0f - 1.0f) * widthParam->load() * 0.01f;
    g.gainL = std::sqrt (1.0f - pan);
    g.gainR = std::sqrt (pan);
}

void Granular::processWet (juce::dsp::AudioBlock<float> block) noexcept
{
    const auto numChannels = juce::jmin ((int) block.getNumChannels(), capture.getNumChannels());
    const auto numSamples = (int) block.getNumSamples();
    const auto chaos = juce::jlimit (-1.0f, 1.0f, 2.0f * (getMacro() - 0.5f));  // macro Chaos, 0 au milieu

    freezeAmount.setTargetValue (freezeParam->load() >= 0.5f ? 1.0f : 0.0f);

    // Normalisation : nombre moyen de grains qui se chevauchent (Density x Size), en puissance.
    const auto density = (double) densityParam->load();
    // Grains rares (Glitch) : le niveau moyen baisse ; on remonte jusqu'à 3 dB (chevauchement compté à 0,5 au moins).
    const auto overlap = juce::jmax (0.5, density * (double) sizeParam->load() * 0.001);
    normGain.setTargetValue ((float) (1.0 / std::sqrt (overlap)) * 1.4f);

    for (int i = 0; i < numSamples; ++i)
    {
        // Freeze : on n'écrit plus (fondu de 50 ms : on mêle l'entrée à ce qui était déjà là), le présent s'arrête et
        // les grains tournent sur l'instant figé.
        const auto f = freezeAmount.getNextValue();
        const auto frozen = f >= 1.0f;

        if (! frozen)
            for (int c = 0; c < numChannels; ++c)
            {
                const auto in = block.getChannelPointer ((size_t) c)[i];
                capture.write (c, f <= 0.0f ? in : (1.0f - f) * in + f * capture.read (c, 0));
            }

        // Nouveau grain : intervalles au hasard autour de 1 / Density (± 50 %, plus avec Chaos).
        untilNextGrain -= 1.0;

        if (untilNextGrain <= 0.0)
        {
            startGrain (chaos);
            const auto jitter = 0.5 + 0.5 * (double) juce::jmax (0.0f, chaos);
            untilNextGrain += sampleRate / density * (1.0 + jitter * (random.nextDouble() * 2.0 - 1.0));
        }

        float outL = 0.0f, outR = 0.0f;

        for (auto& g : grains)
        {
            if (! g.active)
                continue;

            // Fenêtre de Hann sur la durée du grain.
            const auto x = (float) g.age / (float) g.length;
            const auto window = 0.5f - 0.5f * DspUtils::fastSin2Pi (x + 0.25f);  // Hann (cos par le sinus rapide)
            const auto delay = juce::jmax (CaptureBuffer::minimumHermiteDelay, g.delay);
            const auto l = capture.readHermite (0, delay);
            const auto r = numChannels > 1 ? capture.readHermite (1, delay) : l;
            const auto mono = 0.5f * (l + r);

            outL += window * g.gainL * mono;
            outR += window * g.gainR * mono;

            // Figé, le présent n'avance plus : la lecture avance seule (pas de + 1 du temps qui passe).
            g.delay += g.delayStep - (frozen ? 1.0 : 0.0);

            if (++g.age >= g.length)
                g.active = false;
        }

        const auto norm = normGain.getNextValue();

        if (numChannels > 1)
        {
            block.getChannelPointer (0)[i] = outL * norm;
            block.getChannelPointer (1)[i] = outR * norm;
        }
        else
        {
            block.getChannelPointer (0)[i] = 0.5f * (outL + outR) * norm;
        }

        if (! frozen)
            capture.advance();
    }
}
