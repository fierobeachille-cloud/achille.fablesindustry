#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "SybilEngine.h"

class SybilProcessor : public juce::AudioProcessor
{
public:
    SybilProcessor();

    juce::AudioProcessorValueTreeState state;

    // Écoute (appelé par l'interface, exécuté par le thread audio au bloc suivant).
    void startListening() noexcept { command = 1; }
    void finishListening() noexcept { command = 2; }
    void cancelListening() noexcept { command = 3; }
    bool isListening() const noexcept { return listening; }
    float getListenProgress() const noexcept { return progress; }
    int getListenEssCount() const noexcept { return essCount; }
    bool didListenFail() const noexcept { return listenFailed; }
    sybil::Profile getProfile() const;
    int getProfileVersion() const noexcept { return profileVersion; }

    // Dessin.
    sybil::Engine& getEngine() noexcept { return engine; }
    int64_t getOutputPosition() const noexcept { return outputPosition; }
    double getRate() const noexcept { return rate; }

    void prepareToPlay (double sampleRate, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypass; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Sybil"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

private:
    sybil::Engine engine;
    std::atomic<float>* amount, * transients, * sensitivity, * range, * focus, * fade, * delta;
    juce::AudioProcessorParameter* bypass;

    mutable juce::SpinLock profileLock;
    sybil::Profile sharedProfile;
    bool profilePending = false;   // protégé par profileLock : à charger dans le moteur
    bool publishPending = false;   // thread audio : profil fini, pas encore publié

    std::atomic<int> command { 0 }, essCount { 0 }, profileVersion { 0 };
    std::atomic<bool> listening { false }, listenFailed { false };
    std::atomic<float> progress { 0.0f };
    std::atomic<int64_t> outputPosition { 0 };
    std::atomic<double> rate { 48000.0 };
    int64_t expectedTime = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SybilProcessor)
};
