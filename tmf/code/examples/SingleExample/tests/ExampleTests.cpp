#include "SingleTestUtils.h"
#include "single/SingleProcessor.h"
#include "dsp/modules/HyperChorus.h"

static std::unique_ptr<SingleProcessor> make()
{
    SingleSpec spec;
    spec.name = "Single Example";
    spec.createModule = [] { return std::make_unique<HyperChorus>(); };
    spec.sideControls = { "rate", "width" };
    return std::make_unique<SingleProcessor> (std::move (spec));
}

TEST_CASE ("Socle : Amount 0 % = sec exact, valeurs finies, presets", "[socle]")
{
    auto p = make();
    REQUIRE (p->getNumModes() > 1);
    // Amount posé avant prepareToPlay : pas de rampe de lissage au départ.
    SingleTest::setParam (*p, p->getAmountParamId(), 0.0f);
    p->setPlayConfigDetails (2, 2, 48000.0, 512);
    p->prepareToPlay (48000.0, 512);
    auto in = SingleTest::noise (48000);
    auto out = in;
    SingleTest::process (*p, out);
    CHECK (SingleTest::allFinite (out));
    CHECK (SingleTest::maxAbsDiff (in, out, p->getLatencySamples()) < 1.0e-6f);

    p->selectMode (1);
    CHECK (p->getModeIndex() == 1);
    CHECK_FALSE (p->isModifiedFromMode());

    SingleTest::setParam (*p, p->getAmountParamId(), 100.0f);
    auto out2 = SingleTest::noise (48000, 2);
    SingleTest::process (*p, out2);
    CHECK (SingleTest::allFinite (out2));

    juce::MemoryBlock state;
    p->getStateInformation (state);
    auto q = make();
    q->setStateInformation (state.getData(), (int) state.getSize());
    CHECK (q->getModeIndex() == 1);
}

TEST_CASE ("Socle : la fenêtre s'ouvre", "[socle][ui]")
{
    auto p = make();
    std::unique_ptr<juce::AudioProcessorEditor> e (p->createEditor());
    REQUIRE (e != nullptr);
    e->setSize (570, 840);
    auto img = e->createComponentSnapshot (e->getLocalBounds());
    CHECK (img.getWidth() == 570);
}
