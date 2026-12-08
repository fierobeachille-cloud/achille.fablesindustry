#include "Modulation.h"
#include "../../ui/fables/FablesTheme.h"

#include "../DspUtils.h"
#include "../ParamFormat.h"

#include <array>

namespace
{
    constexpr double fallbackBpm = 120.0;
    constexpr double vibratoCentreMs = 3.5, vibratoSwingMs = 3.0;  // la ligne ne descend jamais sous 0,5 ms
    constexpr double edgeSeconds = 0.002;                         // bords adoucis (Square, Saw, Random)

    // Vitesse : Free (Hz), puis divisions en noires ; une mesure = -1.
    constexpr std::array<double, 7> beats { 0.0, 0.25, 0.5, 1.0, 2.0, -1.0, -2.0 };
}

const juce::StringArray& Modulation::rateNames()
{
    static const juce::StringArray names { "Free", "1/16", "1/8", "1/4", "1/2", "1 Bar", "2 Bars" };
    return names;
}

float Modulation::wave (int shape, float p, float randomFrom, float randomTo) noexcept
{
    p -= std::floor (p);

    switch (shape)
    {
        case triangle: return p < 0.5f ? 2.0f * p : 2.0f - 2.0f * p;
        case square:   return p < 0.5f ? 1.0f : 0.0f;
        case saw:      return 1.0f - p;
        case random:   return randomFrom + (randomTo - randomFrom) * (0.5f - 0.5f * DspUtils::fastSin2Pi (0.5f * p + 0.25f));
        case sine:
        default:       return 0.5f + 0.5f * DspUtils::fastSin2Pi (p);
    }
}

Modulation::Modulation()
    : EffectModule ("modulation", "Modulation", Fables::modulation)
{
    auto mode = [] (float type, float shape, float sync, float rateHz, float depthPercent, float stereoDegrees, float mix)
    {
        return std::vector<std::pair<juce::String, float>> {
            { "type", type }, { "wave", shape }, { "sync", sync }, { "rate", rateHz }, { "depth", depthPercent },
            { "stereo", stereoDegrees }, { "mix", mix } };
    };

    declareModes ({
        { "Tremolo",  mode ((float) tremolo, (float) sine, 2.0f, 5.0f, 50.0f, 0.0f, 100.0f) },
        { "Pulse",    mode ((float) tremolo, (float) square, 1.0f, 8.0f, 80.0f, 0.0f, 100.0f) },
        { "Vibrato",  mode ((float) vibrato, (float) sine, 0.0f, 5.5f, 35.0f, 0.0f, 100.0f) },
        { "Wobble",   mode ((float) vibrato, (float) triangle, 3.0f, 1.0f, 70.0f, 15.0f, 100.0f) },  // Stereo 30 -> 15 (Q7 : mono)
        { "Auto Pan", mode ((float) autoPan, (float) sine, 4.0f, 0.5f, 80.0f, 0.0f, 100.0f) },
        { "Drift",    mode ((float) autoPan, (float) random, 3.0f, 1.0f, 60.0f, 0.0f, 100.0f) },
    });
    declareModeRows (2);

    // Depth : à gauche rien, au milieu le réglage, à droite deux fois plus.
    declareMacro ("Depth");
    declareMainChoice ("sync", 1, { 1, 2, 3, 4, 5 });
    declareCategory (ModuleCategory::modulation, false);

    declareGroup ("Motion", { "type", "wave", "sync", "rate" });
    declareGroup ("Amount", { "depth", "stereo", "mix" });
}

void Modulation::addModuleParameters (juce::AudioProcessorParameterGroup& group)
{
    addChoice (group, "type", "Type", { "Tremolo", "Vibrato", "Auto Pan" }, tremolo);
    addChoice (group, "wave", "Wave", { "Sine", "Triangle", "Square", "Saw", "Random" }, sine);
    addChoice (group, "sync", "Rate", rateNames(), 2);
    addKnob (group, "rate", "Free rate", ParamFormat::skewed (0.05f, 20.0f, 2.0f), 5.0f, ParamFormat::hz);
    addKnob (group, "depth", "Depth", 50.0f);
    addKnob (group, "stereo", "Stereo", juce::NormalisableRange<float> (0.0f, 180.0f, 0.1f), 0.0f,
             [] (float v) { return juce::String (juce::roundToInt (v)) + juce::String (juce::CharPointer_UTF8 ("\xc2\xb0")); });
}

