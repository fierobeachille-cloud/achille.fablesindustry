#include "Rack.h"

#include "modules/Delay.h"
#include "modules/Reverb.h"
#include "modules/StereoWidth.h"
#include "modules/Pumper.h"
#include "modules/Flanger.h"
#include "modules/Modulation.h"
#include "modules/Doubler.h"
#include "modules/Bitcrusher.h"
#include "modules/LoFi.h"
#include "modules/Reverse.h"
#include "modules/PitchShift.h"
#include "modules/Granular.h"
#include "modules/Scatter.h"
#include "modules/Mutation.h"
#include "modules/Distortion.h"
#include "modules/Halftime.h"
#include "modules/HyperChorus.h"
#include "modules/ToneEQ.h"
#include "modules/VintagePhaser.h"

namespace
{
    // Sortie rapide, retour lent : les lignes à retard (chorus...) gardent un instant l'ancien signal,
    // la jonction ressort quelques dizaines de ms plus tard et doit tomber pendant le fondu d'entrée.
    constexpr double orderFadeOutSeconds = 0.008;
    constexpr double orderFadeInSeconds = 0.06;
}

Rack::Rack()
{
    // Ordre par défaut du signal. Ajouter un effet = une ligne ici.
    modules.push_back (std::make_unique<HyperChorus>());
    modules.push_back (std::make_unique<VintagePhaser>());
    modules.push_back (std::make_unique<ToneEQ>());
    modules.push_back (std::make_unique<Distortion>());
    modules.push_back (std::make_unique<Halftime>());
    modules.push_back (std::make_unique<Delay>());
    modules.push_back (std::make_unique<Reverb>());
    modules.push_back (std::make_unique<StereoWidth>());
    modules.push_back (std::make_unique<Pumper>());
    modules.push_back (std::make_unique<Flanger>());
    modules.push_back (std::make_unique<Modulation>());
    modules.push_back (std::make_unique<Doubler>());
    modules.push_back (std::make_unique<Bitcrusher>());
    modules.push_back (std::make_unique<LoFi>());
    modules.push_back (std::make_unique<Reverse>());
    modules.push_back (std::make_unique<PitchShift>());
    modules.push_back (std::make_unique<Granular>());
    modules.push_back (std::make_unique<Scatter>());
    modules.push_back (std::make_unique<Mutation>());

    jassert ((int) modules.size() <= maxModules);

    const auto order = pack (getDefaultOrder());
    publishOrder (order);
    activeOrder = order;
}

int Rack::indexOf (const juce::String& moduleId) const noexcept
{
    for (size_t i = 0; i < modules.size(); ++i)
        if (modules[i]->getInfo().id == moduleId)
            return (int) i;

    return -1;
}

std::vector<int> Rack::getDefaultOrder() const
{
    std::vector<int> order;

    for (int i = 0; i < (int) modules.size(); ++i)
        order.push_back (i);

    return order;
}

std::vector<int> Rack::normalise (std::vector<int> order) const
{
    std::vector<int> result;

    for (auto index : order)
        if (index >= 0 && index < (int) modules.size() && std::find (result.begin(), result.end(), index) == result.end())
            result.push_back (index);

    for (auto index : getDefaultOrder())
        if (std::find (result.begin(), result.end(), index) == result.end())
            result.push_back (index);

    return result;
}

Rack::PackedOrder Rack::pack (const std::vector<int>& order) noexcept
{
    PackedOrder packed;
    packed.count = juce::jmin ((int) order.size(), maxModules);

    for (int slot = 0; slot < packed.count; ++slot)
        packed.slots[(size_t) slot] = (std::uint8_t) order[(size_t) slot];

    return packed;
}

void Rack::publishOrder (const PackedOrder& order) noexcept
{
    const juce::SpinLock::ScopedLockType lock (writerLock);
    orderVersion.fetch_add (1, std::memory_order_acq_rel);  // impaire : écriture en cours
    std::atomic_thread_fence (std::memory_order_release);

    for (int slot = 0; slot < maxModules; ++slot)
        requestedSlots[(size_t) slot].store (order.slots[(size_t) slot], std::memory_order_relaxed);

    requestedCount.store (order.count, std::memory_order_relaxed);
    orderVersion.fetch_add (1, std::memory_order_release);  // paire : terminée
}

bool Rack::readRequestedOrder (PackedOrder& out) const noexcept
{
    const auto before = orderVersion.load (std::memory_order_acquire);

    if ((before & 1) != 0)
        return false;

    PackedOrder copy;
    copy.count = requestedCount.load (std::memory_order_relaxed);

    for (int slot = 0; slot < maxModules; ++slot)
        copy.slots[(size_t) slot] = requestedSlots[(size_t) slot].load (std::memory_order_relaxed);

    std::atomic_thread_fence (std::memory_order_acquire);

    if (orderVersion.load (std::memory_order_relaxed) != before)
        return false;

    out = copy;
    return true;
}

