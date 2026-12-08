#include "LoFi.h"
#include "../../ui/fables/FablesTheme.h"

#include "../DspUtils.h"
#include "../ParamFormat.h"

namespace
{
    constexpr double maxWowMs = 4.0, maxFlutterMs = 0.25, centreMs = 5.0;  // la ligne ne descend jamais sous 0,75 ms
    constexpr float wowHz = 0.5f, flutterHz = 7.0f;
    constexpr float maxHissDb = -30.0f;         // Noise 100 % : souffle à -30 dB sous le niveau du signal
    constexpr float cracklesPerSecond = 12.0f;  // Crackle 100 %
    constexpr float dropoutsPerSecond = 1.2f;   // Dropouts 100 %
}

LoFi::LoFi()
    : EffectModule ("lofi", "Lo-Fi", Fables::lofi)
{
    auto mode = [] (float wowValue, float flutterValue, float ageValue, float driveValue, float noiseValue, float crackleValue,
                    float dropoutValue, float mix)
    {
        return std::vector<std::pair<juce::String, float>> {
            { "wow", wowValue }, { "flutter", flutterValue }, { "age", ageValue }, { "drive", driveValue },
            { "noise", noiseValue }, { "crackle", crackleValue }, { "dropout", dropoutValue }, { "mix", mix } };
    };

    declareModes ({
        { "Dusty",       mode (5.0f, 5.0f, 25.0f, 5.0f, 10.0f, 25.0f, 0.0f, 100.0f) },
        { "Vinyl",       mode (15.0f, 5.0f, 40.0f, 10.0f, 20.0f, 55.0f, 0.0f, 100.0f) },
        { "Cassette",    mode (30.0f, 25.0f, 55.0f, 25.0f, 35.0f, 0.0f, 15.0f, 100.0f) },
        { "Radio",       mode (5.0f, 10.0f, 85.0f, 30.0f, 30.0f, 5.0f, 5.0f, 100.0f) },
        { "Broken Tape", mode (70.0f, 50.0f, 70.0f, 40.0f, 40.0f, 10.0f, 60.0f, 100.0f) },
    });

    // Wear : toutes les usures ensemble (à gauche : presque neuf, à droite : deux fois plus abîmé).
    declareMacro ("Wear");
    declareCategory (ModuleCategory::color, false);

    declareGroup ("Motion", { "wow", "flutter", "dropout" });
    declareGroup ("Surface", { "noise", "crackle", "age", "drive", "mix" });
}

void LoFi::addModuleParameters (juce::AudioProcessorParameterGroup& group)
{
    addKnob (group, "wow", "Wow", 15.0f);
    addKnob (group, "flutter", "Flutter", 5.0f);
    addKnob (group, "age", "Age", 40.0f);
    addKnob (group, "drive", "Drive", 10.0f);
    addKnob (group, "noise", "Noise", 20.0f);
    addKnob (group, "crackle", "Crackle", 30.0f);
    addKnob (group, "dropout", "Dropouts", 0.0f);
}

void LoFi::attachModule (juce::AudioProcessorValueTreeState& apvts)
{
    auto raw = [&] (const char* suffix) { return apvts.getRawParameterValue (paramId (suffix)); };
    wowParam = raw ("wow");
    flutterParam = raw ("flutter");
    ageParam = raw ("age");
    driveParam = raw ("drive");
    noiseParam = raw ("noise");
    crackleParam = raw ("crackle");
    dropoutParam = raw ("dropout");
}

void LoFi::prepareModule (const juce::dsp::ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;

    for (auto* s : { &wow, &flutter, &age, &drive, &noise, &crackle, &dropout })
        s->reset (sampleRate, 0.05);

    attackCoeff = (float) (1.0 - std::exp (-1.0 / (0.01 * sampleRate)));
    releaseCoeff = (float) (1.0 - std::exp (-1.0 / (0.25 * sampleRate)));
    crackleDecay = (float) std::exp (-1.0 / (0.0006 * sampleRate));  // un craquement dure ~ 1 ms
    dropCoeff = (float) (1.0 - std::exp (-1.0 / (0.012 * sampleRate)));  // bords des trous : 12 ms
    hissCoeffs = Svf::coeffs (6000.0f, sampleRate, 0.5f);

    lineSize = juce::nextPowerOfTwo ((int) std::ceil ((centreMs + maxWowMs + maxFlutterMs) * 0.001 * sampleRate) + 8);
    lineMask = lineSize - 1;
    line.assign ((size_t) (2 * lineSize), 0.0f);
}

void LoFi::resetModule() noexcept
{
    wow.setCurrentAndTargetValue (wear (wowParam->load()));
    flutter.setCurrentAndTargetValue (wear (flutterParam->load()));
    age.setCurrentAndTargetValue (wear (ageParam->load()));
    drive.setCurrentAndTargetValue (wear (driveParam->load()));
    noise.setCurrentAndTargetValue (wear (noiseParam->load()));
    crackle.setCurrentAndTargetValue (wear (crackleParam->load()));
    dropout.setCurrentAndTargetValue (wear (dropoutParam->load()));

    std::fill (line.begin(), line.end(), 0.0f);
    writePos = 0;
    wowPhase = flutterPhase = 0.0f;
    wowDrift = wowDriftTarget = 0.0f;
    envelope = 0.0f;
    crackleLevel = 0.0f;
    dropGain = dropTarget = 1.0f;
    dropRemaining = 0;

    for (auto* filters : { &lowPass, &highPass, &hissFilter })
        for (auto& f : *filters)
            f.reset();

    lowCoeffs = Svf::coeffs (20000.0f, sampleRate);
    highCoeffs = Svf::coeffs (20.0f, sampleRate);
}

