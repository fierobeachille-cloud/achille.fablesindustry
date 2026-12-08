#pragma once

#include "../EffectModule.h"
#include "../core/HalfbandOversampler.h"

// Module 1 : distorsion par waveshaping, suréchantillonnée 2x avec anti-aliasing par primitive (ADAA 1er ordre).
// Réglages : Drive, Tone, Type (Soft / Hard / Tube / Fold), Mix.
class Distortion : public EffectModule
{
public:
    Distortion();

    // Courbe statique (sans suréchantillonnage, Tone ni filtre anti-continu) : sortie pour une entrée x, avec le
    // gain de Drive et la compensation de niveau du traitement. Type : 0 Soft, 1 Hard, 2 Tube, 3 Fold.
    static double transferCurve (int type, float drivePercent, double x) noexcept;

protected:
    void addModuleParameters (juce::AudioProcessorParameterGroup& group) override;
    void attachModule (juce::AudioProcessorValueTreeState& apvts) override;
    void prepareModule (const juce::dsp::ProcessSpec& spec) override;
    void processWet (juce::dsp::AudioBlock<float> block) noexcept override;
    void resetModule() noexcept override;
    int getModuleLatency() const noexcept override;

public:
    // Eco (Q8) : la courbe est appliquée sans ADAA (plus de logarithme par échantillon) ; même suréchantillonnage, même
    // latence. Un peu plus de repliement dans les aigus forts.
    void setEcoMode (bool shouldBeEco) noexcept override { eco = shouldBeEco; }

protected:

private:
    enum Type { soft, hard, tube, fold };

    float heatDrive() const noexcept;  // Drive effectif : réglage avancé + macro Heat
    static double shape (int type, double x) noexcept;
    static double integral (int type, double x) noexcept;
    static double antialiased (int type, double x, double previousX) noexcept;
    static float makeUpGain (int type, float drive) noexcept;

    std::atomic<float>* driveParam = nullptr;
    std::atomic<float>* toneParam = nullptr;
    std::atomic<float>* typeParam = nullptr;

    HalfbandOversampler oversampling;  // 2x, même filtre que juce::dsp::Oversampling, sans décalage de mémoire
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> driveGain { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> toneCutoff { 1000.0f };

    // Fondu entre deux types de courbe pour changer de Type sans clic.
    int currentType = tube;
    int previousType = tube;
    int typeFadeLength = 1;
    int typeFadeRemaining = 0;

    double sampleRate = 44100.0;
    float dcCoeff = 0.999f;
    std::vector<float> toneState, dcLastIn, dcLastOut;
    std::vector<double> adaaInput;  // échantillon précédent (après drive), par canal
    std::vector<float> driveCurve, makeUpCurve, previousMakeUpCurve, fadeCurve;  // par échantillon suréchantillonné
    bool eco = false;
};
