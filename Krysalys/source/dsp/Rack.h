#pragma once

#include "EffectModule.h"

#include <array>
#include <memory>
#include <vector>

// Fait passer l'audio dans la liste ordonnée des modules.
// La liste des modules est définie une fois pour toutes dans Rack.cpp ; seul leur ordre change.
// L'ordre est demandé hors thread audio (setOrder) et transmis sans lock ni allocation (boîte à version : le thread
// audio copie l'ordre et vérifie qu'il n'a pas été réécrit pendant la copie ; sinon il garde l'ancien un bloc de plus).
// Quand l'ordre des modules actifs change, la sortie fait un court creux (fondu) pour éviter le clic.
class Rack
{
public:
    Rack();

    const std::vector<std::unique_ptr<EffectModule>>& getModules() const noexcept { return modules; }
    int indexOf (const juce::String& moduleId) const noexcept;

    // Ordre de la chaîne : indices des modules, du premier au dernier.
    // Les modules absents sont ajoutés à la fin, dans l'ordre par défaut.
    void setOrder (std::vector<int> order);
    std::vector<int> getOrder() const;
    std::vector<int> getDefaultOrder() const;

    // Change à chaque nouvel ordre : l'interface s'en sert pour savoir quand se réorganiser.
    uint64_t getOrderStamp() const noexcept { return orderVersion.load (std::memory_order_acquire); }

    // Conversion avec le texte stocké dans l'état du plugin, ex. "chorus dist".
    juce::String orderToString (const std::vector<int>& order) const;
    std::vector<int> orderFromString (const juce::String& text) const;

    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout);
    void attach (juce::AudioProcessorValueTreeState& apvts);
    void prepare (const juce::dsp::ProcessSpec& spec);
    void process (juce::AudioBuffer<float>& buffer) noexcept;

    // Tempo et position de l'hôte, transmis aux modules avant chaque bloc (thread audio). Chaque module reçoit la
    // position décalée de la latence des modules placés avant lui (le son lui arrive d'autant plus tard).
    void setTransport (const TransportInfo& info) noexcept;
    void setEcoMode (bool eco) noexcept
    {
        for (auto& m : modules)
            m->setEcoMode (eco);
    }
    void reset() noexcept;
    int getLatencySamples() const noexcept;
    bool needsPrepare() const noexcept;  // un module attend une nouvelle préparation (Pitch Shift : changement de moteur)

private:
public:
    static constexpr int maxModules = 32;

private:
    // Ordre de taille fixe (copiable sans allocation) : nombre de modules, puis l'index de chaque module.
    // Jusqu'à la v0.9.6 : 4 bits par module dans un entier de 64 bits, soit 15 modules au plus (le 16e vidait la chaîne).
    struct PackedOrder
    {
        std::array<std::uint8_t, maxModules> slots {};
        int count = 0;

        bool operator== (const PackedOrder& other) const noexcept
        {
            return count == other.count && std::equal (slots.begin(), slots.begin() + count, other.slots.begin());
        }

        bool operator!= (const PackedOrder& other) const noexcept { return ! (*this == other); }
    };

    static PackedOrder pack (const std::vector<int>& order) noexcept;
    static int countOf (const PackedOrder& order) noexcept { return order.count; }
    static int moduleAt (const PackedOrder& order, int slot) noexcept { return (int) order.slots[(size_t) slot]; }

    // Boîte à version : écrite hors thread audio (un écrivain à la fois), lue par l'audio sans attendre.
    void publishOrder (const PackedOrder& order) noexcept;
    bool readRequestedOrder (PackedOrder& out) const noexcept;  // faux si une écriture était en cours
    PackedOrder readRequestedOrderBlocking() const noexcept;    // hors thread audio

    std::vector<int> normalise (std::vector<int> order) const;
    bool sameActiveSequence (const PackedOrder& a, const PackedOrder& b) const noexcept;
    bool advanceOrderFade (size_t numSamples) noexcept;
    void applyFadeGains (juce::dsp::AudioBlock<float>& block) const noexcept;
    void processSegment (juce::dsp::AudioBlock<float> segment) noexcept;
    void processChain (juce::dsp::AudioBlock<float>& block) noexcept;
    void releaseModulesOutsideOrder() noexcept;

    std::vector<std::unique_ptr<EffectModule>> modules;
    std::array<std::atomic<std::uint8_t>, maxModules> requestedSlots {};
    std::atomic<int> requestedCount { 0 };
    std::atomic<uint64_t> orderVersion { 0 };  // impaire pendant une écriture
    juce::SpinLock writerLock;                 // entre écrivains (jamais pris par le thread audio)
    double sampleRate = 44100.0;
    PackedOrder activeOrder;

    float orderGain = 1.0f;
    float orderFadeOutStep = 0.01f, orderFadeInStep = 0.001f;
    int orderFade = 0;  // -1 : fondu de sortie avant de changer d'ordre, +1 : fondu d'entrée
    std::vector<float> fadeGains;  // gains du fondu d'ordre pour le morceau en cours (alloué dans prepare)

    size_t maxBlockSize = 0;
    size_t numChannels = 0;
};