float LoFi::wear (float percent) const noexcept
{
    return juce::jlimit (0.0f, 1.0f, percent * 0.01f * 2.0f * getMacro());
}

float LoFi::readLine (int channel, float delaySamples) const noexcept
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

void LoFi::processWet (juce::dsp::AudioBlock<float> block) noexcept
{
    const auto numChannels = juce::jmin ((int) block.getNumChannels(), 2);
    const auto numSamples = (int) block.getNumSamples();

    wow.setTargetValue (wear (wowParam->load()));
    flutter.setTargetValue (wear (flutterParam->load()));
    age.setTargetValue (wear (ageParam->load()));
    drive.setTargetValue (wear (driveParam->load()));
    noise.setTargetValue (wear (noiseParam->load()));
    crackle.setTargetValue (wear (crackleParam->load()));
    dropout.setTargetValue (wear (dropoutParam->load()));

    const auto msToSamples = 0.001f * (float) sampleRate;
    const auto centre = (float) centreMs * msToSamples;
    const auto hissGain = juce::Decibels::decibelsToGain (maxHissDb) * 3.0f;  // le bruit blanc filtré perd ~10 dB

    for (int i = 0; i < numSamples; ++i)
    {
        const auto wo = wow.getNextValue();
        const auto fl = flutter.getNextValue();
        const auto ag = age.getNextValue();
        const auto dr = drive.getNextValue();
        const auto no = noise.getNextValue();
        const auto cr = crackle.getNextValue();
        const auto dp = dropout.getNextValue();

        // Age : passe-bas de 20 kHz à 2,5 kHz, passe-haut de 20 à 350 Hz (taux de contrôle).
        if (i % controlInterval == 0)
        {
            lowCoeffs = Svf::coeffs (20000.0f * std::pow (2500.0f / 20000.0f, ag), sampleRate);
            highCoeffs = Svf::coeffs (20.0f * std::pow (350.0f / 20.0f, ag), sampleRate);

            // Wow irrégulier : une dérive lente tirée au hasard s'ajoute au sinus (la bande ne tourne jamais rond).
            if (random.nextFloat() < 0.01f)
                wowDriftTarget = random.nextFloat() * 2.0f - 1.0f;
        }

        wowDrift += 0.0002f * (wowDriftTarget - wowDrift);

        // Niveau de l'entrée (souffle et craquements le suivent).
        float level = 0.0f;

        for (int c = 0; c < numChannels; ++c)
            level = juce::jmax (level, std::abs (block.getChannelPointer ((size_t) c)[i]));

        envelope += (level > envelope ? attackCoeff : releaseCoeff) * (level - envelope);

        // Craquement : déclenché au hasard, taille au hasard, décroît en ~1 ms.
        if (random.nextFloat() < cr * cracklesPerSecond / (float) sampleRate)
            crackleLevel = (random.nextFloat() < 0.5f ? -1.0f : 1.0f) * (0.2f + 0.8f * random.nextFloat() * random.nextFloat());

        crackleLevel *= crackleDecay;

        // Trou de niveau : déclenché au hasard, 30 à 250 ms, profondeur au hasard ; bords lissés.
        if (dropRemaining > 0)
        {
            if (--dropRemaining == 0)
                dropTarget = 1.0f;
        }
        else if (random.nextFloat() < dp * dropoutsPerSecond / (float) sampleRate)
        {
            dropRemaining = (int) ((0.03f + 0.22f * random.nextFloat()) * (float) sampleRate);
            dropTarget = 1.0f - (0.5f + 0.5f * random.nextFloat()) * juce::jmin (1.0f, 0.3f + dp);
        }

        dropGain += dropCoeff * (dropTarget - dropGain);

        const auto modulation = (float) maxWowMs * msToSamples * wo * (0.7f * DspUtils::fastSin2Pi (wowPhase) + 0.3f * wowDrift)
                              + (float) maxFlutterMs * msToSamples * fl * DspUtils::fastSin2Pi (flutterPhase);
        const auto driveGain = 1.0f + 3.0f * dr;

        for (int c = 0; c < numChannels; ++c)
        {
            auto& sample = block.getChannelPointer ((size_t) c)[i];
            line[(size_t) (c * lineSize + writePos)] = sample;

            auto y = readLine (c, centre + modulation);
            y = DspUtils::softClip (y * driveGain) / driveGain;  // saturation de bande légère, niveau gardé
            y = highPass[(size_t) c].highPass (lowPass[(size_t) c].lowPass (y, lowCoeffs), highCoeffs);

            const auto hiss = hissFilter[(size_t) c].lowPass (random.nextFloat() * 2.0f - 1.0f, hissCoeffs) * hissGain * no;
            sample = (y + (hiss + crackleLevel * cr * 0.5f) * envelope) * dropGain;
        }

        DspUtils::advancePhase (wowPhase, wowHz / (float) sampleRate);
        DspUtils::advancePhase (flutterPhase, flutterHz / (float) sampleRate);
        writePos = (writePos + 1) & lineMask;
    }
}
