#pragma once

#include "../EffectModule.h"
#include "../core/CaptureBuffer.h"
#include "../core/Svf.h"

#include <array>
#include <memory>

// Catalogue v9 §16, module 14 (Creative) : transposition en demi-tons, par « têtes tournantes » (le principe des
// transpositeurs à bande) : deux lectures du tampon de capture dont le retard glisse à la vitesse (1 - rapport) et
// repart en boucle sur une fenêtre (Window, 20 à 120 ms), décalées d'une demi-fenêtre et mêlées en sinus² (la somme
// des deux gains vaut toujours 1 : niveau constant). Courte fenêtre : réponse rapide mais un peu « granuleuse » ; longue :
// plus lisse mais plus d'écho. Spread désaccorde gauche et droite en sens opposés (largeur). Tone adoucit le transposé.
// Le Mix (puissance constante) mêle l'original et le transposé.
// Engine (v0.11, repris de Pitch Shift de la suite) : Tape = les têtes tournantes ci-dessus, latence 0 (défaut) ; Spectral =
// transposition par analyse spectrale (Signalsmith Stretch, MIT) : ne granule plus sur les grands écarts et peut garder les
// formants (Formants : Keep). Spectral a une latence (~ 120 ms), déclarée à l'hôte. Le moteur est choisi à la préparation :
// quand Engine change, ChrysalisProcessor relance la préparation hors du thread audio (voir needsPrepare).
class PitchShift : public EffectModule
{
public:
    PitchShift();
    ~PitchShift() override;

    enum Engine { tape = 0, spectral = 1 };
    bool needsPrepare() const noexcept override { return requestedEngine() != preparedEngine; }

    double getTailSeconds() const noexcept override { return 0.15; }

protected:
    void addModuleParameters (juce::AudioProcessorParameterGroup& group) override;
    void attachModule (juce::AudioProcessorValueTreeState& apvts) override;
    void prepareModule (const juce::dsp::ProcessSpec& spec) override;
    void processWet (juce::dsp::AudioBlock<float> block) noexcept override;
    void resetModule() noexcept override;
    int getModuleLatency() const noexcept override { return spectralLatency; }
    MixLaw getMixLaw() const noexcept override { return MixLaw::equalPower; }

private:
    struct Spectral;  // moteur Signalsmith, un transpositeur par canal

    int requestedEngine() const noexcept { return engineParam != nullptr && engineParam->load() >= 0.5f ? spectral : tape; }
    void processSpectral (juce::dsp::AudioBlock<float> block) noexcept;

    std::atomic<float>* engineParam = nullptr;
    std::atomic<float>* formantsParam = nullptr;
    std::unique_ptr<Spectral> stretcher;
    int preparedEngine = tape, spectralLatency = 0;

    float spreadTarget() const noexcept;  // cents, macro comprise

    std::atomic<float>* semitonesParam = nullptr;
    std::atomic<float>* fineParam = nullptr;
    std::atomic<float>* windowParam = nullptr;
    std::atomic<float>* spreadParam = nullptr;
    std::atomic<float>* toneParam = nullptr;

    double sampleRate = 44100.0;
    CaptureBuffer capture;
    juce::SmoothedValue<float> cents, windowMs, spread;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> toneHz { 16000.0f };
    Svf::Coeffs toneCoeffs;
    std::array<Svf, 2> tone;
    std::array<double, 2> phase {};  // une phase par canal (Spread les désaccorde)
    std::array<double, 2> ratios { 1.0, 1.0 };

    static constexpr int controlInterval = 32;
};