void Modulation::attachModule (juce::AudioProcessorValueTreeState& apvts)
{
    auto raw = [&] (const char* suffix) { return apvts.getRawParameterValue (paramId (suffix)); };
    typeParam = raw ("type");
    waveParam = raw ("wave");
    syncParam = raw ("sync");
    rateParam = raw ("rate");
    depthParam = raw ("depth");
    stereoParam = raw ("stereo");
}

void Modulation::prepareModule (const juce::dsp::ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;

    for (auto* s : { &depth, &stereo, &rate })
        s->reset (sampleRate, 0.05);

    squareSmooth = (float) (1.0 - std::exp (-1.0 / (edgeSeconds * sampleRate)));
    typeFadeStep = (float) (1.0 / (0.02 * sampleRate));
    waveFadeStep = (float) (1.0 / (0.03 * sampleRate));
    lineSize = juce::nextPowerOfTwo ((int) std::ceil ((vibratoCentreMs + vibratoSwingMs) * 0.001 * sampleRate) + 8);
    lineMask = lineSize - 1;
    line.assign ((size_t) (2 * lineSize), 0.0f);
}

void Modulation::resetModule() noexcept
{
    depth.setCurrentAndTargetValue (depthTarget());
    stereo.setCurrentAndTargetValue (stereoParam->load() / 360.0f);
    rate.setCurrentAndTargetValue (rateParam->load());
    phase = transport.hasPosition && cycleBeats() > 0.0 ? transport.ppq / cycleBeats() : 0.0;
    randomFrom = randomTo = 0.5f;
    shaped[0] = shaped[1] = 1.0f;
    currentType = previousType = juce::jlimit (0, (int) autoPan, (int) typeParam->load());
    currentWave = previousWave = juce::jlimit (0, (int) random, (int) waveParam->load());
    waveFade = 1.0f;
    typeFade = 1.0f;
    std::fill (line.begin(), line.end(), 0.0f);
    writePos = 0;
}

double Modulation::cycleBeats() const noexcept
{
    const auto index = juce::jlimit (0, (int) beats.size() - 1, (int) syncParam->load());
    const auto b = beats[(size_t) index];

    if (b >= 0.0)
        return b;

    const auto bar = juce::jlimit (1, 32, transport.timeSigNumerator) * 4.0 / juce::jlimit (1, 32, transport.timeSigDenominator);
    return -b * bar;
}

float Modulation::depthTarget() const noexcept
{
    return juce::jlimit (0.0f, 1.0f, depthParam->load() * 0.01f * 2.0f * getMacro());
}

float Modulation::readLine (int channel, float delaySamples) const noexcept
{
    const auto* data = line.data() + channel * lineSize;
    auto readPos = (float) writePos - delaySamples;

    if (readPos < 0.0f)
        readPos += (float) lineSize;

    const auto index = (int) readPos;
    const auto frac = readPos - (float) index;
    const auto x0 = data[(index - 1) & lineMask];
    const auto x1 = data[index & lineMask];
    const auto x2 = data[(index + 1) & lineMask];
    const auto x3 = data[(index + 2) & lineMask];
    const auto c1 = 0.5f * (x2 - x0);
    const auto c2 = x0 - 2.5f * x1 + 2.0f * x2 - 0.5f * x3;
    const auto c3 = 0.5f * (x3 - x0) + 1.5f * (x1 - x2);
    return ((c3 * frac + c2) * frac + c1) * frac + x1;
}

