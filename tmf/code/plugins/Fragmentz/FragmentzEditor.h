#pragma once

#include "FragmentzProcessor.h"
#include "single/Widgets.h"

// Fenêtre de Fragmentz : courbe interactive (bandes en couleurs, analyseur avant / après, part dynamique en lime),
// réglages de la bande choisie dessous, Amount au centre droit avec Drive (et sa couleur d'époque) et Output.
namespace frz
{
    class EqGraph : public juce::Component, private juce::Timer
    {
    public:
        explicit EqGraph (FragmentzProcessor& p);
        ~EqGraph() override;

        std::function<void (int)> onSelect;   // bande choisie (-1 : aucune)
        int getSelected() const noexcept { return selected; }
        void setSelected (int band);

        void setRange (float db) { rangeDb = db; repaint(); }
        float getRange() const noexcept { return rangeDb; }
        enum class Analyzer { off, post, prePost };
        void setAnalyzer (Analyzer a);
        Analyzer getAnalyzer() const noexcept { return analyzer; }

        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    private:
        void timerCallback() override;
        void pullAnalyzer();
        float freqToX (double f) const noexcept;
        double xToFreq (float x) const noexcept;
        float dbToY (double db) const noexcept;
        double yToDb (float y) const noexcept;
        float specToY (double db) const noexcept;
        juce::Point<float> nodePosition (int band) const;
        int hitNode (juce::Point<float> p) const;
        void setParam (int band, const char* suffix, float value);
        void beginGesture (int band);
        void endGesture();
        void showBandMenu (int band);
        juce::Rectangle<float> plotArea() const;

        FragmentzProcessor& processor;
        juce::AudioProcessorValueTreeState& state;
        int selected = -1, hovered = -1, dragging = -1;
        juce::Point<float> dragStart;
        double dragStartQ = 1.0;
        bool dragFine = false;
        float rangeDb = 18.0f;
        Analyzer analyzer = Analyzer::prePost;

        // Analyseur : FFT 4096 points, fenêtre de Hann.
        static constexpr int fftOrder = 12, fftSize = 1 << fftOrder;
        juce::dsp::FFT fft { fftOrder };
        juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann };
        std::array<std::vector<float>, 2> ring { std::vector<float> ((size_t) fftSize, 0.0f), std::vector<float> ((size_t) fftSize, 0.0f) };
        std::array<int, 2> ringPos {};
        std::vector<float> fftData = std::vector<float> ((size_t) fftSize * 2, 0.0f);
        std::vector<float> pullTmp = std::vector<float> (16384, 0.0f);
        std::array<std::vector<float>, 2> spectrumDb;   // par colonne de pixels (pas de 2 px)
        std::vector<double> columnFreq;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EqGraph)
    };

    // Réglages de la bande choisie.
    class BandPanel : public juce::Component
    {
    public:
        explicit BandPanel (FragmentzProcessor& p);
        void setBand (int band);
        void paint (juce::Graphics&) override;
        void resized() override;
        void refresh();   // état activé / désactivé des réglages selon le type

    private:
        FragmentzProcessor& processor;
        int band = -1;
        juce::TextButton onButton { "On" };
        juce::ComboBox typeBox, slopeBox, stereoBox;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAttach;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> typeAttach, slopeAttach, stereoAttach;
        std::unique_ptr<Mix::Knob> freq, gain, q, dyn, thr;
    };
}

class FragmentzEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit FragmentzEditor (FragmentzProcessor&);
    ~FragmentzEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    static constexpr int baseW = 900, baseH = 660;

private:
    void timerCallback() override;
    void selectBand (int band);

    FragmentzProcessor& processor;
    Mix::Look look;
    juce::Component content;
    Mix::PresetBar presetBar;
    frz::EqGraph graph;
    frz::BandPanel bandPanel;
    std::array<juce::TextButton, frz::numBands> chips;
    juce::TextButton rangeButton, analyzerButton;
    Mix::Knob amount, drive, output;
    juce::ComboBox characterBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> characterAttach;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FragmentzEditor)
};