Rack::PackedOrder Rack::readRequestedOrderBlocking() const noexcept
{
    PackedOrder order;

    while (! readRequestedOrder (order))
        juce::Thread::yield();

    return order;
}

void Rack::setOrder (std::vector<int> order)
{
    publishOrder (pack (normalise (std::move (order))));
}

std::vector<int> Rack::getOrder() const
{
    const auto packed = readRequestedOrderBlocking();
    std::vector<int> order;

    for (int slot = 0; slot < countOf (packed); ++slot)
        order.push_back (moduleAt (packed, slot));

    return order;
}

juce::String Rack::orderToString (const std::vector<int>& order) const
{
    juce::StringArray ids;

    for (auto index : order)
        if (index >= 0 && index < (int) modules.size())
            ids.add (modules[(size_t) index]->getInfo().id);

    return ids.joinIntoString (" ");
}

std::vector<int> Rack::orderFromString (const juce::String& text) const
{
    std::vector<int> order;

    for (const auto& id : juce::StringArray::fromTokens (text, " ", {}))
        order.push_back (indexOf (id));

    return normalise (order);
}

void Rack::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout)
{
    for (auto& m : modules)
        m->addParameters (layout);
}

void Rack::attach (juce::AudioProcessorValueTreeState& apvts)
{
    for (auto& m : modules)
        m->attach (apvts);
}

void Rack::prepare (const juce::dsp::ProcessSpec& spec)
{
    maxBlockSize = spec.maximumBlockSize;
    numChannels = spec.numChannels;
    sampleRate = spec.sampleRate;

    activeOrder = readRequestedOrderBlocking();
    orderGain = 1.0f;
    orderFade = 0;
    orderFadeOutStep = (float) (1.0 / juce::jmax (1.0, orderFadeOutSeconds * spec.sampleRate));
    orderFadeInStep = (float) (1.0 / juce::jmax (1.0, orderFadeInSeconds * spec.sampleRate));
    fadeGains.assign (spec.maximumBlockSize, 1.0f);

    for (auto& m : modules)
        m->prepare (spec);
}

// Vrai si les deux ordres font passer le son par les mêmes modules actifs, dans le même ordre :
// dans ce cas, changer d'ordre ne s'entend pas et se fait sans fondu.
bool Rack::sameActiveSequence (const PackedOrder& a, const PackedOrder& b) const noexcept
{
    // Un module éteint qui a une latence retarde quand même le signal (latence totale fixe) : s'il change de place
    // par rapport aux modules allumés, l'entrée de ceux qui le suivent saute dans le temps. Il compte donc ici.
    auto matters = [this] (int index) { return modules[(size_t) index]->isProcessing() || modules[(size_t) index]->getLatencySamples() > 0; };
    int slotA = 0, slotB = 0;

    for (;;)
    {
        while (slotA < countOf (a) && ! matters (moduleAt (a, slotA)))
            ++slotA;

        while (slotB < countOf (b) && ! matters (moduleAt (b, slotB)))
            ++slotB;

        const bool endA = slotA >= countOf (a);
        const bool endB = slotB >= countOf (b);

        if (endA || endB)
            return endA && endB;

        if (moduleAt (a, slotA++) != moduleAt (b, slotB++))
            return false;
    }
}

// Avance le fondu d'ordre sur n échantillons et écrit les gains (courbe en S : la pente part de zéro et revient à
// zéro, pas de cassure audible). Vrai si le fondu de sortie atteint le silence : on peut alors changer d'ordre.
bool Rack::advanceOrderFade (size_t numSamples) noexcept
{
    for (size_t i = 0; i < numSamples; ++i)
    {
        if (orderFade > 0)
            orderGain = juce::jmin (1.0f, orderGain + orderFadeInStep);
        else if (orderFade < 0)
            orderGain = juce::jmax (0.0f, orderGain - orderFadeOutStep);

        if (orderFade > 0 && orderGain >= 1.0f)
            orderFade = 0;

        fadeGains[i] = orderGain * orderGain * (3.0f - 2.0f * orderGain);
    }

    return orderFade < 0 && orderGain <= 0.0f;
}

void Rack::applyFadeGains (juce::dsp::AudioBlock<float>& block) const noexcept
{
    for (size_t ch = 0; ch < block.getNumChannels(); ++ch)
        juce::FloatVectorOperations::multiply (block.getChannelPointer (ch), fadeGains.data(), (int) block.getNumSamples());
}

