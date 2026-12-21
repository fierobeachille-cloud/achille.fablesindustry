#include "StereoWidth.h"
#include "../../ui/fables/FablesTheme.h"

#include "../ParamFormat.h"

namespace
{
    constexpr double spreadDelaySeconds = 0.009;  // décalage du side synthétique (Spread)
    constexpr float spreadHighPassHz = 200.0f;    // Spread n'élargit pas les graves
    constexpr float maxSpreadGain = 0.7f;         // Spread 100 % : side synthétique à 0,7 x le mid

    juce::String bassMonoText (float hz)
    {
        return hz < StereoWidth::monoOffBelowHz ? juce::String ("Off") : "< " + ParamFormat::hz (hz);
    }
}

StereoWidth::StereoWidth()
    : EffectModule ("stereo", "Stereo Width", Fables::stereo)
{
    auto mode = [] (float width, float spreadPercent, float highWidth, float split, float bassMono)
    {
        return std::vector<std::pair<juce::String, float>> {
            { "width", width }, { "spread", spreadPercent }, { "highwidth", highWidth }, { "split", split },
            { "bassmono", bassMono }, { "mix", 100.0f } };
    };

    // Les modes ne touchent pas à Balance.
    declareModes ({
        { "Natural",   mode (100.0f, 0.0f, 100.0f, 2500.0f, 0.0f) },
        { "Wide",      mode (140.0f, 20.0f, 120.0f, 2500.0f, 120.0f) },
        { "Huge",      mode (180.0f, 45.0f, 140.0f, 2500.0f, 150.0f) },
        { "Focus",     mode (60.0f, 0.0f, 80.0f, 2500.0f, 200.0f) },
        { "Mono Bass", mode (100.0f, 0.0f, 100.0f, 2500.0f, 160.0f) },
        { "Air",       mode (100.0f, 15.0f, 180.0f, 3500.0f, 100.0f) },
    });
    declareModeRows (2);

    // Width : tout à gauche = mono, au milieu = tel quel, tout à droite = deux fois plus large.
    declareMacro ("Width");
    declareCategory (ModuleCategory::space, false);

    declareGroup ("Width", { "width", "spread", "highwidth", "split" });
    declareGroup ("Center", { "bassmono", "balance", "level", "mix" });
}

void StereoWidth::addModuleParameters (juce::AudioProcessorParameterGroup& group)
{
    auto percent = [] (float value) { return juce::String (juce::roundToInt (value)) + "%"; };
    addKnob (group, "width", "Stereo", juce::NormalisableRange<float> (0.0f, maxWidthPercent, 0.1f), 100.0f, percent);
    addKnob (group, "spread", "Spread", 0.0f);
    addKnob (group, "highwidth", "High width", juce::NormalisableRange<float> (0.0f, maxWidthPercent, 0.1f), 100.0f, percent);
    addKnob (group, "split", "Split", ParamFormat::skewed (500.0f, 8000.0f, 2500.0f), 2500.0f, ParamFormat::hz);
    addKnob (group, "bassmono", "Bass mono", ParamFormat::skewed (0.0f, 400.0f, 120.0f), 0.0f, bassMonoText);
    addKnob (group, "balance", "Balance", juce::NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f, ParamFormat::signedPercent);
    addChoice (group, "level", "Level", { "Off", "Match" }, 0);
}

void StereoWidth::attachModule (juce::AudioProcessorValueTreeState& apvts)
{
    auto raw = [&] (const char* suffix) { return apvts.getRawParameterValue (paramId (suffix)); };
    widthParam = raw ("width");
    spreadParam = raw ("spread");
    highWidthParam = raw ("highwidth");
    splitParam = raw ("split");
    bassMonoParam = raw ("bassmono");
    balanceParam = raw ("balance");
    levelParam = raw ("level");
}

void StereoWidth::prepareModule (const juce::dsp::ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;

    for (auto* s : { &sideGain, &highGain, &spread, &monoAmount, &balance })
        s->reset (sampleRate, 0.05);

    splitHz.reset (sampleRate, 0.05);
    monoHz.reset (sampleRate, 0.05);
    powerTau = (float) (0.4 * sampleRate);
    levelGain.reset (sampleRate, 0.2);

    spreadDelay = juce::jmax (1, (int) std::round (spreadDelaySeconds * sampleRate));
    spreadLine.assign ((size_t) juce::nextPowerOfTwo (spreadDelay + 2), 0.0f);
    spreadMask = (int) spreadLine.size() - 1;
    spreadCoeffs = Svf::coeffs (spreadHighPassHz, sampleRate);
}

float StereoWidth::sideGainTarget() const noexcept
{
    return juce::jlimit (0.0f, maxWidthPercent * 0.01f, widthParam->load() * 0.01f * macroFactor());
}

float StereoWidth::highGainTarget() const noexcept
{
    // Largeur des aigus, relative à Width (100 % = comme le reste).
    return highWidthParam->load() * 0.01f;
}

float StereoWidth::spreadTarget() const noexcept
{
    return juce::jlimit (0.0f, 1.0f, spreadParam->load() * 0.01f * macroFactor()) * maxSpreadGain;
}

