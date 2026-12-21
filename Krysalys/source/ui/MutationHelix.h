#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "../dsp/modules/Mutation.h"
#include "fables/FablesTheme.h"

// Hélice du panneau Mutation, sous la fleur (option A « hélice vivante », 22/10 ; réf. `charte graphique/DNA MUTATION BOUTON/`) :
// une double hélice de particules qui tourne. Chaque barreau est un pas du génome : éteint = pas intact (le son
// d'origine), bleu morpho = pas transformé, rompu = pas en silence ; celui qui joue s'allume en blanc ; les pas qui
// viennent de muter (nouvelle génération) flashent. À droite, l'orbe GENE tire un nouveau génome.
// Le génome affiché est recalculé ici, avec les fonctions pures du module (même graine, même génération = même motif) ;
// seule la génération en cours vient du thread audio (atomique). Effet éteint : hélice figée et éteinte.
class MutationHelix : public juce::Component,
                      public juce::SettableTooltipClient
{
public:
    static constexpr int preferredHeight = 76;

    MutationHelix (const Mutation& module, juce::AudioProcessorValueTreeState& apvts)
        : mutation (module),
          geneParameter (apvts.getParameter ("mutation_gene")),
          seedValue (apvts.getRawParameterValue ("mutation_gene")),
          changesValue (apvts.getRawParameterValue ("mutation_changes")),
          mutateValue (apvts.getRawParameterValue ("mutation_macro"))
    {
        setTooltip ("Each rung is a step: lit = transformed, broken = silent. GENE: a new genome.");
        refreshGenome (false);
    }

    // Horloge de l'éditeur (30 images / s, seulement si la bande est visible).
    void tick (float level, float seconds)
    {
        const auto active = isEnabled();
        audioLevel = active ? level : 0.0f;

        if (active)
            phase += seconds * (0.35f + 1.6f * audioLevel);  // tourne doucement, plus vite quand le son passe

        orbPulse = juce::jmax (0.0f, orbPulse - seconds / 0.9f);

        for (auto& f : flash)
            f = juce::jmax (0.0f, f - seconds / 1.4f);

        refreshGenome (true);

        steps = juce::jlimit (1, Mutation::maxSteps, mutation.getStepCount());
        activeStep = active ? mutation.getActiveStep() : -1;

        if (active || needsStaticRepaint)
        {
            needsStaticRepaint = false;
            repaint();
        }
    }

    void enablementChanged() override { needsStaticRepaint = true; repaint(); }

    void paint (juce::Graphics& g) override
    {
        const auto enabled = isEnabled();
        const auto accent = Fables::mutation;
        const auto bounds = getLocalBounds().toFloat();

        // Fond : l'écran sombre de l'hélice, posé sur la surface de la bande.
        const auto orbSize = bounds.getHeight() - 8.0f;
        auto screen = bounds.withTrimmedRight (orbSize + 10.0f).reduced (0.0f, 2.0f);
        g.setColour (Fables::well);
        g.fillRoundedRectangle (screen, 6.0f);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawRoundedRectangle (screen.reduced (0.5f), 6.0f, 1.0f);

        const auto left = screen.getX() + 14.0f, right = screen.getRight() - 14.0f;
        const auto cy = screen.getCentreY() + 3.0f, amp = screen.getHeight() * 0.3f;
        constexpr float turns = 2.5f;
        const auto twist = [&] (float u) { return u * turns * juce::MathConstants<float>::twoPi + phase; };

        // Profondeur : nébuleuse bleue très douce derrière l'hélice.
        if (enabled)
        {
            juce::Graphics::ScopedSaveState clip (g);
            juce::Path inside;
            inside.addRoundedRectangle (screen, 6.0f);
            g.reduceClipRegion (inside);
            const auto radius = (right - left) * 0.5f;
            Fables::softGlow (g, { (left + right) * 0.5f, cy }, radius, radius, accent, 0.10f + 0.12f * audioLevel);
        }

        // Brins : un tracé continu par brin, coupé en parties avant (vives) et arrière (sourdes), plus des filaments de
        // particules autour (réf. ADN en particules). Bords en fondu.
        juce::Path frontPath, backPath;
        juce::RectangleList<float> fuzzNear, fuzzFar;
        const auto count = juce::jmax (60, (int) ((right - left) / 1.5f));

        for (const auto sign : { 1.0f, -1.0f })
        {
            bool wasFront = false;

            for (int k = 0; k <= count; ++k)
            {
                const auto u = (float) k / (float) count;
                const auto x = left + u * (right - left);
                const auto ph = twist (u);
                const auto y = cy + sign * std::sin (ph) * amp;
                const bool isFront = sign * std::cos (ph) > 0.0f;
                auto& path = isFront ? frontPath : backPath;

                if (k == 0 || isFront != wasFront)
                    path.startNewSubPath (x, y);
                else
                    path.lineTo (x, y);

                wasFront = isFront;

                // Filaments : 3 particules par point, écartées au hasard (fixe par particule) et qui ondulent.
                const auto edge = juce::jmin (u, 1.0f - u) * 8.0f;  // fondu aux deux bouts

                if (edge < 0.15f)
                    continue;

                for (int f = 0; f < 3; ++f)
                {
                    const auto h = std::sin ((float) k * 12.9898f + (float) f * 4.1414f + sign * 78.233f) * 43758.5453f;
                    const auto r = h - std::floor (h);
                    const auto spread = (r - 0.5f) * (4.0f + 9.0f * r) * (0.7f + 0.3f * std::sin (phase * 2.0f + (float) (k + f)));
                    const auto px = x + (r - 0.5f) * 3.0f, py = y + spread;
                    const auto size = 0.8f + 0.5f * r;
                    (std::abs (spread) < 3.5f && isFront ? fuzzNear : fuzzFar).addWithoutMerging ({ px, py, size, size });
                }
            }
        }

        const auto strand = enabled ? accent.interpolatedWith (Fables::ink, 0.6f) : Fables::inkOff;
        g.setColour (strand.withAlpha (enabled ? 0.10f : 0.06f));
        g.strokePath (backPath, juce::PathStrokeType (1.0f));
        g.setColour (strand.withAlpha (enabled ? 0.22f : 0.08f));
        g.fillRectList (fuzzFar);

        // Barreaux : un par pas.
        for (int i = 0; i < steps; ++i)
        {
            const auto u = ((float) i + 0.5f) / (float) steps;
            const auto x = left + u * (right - left);
            const auto s = std::sin (twist (u));
            const auto y1 = cy + s * amp, y2 = cy - s * amp;
            const auto top = juce::jmin (y1, y2), bottom = juce::jmax (y1, y2);
            const auto kind = kindOf (i);
            const bool playing = i == activeStep;
            const auto lit = enabled ? flash[(size_t) i] : 0.0f;

            auto colour = juce::Colours::white.withAlpha (enabled ? 0.14f : 0.07f);
            auto width = 1.0f;

            if (enabled && kind != Kind::intact)
            {
                colour = accent.brighter (0.35f);
                width = 1.6f;
            }

            if (lit > 0.0f)
                colour = colour.interpolatedWith (Fables::ink, lit);

            if (playing)
            {
                colour = Fables::ink;
                width = 2.2f;
            }

            // Lueur étroite, seulement sur le pas qui joue et les pas qui viennent de muter.
            if (playing || lit > 0.05f)
                Fables::softGlow (g, { x, (top + bottom) * 0.5f }, 7.0f + 5.0f * lit, juce::jmax (6.0f, (bottom - top) * 0.55f),
                                  playing ? Fables::ink : accent, playing ? 0.30f + 0.3f * audioLevel : 0.5f * lit);

            g.setColour (colour);

            if (kind == Kind::silence && enabled)
            {
                // Pas en silence : barreau rompu (deux moignons).
                const auto stub = (bottom - top) * 0.28f;
                g.fillRect (x - width * 0.5f, top, width, stub);
                g.fillRect (x - width * 0.5f, bottom - stub, width, stub);
            }
            else
            {
                g.fillRect (x - width * 0.5f, top, width, bottom - top);
            }

            // Bases : une perle à chaque bout, plus grosse si le pas est transformé ou joue.
            const auto dot = playing ? 4.6f : kind != Kind::intact && enabled ? 3.6f : 2.4f;
            g.fillEllipse (juce::Rectangle<float> (dot, dot).withCentre ({ x, y1 }));
            g.fillEllipse (juce::Rectangle<float> (dot, dot).withCentre ({ x, y2 }));
        }

        // Avant-plan : brins vifs et filaments proches, par-dessus les barreaux.
        g.setColour (strand.withAlpha (enabled ? 0.18f : 0.0f));
        g.strokePath (frontPath, juce::PathStrokeType (3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (strand.withAlpha (enabled ? 0.85f : 0.3f));
        g.strokePath (frontPath, juce::PathStrokeType (1.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (Fables::ink.withAlpha (enabled ? 0.55f : 0.15f));
        g.fillRectList (fuzzNear);

        // Génération en cours, par-dessus, en haut à gauche.
        g.setFont (Fables::value (9.0f));
        g.setColour (enabled ? accent.interpolatedWith (Fables::ink, 0.3f) : Fables::inkOff);
        g.drawText ("GEN " + juce::String (shownGeneration % 1000).paddedLeft ('0', 2), screen.reduced (8.0f, 4.0f),
                    juce::Justification::topLeft, false);

        paintOrb (g, juce::Rectangle<float> (orbSize, orbSize).withCentre ({ bounds.getRight() - orbSize * 0.5f - 2.0f, bounds.getCentreY() }));
    }

    void mouseMove (const juce::MouseEvent& e) override { setOrbHovered (orbBounds().contains (e.position)); }
    void mouseExit (const juce::MouseEvent&) override { setOrbHovered (false); }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! isEnabled() || e.mouseWasDraggedSinceMouseDown() || ! orbBounds().contains (e.position) || geneParameter == nullptr)
            return;

        // Nouveau génome : une graine au hasard dans toute la plage (un seul pas d'undo), comme l'ancien bouton GENE.
        const auto& range = geneParameter->getNormalisableRange();
        const auto value = range.convertFrom0to1 (juce::Random::getSystemRandom().nextFloat());
        geneParameter->beginChangeGesture();
        geneParameter->setValueNotifyingHost (geneParameter->convertTo0to1 (range.snapToLegalValue (value)));
        geneParameter->endChangeGesture();
        orbPulse = 1.0f;
    }

private:
    enum class Kind { intact, transformed, silence };

    Kind kindOf (int step) const noexcept
    {
        const auto mutate = juce::jlimit (0.0f, 1.0f, mutateValue != nullptr ? mutateValue->load() * 0.01f : 0.5f);
        const auto s = Mutation::stepFor (genome, step, mutate);
        return s.kind == SliceEngine::Kind::rest ? Kind::silence : s.kind == SliceEngine::Kind::moved ? Kind::transformed : Kind::intact;
    }

    // Recalcule le génome si la graine, le nombre de mutations ou la génération a changé ; les pas qui changent flashent.
    void refreshGenome (bool flashChanges)
    {
        const auto seed = (juce::uint32) juce::roundToInt (seedValue != nullptr ? seedValue->load() : 1.0f);
        const auto changes = changesValue != nullptr && changesValue->load() >= 0.5f ? 2 : 1;
        const auto generation = juce::jmax ((juce::int64) 0, mutation.getDisplayGeneration());

        if (seed == shownSeed && changes == shownChanges && generation == shownGeneration)
            return;

        const auto newSeed = seed != shownSeed;
        Mutation::Genome next {};
        Mutation::buildGenome (seed, changes, generation, next);

        if (flashChanges)
            for (size_t i = 0; i < next.size(); ++i)
                if (newSeed || next[i].u != genome[i].u || next[i].type != genome[i].type)
                    flash[i] = 1.0f;

        if (flashChanges && ! newSeed)
            orbPulse = juce::jmax (orbPulse, 0.6f);  // une génération passe : l'orbe pulse

        genome = next;
        shownSeed = seed;
        shownChanges = changes;
        shownGeneration = generation;
        needsStaticRepaint = true;
    }

    juce::Rectangle<float> orbBounds() const
    {
        const auto size = (float) getHeight() - 8.0f;
        return juce::Rectangle<float> (size, size).withCentre ({ (float) getWidth() - size * 0.5f - 2.0f, (float) getHeight() * 0.5f });
    }

    // Orbe GENE : verre sombre, couronne bleu morpho, mini-hélice au centre ; pulse au clic et à chaque génération.
    void paintOrb (juce::Graphics& g, juce::Rectangle<float> orb) const
    {
        const auto enabled = isEnabled();
        const auto accent = Fables::mutation;

        if (enabled)
            Fables::softGlow (g, orb.getCentre(), orb.getWidth() * 0.58f, orb.getHeight() * 0.58f, accent,
                              0.22f + 0.25f * audioLevel + 0.45f * orbPulse);

        g.setColour (orbHovered && enabled ? Fables::panelRaised.brighter (0.15f) : Fables::panelRaised);
        g.fillEllipse (orb.reduced (3.0f));
        g.setColour (enabled ? accent.withAlpha (0.65f + 0.35f * orbPulse) : Fables::inkOff);
        g.drawEllipse (orb.reduced (3.0f), 1.6f);
        g.setColour (juce::Colours::white.withAlpha (enabled ? 0.08f : 0.03f));
        g.drawEllipse (orb.reduced (6.0f), 1.0f);

        // Mini-hélice : deux sinus croisés.
        const auto c = orb.getCentre();
        juce::Path a, b;
        const auto w = orb.getWidth() * 0.32f, h = orb.getHeight() * 0.13f;

        for (int k = 0; k <= 16; ++k)
        {
            const auto u = (float) k / 16.0f;
            const auto x = c.x - w + 2.0f * w * u;
            const auto y = std::sin (u * juce::MathConstants<float>::twoPi + phase) * h;
            k == 0 ? a.startNewSubPath (x, c.y - 6.0f + y) : a.lineTo (x, c.y - 6.0f + y);
            k == 0 ? b.startNewSubPath (x, c.y - 6.0f - y) : b.lineTo (x, c.y - 6.0f - y);
        }

        g.setColour (enabled ? accent.interpolatedWith (Fables::ink, 0.4f) : Fables::inkOff);
        g.strokePath (a, juce::PathStrokeType (1.2f));
        g.strokePath (b, juce::PathStrokeType (1.2f));

        g.setFont (Fables::label (9.0f).withKerningFactor (0.15f));
        g.setColour (enabled ? Fables::ink : Fables::inkOff);
        g.drawText ("GENE", orb.withTrimmedTop (orb.getHeight() * 0.52f).withHeight (12.0f), juce::Justification::centred, false);
    }

    void setOrbHovered (bool shouldBeHovered)
    {
        if (shouldBeHovered != orbHovered)
        {
            orbHovered = shouldBeHovered;
            setMouseCursor (orbHovered && isEnabled() ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            repaint();
        }
    }

    const Mutation& mutation;
    juce::RangedAudioParameter* geneParameter = nullptr;
    std::atomic<float>* seedValue = nullptr;
    std::atomic<float>* changesValue = nullptr;
    std::atomic<float>* mutateValue = nullptr;

    Mutation::Genome genome {};
    std::array<float, (size_t) Mutation::maxSteps> flash {};
    juce::uint32 shownSeed = 0;
    int shownChanges = 0;
    juce::int64 shownGeneration = -1;
    int steps = 16, activeStep = -1;
    float phase = 0.0f, audioLevel = 0.0f, orbPulse = 0.0f;
    bool orbHovered = false, needsStaticRepaint = true;
};