void Modulation::processWet (juce::dsp::AudioBlock<float> block) noexcept
{
    const auto numChannels = juce::jmin ((int) block.getNumChannels(), 2);
    const auto numSamples = (int) block.getNumSamples();

    depth.setTargetValue (depthTarget());
    stereo.setTargetValue (stereoParam->load() / 360.0f);
    rate.setTargetValue (rateParam->load());

    const auto type = juce::jlimit (0, (int) autoPan, (int) typeParam->load());

    if (type != currentType)
    {
        previousType = currentType;
        currentType = type;
        typeFade = 0.0f;
    }
    const auto shape = juce::jlimit (0, (int) random, (int) waveParam->load());

    // Changer de forme (preset) : fondu de 30 ms entre l'ancienne et la nouvelle. Sinon, en Vibrato, le retard sautait
    // en 2 ms : un petit coup de hauteur audible (trouvé par Q7).
    if (shape != currentWave)
    {
        previousWave = currentWave;
        currentWave = shape;
        waveFade = 0.0f;
    }
    const auto cycle = cycleBeats();

    // Horloge : la position de l'hôte quand il joue (vitesse calée), sinon la nôtre au dernier tempo connu.
    if (transport.bpm > 1.0)
        lastBpm = juce::jlimit (20.0, 400.0, transport.bpm);

    if (cycle > 0.0 && transport.isPlaying && transport.hasPosition)
    {
        const auto hostPhase = transport.ppq / cycle;

        // Nouveau cycle franchi par l'hôte : on tire la valeur Random suivante (même règle que l'horloge interne).
        if (std::floor (hostPhase) != std::floor (phase))
        {
            randomFrom = randomTo;
            randomTo = randomSource.nextFloat();
        }

        phase = hostPhase;
    }

    const auto centre = (float) (vibratoCentreMs * 0.001 * sampleRate);
    const auto swing = (float) (vibratoSwingMs * 0.001 * sampleRate);

    for (int i = 0; i < numSamples; ++i)
    {
        const auto d = depth.getNextValue();
        const auto spread = stereo.getNextValue();
        const auto hz = rate.getNextValue();

        for (int c = 0; c < numChannels; ++c)
        {
            const auto p = (float) (phase - std::floor (phase)) + (c == 1 ? spread : 0.0f);
            auto lfo = wave (currentWave, p, randomFrom, randomTo);

            if (waveFade < 1.0f)
                lfo = wave (previousWave, p, randomFrom, randomTo) + waveFade * (lfo - wave (previousWave, p, randomFrom, randomTo));

            shaped[c] += squareSmooth * (lfo - shaped[c]);  // bords adoucis : jamais de clic
        }

        // La ligne du vibrato est toujours remplie : passer au Vibrato ne lit jamais un vieux contenu.
        float in[2] {}, out[2] {};

        for (int c = 0; c < numChannels; ++c)
        {
            in[c] = block.getChannelPointer ((size_t) c)[i];
            line[(size_t) (c * lineSize + writePos)] = in[c];
        }

        auto render = [&] (int t, float* result)
        {
            for (int c = 0; c < numChannels; ++c)
            {
                switch (t)
                {
                    case vibrato:
                        result[c] = readLine (c, centre + swing * d * (2.0f * shaped[c] - 1.0f));
                        break;

                    case autoPan:
                    {
                        // Loi linéaire à somme constante : L x (1 - x) + R x (1 + x), x de -Depth à +Depth.
                        const auto x = numChannels == 2 ? d * (2.0f * shaped[0] - 1.0f) : 0.0f;
                        result[c] = in[c] * (c == 0 ? 1.0f - x : 1.0f + x);
                        break;
                    }

                    case tremolo:
                    default:
                        result[c] = in[c] * (1.0f - d * (1.0f - shaped[c]));
                        break;
                }
            }
        };

        render (currentType, out);

        if (typeFade < 1.0f)
        {
            float before[2] {};
            render (previousType, before);

            for (int c = 0; c < numChannels; ++c)
                out[c] = before[c] + typeFade * (out[c] - before[c]);

            typeFade = juce::jmin (1.0f, typeFade + typeFadeStep);
        }

        for (int c = 0; c < numChannels; ++c)
            block.getChannelPointer ((size_t) c)[i] = out[c];

        writePos = (writePos + 1) & lineMask;

        waveFade = juce::jmin (1.0f, waveFade + waveFadeStep);

        // Avance de l'horloge : tempo (vitesse calée) ou Hz (Free).
        const auto previous = phase;
        phase += cycle > 0.0 ? lastBpm / 60.0 / sampleRate / cycle : (double) hz / sampleRate;

        if (std::floor (phase) != std::floor (previous))
        {
            randomFrom = randomTo;
            randomTo = randomSource.nextFloat();
        }

        if (phase > 1.0e6)
            phase -= std::floor (phase);
    }
}