void StereoWidth::resetModule() noexcept
{
    sideGain.setCurrentAndTargetValue (sideGainTarget());
    highGain.setCurrentAndTargetValue (highGainTarget());
    spread.setCurrentAndTargetValue (spreadTarget());
    monoAmount.setCurrentAndTargetValue (bassMonoParam->load() >= monoOffBelowHz ? 1.0f : 0.0f);
    balance.setCurrentAndTargetValue (balanceParam->load() * 0.01f);
    splitHz.setCurrentAndTargetValue (splitParam->load());
    monoHz.setCurrentAndTargetValue (juce::jmax (monoOffBelowHz, bassMonoParam->load()));
    splitCoeffs = Svf::coeffs (splitHz.getCurrentValue(), sampleRate);
    monoCoeffs = Svf::coeffs (monoHz.getCurrentValue(), sampleRate);

    for (auto* f : { &highShelf, &spreadHighPass, &monoHighPass[0], &monoHighPass[1] })
        f->reset();

    std::fill (spreadLine.begin(), spreadLine.end(), 0.0f);
    spreadPos = 0;
    inPower = outPower = 0.0f;
    levelGain.setCurrentAndTargetValue (1.0f);
}

void StereoWidth::processWet (juce::dsp::AudioBlock<float> block) noexcept
{
    // Une source sur un seul canal n'a pas d'image stéréo : rien à faire.
    if (block.getNumChannels() < 2)
        return;

    const bool match = levelParam->load() >= 0.5f;

    if (! match && ! levelGain.isSmoothing() && levelGain.getCurrentValue() == 1.0f)
    {
        processWidth (block);
        return;
    }

    const auto numSamples = (int) block.getNumSamples();

    if (numSamples == 0)
        return;

    auto* left = block.getChannelPointer (0);
    auto* right = block.getChannelPointer (1);

    auto power = [=]
    {
        float sum = 0.0f;

        for (int i = 0; i < numSamples; ++i)
            sum += left[i] * left[i] + right[i] * right[i];

        return sum / (float) numSamples;
    };

    const auto blockIn = power();
    processWidth (block);
    const auto blockOut = power();
    const auto k = std::exp (-(float) numSamples / powerTau);
    inPower = k * inPower + (1.0f - k) * blockIn;
    outPower = k * outPower + (1.0f - k) * blockOut;

    // Silence : le gain se fige.
    if (! match)
        levelGain.setTargetValue (1.0f);
    else if (inPower > 1.0e-9f && outPower > 1.0e-9f)
        levelGain.setTargetValue (juce::jlimit (0.5f, 2.0f, std::sqrt (inPower / outPower)));

    for (int i = 0; i < numSamples; ++i)
    {
        const auto g = levelGain.getNextValue();
        left[i] *= g;
        right[i] *= g;
    }
}

void StereoWidth::processWidth (juce::dsp::AudioBlock<float> block) noexcept
{
    const auto numSamples = (int) block.getNumSamples();
    auto* left = block.getChannelPointer (0);
    auto* right = block.getChannelPointer (1);

    sideGain.setTargetValue (sideGainTarget());
    highGain.setTargetValue (highGainTarget());
    spread.setTargetValue (spreadTarget());
    monoAmount.setTargetValue (bassMonoParam->load() >= monoOffBelowHz ? 1.0f : 0.0f);
    balance.setTargetValue (balanceParam->load() * 0.01f);
    splitHz.setTargetValue (splitParam->load());
    monoHz.setTargetValue (juce::jmax (monoOffBelowHz, bassMonoParam->load()));

    for (int i = 0; i < numSamples; ++i)
    {
        if (i % controlInterval == 0)
        {
            if (splitHz.isSmoothing())
                splitCoeffs = Svf::coeffs (splitHz.skip (controlInterval), sampleRate);

            if (monoHz.isSmoothing())
                monoCoeffs = Svf::coeffs (monoHz.skip (controlInterval), sampleRate);
        }

        const auto mid = 0.5f * (left[i] + right[i]);
        auto side = 0.5f * (left[i] - right[i]);

        // Aigus : le side au-dessus de Split reçoit High width en plus (étagère douce, transparente à 100 %).
        const auto h = highGain.getNextValue();
        side += (h - 1.0f) * highShelf.highPass (side, splitCoeffs);
        side *= sideGain.getNextValue();

        // Spread : side synthétique = mid retardé de 9 ms, sans les graves (s'annule dans la somme mono).
        spreadPos = (spreadPos + 1) & spreadMask;
        spreadLine[(size_t) spreadPos] = mid;
        const auto delayedMid = spreadLine[(size_t) ((spreadPos - spreadDelay) & spreadMask)];
        side += spread.getNextValue() * spreadHighPass.highPass (delayedMid, spreadCoeffs);

        // Bass mono : le side perd tout ce qui est sous la fréquence (24 dB / octave). Les filtres tournent toujours :
        // rallumer Bass mono ne fait pas de saut.
        const auto highSide = monoHighPass[1].highPass (monoHighPass[0].highPass (side, monoCoeffs), monoCoeffs);
        side += monoAmount.getNextValue() * (highSide - side);

        // Balance : baisse le côté opposé (-100 % = tout à gauche).
        const auto b = balance.getNextValue();
        left[i] = (mid + side) * juce::jmin (1.0f, 1.0f - b);
        right[i] = (mid - side) * juce::jmin (1.0f, 1.0f + b);
    }
}
