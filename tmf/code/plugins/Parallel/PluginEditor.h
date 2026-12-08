#pragma once

#include "PluginProcessor.h"
#include "single/Widgets.h"

// Fenêtre de PARALLEL v1.0, maquette « 09 Colonnes » (THE MIX x FABLES/parallel/09-colonnes.png), charte The Mix.
// Sept colonnes de lumière : toute la hauteur d'une colonne est son FX LEVEL (glisser vers le haut / le bas). En haut :
// le mode (clic = mode suivant), l'interrupteur (clic droit = solo), le niveau en dB ; pour le Delay, la division et
// l'envoi vers la réverb. En bas : le petit réglage (glisser de gauche à droite). À droite : DUCK, WIDTH, COMP, OUTPUT,
// vitesse du duck et mesures. Pas de bouton THROW (le paramètre reste pour les projets existants).
// Tout est dessiné à 1188 x 700 puis mis à l'échelle (75 % à 150 %). Double-clic : valeur par défaut.
class ParallelEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ParallelEditor (ParallelProcessor&);
    ~ParallelEditor() override;

    static constexpr int baseWidth = 1188, baseHeight = 700;

    void paint (juce::Graphics&) override {}
    void resized() override;

    // Glisser un paramètre de l'hôte (geste, annulation, valeur par défaut au double-clic).
    struct Drag
    {
        juce::RangedAudioParameter* param = nullptr;
        juce::UndoManager* undo = nullptr;
        float startValue = 0.0f;

        float get() const { return param != nullptr ? param->getValue() : 0.0f; }
        void begin()
        {
            if (param == nullptr) return;
            if (undo != nullptr) undo->beginNewTransaction();
            startValue = param->getValue();
            param->beginChangeGesture();
        }
        void moveBy (float delta) { if (param != nullptr) param->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, startValue + delta)); }
        void end() { if (param != nullptr) param->endChangeGesture(); }
        void set (float normalised)
        {
            if (param == nullptr) return;
            if (undo != nullptr) undo->beginNewTransaction();
            param->beginChangeGesture();
            param->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, normalised));
            param->endChangeGesture();
        }
        void reset() { if (param != nullptr) set (param->getDefaultValue()); }
    };

private:
    class Root;
    class Column;
    class Master;

    void timerCallback() override;
    void showPresetMenu();
    void stepPreset (int delta);

    ParallelProcessor& processor;
    Mix::Look look;
    std::unique_ptr<Root> root;
    std::array<float, 3> shown {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ParallelEditor)
};