// Un morceau de bloc. Pendant un changement d'ordre, le fondu s'applique à l'entrée de chaque module ET à la sortie :
// les lignes à retard des effets enregistrent un passage doux par le silence, pas l'ancien signal puis le nouveau
// (la cassure ressortirait plus tard, au bout du temps de retard ou dans la queue d'une reverb).
void Rack::processSegment (juce::dsp::AudioBlock<float> segment) noexcept
{
    if (orderFade == 0)
    {
        processChain (segment);
        return;
    }

    // Descente vers le silence : le fondu s'applique avant CHAQUE module, pour qu'un module qui joue sa propre mémoire
    // (boucle du HalfTime, queue de reverb) n'envoie pas l'ancien signal à plein niveau dans le suivant au moment du
    // changement. Remontée : seulement à l'entrée et à la sortie de la chaîne (les mémoires repartent du silence).
    const auto fadingOut = orderFade < 0;
    const auto silent = advanceOrderFade (segment.getNumSamples());

    if (fadingOut)
    {
        for (int slot = 0; slot < countOf (activeOrder); ++slot)
        {
            applyFadeGains (segment);
            modules[(size_t) moduleAt (activeOrder, slot)]->process (segment);
        }
    }
    else
    {
        applyFadeGains (segment);
        processChain (segment);
    }

    applyFadeGains (segment);

    // Silence atteint : on passe au nouvel ordre, le fondu d'entrée commence au morceau suivant.
    if (silent)
    {
        // Si l'ordre est en train d'être réécrit, on garde l'ancien : le prochain bloc refera la demande.
        readRequestedOrder (activeOrder);
        releaseModulesOutsideOrder();
        orderFade = 1;
    }
}

void Rack::process (juce::AudioBuffer<float>& buffer) noexcept
{
    if (maxBlockSize == 0)
        return;

    auto block = juce::dsp::AudioBlock<float> (buffer)
                     .getSubsetChannelBlock (0, juce::jmin ((size_t) buffer.getNumChannels(), numChannels));

    // Découpe en sous-blocs si l'hôte envoie plus d'échantillons que prévu.
    for (size_t start = 0; start < block.getNumSamples(); start += maxBlockSize)
    {
        auto sub = block.getSubBlock (start, juce::jmin (maxBlockSize, block.getNumSamples() - start));

        PackedOrder requested = activeOrder;
        readRequestedOrder (requested);  // écriture en cours : on garde l'ordre actuel pour ce bloc

        // Nouvel ordre : sans fondu s'il ne s'entend pas, sinon creux de sortie. Un nouvel ordre qui arrive
        // pendant un fondu d'entrée (presets enchaînés vite) repart vers le silence depuis le gain actuel.
        if (requested != activeOrder)
        {
            if (orderFade == 0 && sameActiveSequence (requested, activeOrder))
            {
                activeOrder = requested;
                releaseModulesOutsideOrder();
            }
            else if (orderFade >= 0)
                orderFade = -1;
        }

        // Fondu de sortie qui atteint le silence au milieu du bloc : on coupe le bloc à cet endroit, on passe au nouvel
        // ordre et le fondu d'entrée commence aussitôt (sinon, avec de gros blocs, un bloc entier resterait muet).
        if (orderFade < 0)
        {
            const auto toSilence = (size_t) std::ceil (orderGain / orderFadeOutStep) + 1;

            if (toSilence < sub.getNumSamples())
            {
                processSegment (sub.getSubBlock (0, toSilence));
                sub = sub.getSubBlock (toSilence);
            }
        }

        processSegment (sub);
    }
}

// Un module qui sort de la chaîne n'est plus traité : on le marque éteint, pour qu'à son retour il reparte d'un état
// propre (sinon ses lignes à retard rejoueraient un vieux son).
void Rack::releaseModulesOutsideOrder() noexcept
{
    std::array<bool, maxModules> inOrder {};

    for (int slot = 0; slot < countOf (activeOrder); ++slot)
        inOrder[(size_t) moduleAt (activeOrder, slot)] = true;

    for (size_t i = 0; i < modules.size(); ++i)
        if (! inOrder[i])
            modules[i]->markInactive();
}

void Rack::processChain (juce::dsp::AudioBlock<float>& block) noexcept
{
    for (int slot = 0; slot < countOf (activeOrder); ++slot)
        modules[(size_t) moduleAt (activeOrder, slot)]->process (block);
}

void Rack::reset() noexcept
{
    for (auto& m : modules)
        m->reset();
}

void Rack::setTransport (const TransportInfo& info) noexcept
{
    for (auto& m : modules)
        m->setTransport (info);

    // Un module éteint qui a une latence retarde quand même le signal (latence totale fixe) : les modules qui le
    // suivent entendent la musique d'autant plus tard. Leur position (ppq) est recalée de ce retard.
    const auto beatsPerSample = info.bpm > 1.0 ? info.bpm / 60.0 / sampleRate : 0.0;
    const auto order = activeOrder;
    int upstream = 0;

    for (int slot = 0; slot < countOf (order); ++slot)
    {
        auto& m = modules[(size_t) moduleAt (order, slot)];

        if (upstream > 0)
        {
            auto shifted = info;
            shifted.ppq -= (double) upstream * beatsPerSample;
            m->setTransport (shifted);
        }

        upstream += m->getLatencySamples();
    }
}

bool Rack::needsPrepare() const noexcept
{
    return std::any_of (modules.begin(), modules.end(), [] (const auto& m) { return m->needsPrepare(); });
}

int Rack::getLatencySamples() const noexcept
{
    int total = 0;

    for (auto& m : modules)
        total += m->getLatencySamples();

    return total;
}
