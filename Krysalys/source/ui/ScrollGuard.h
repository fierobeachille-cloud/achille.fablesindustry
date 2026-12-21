#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Molette de la souris (brief v9 §12) : elle fait défiler les panneaux, et ne règle un knob que si la souris est
// dessus, que son effet est allumé (knob actif) et qu'aucun défilement n'est en cours : après un défilement,
// les knobs survolés ignorent la molette pendant 300 ms. Un knob désactivé (effet éteint) la passe toujours au
// panneau qui le contient.
namespace ScrollGuard
{
    inline juce::uint32& lastScrollTime()
    {
        static juce::uint32 time = 0;  // thread GUI seulement
        return time;
    }

    inline void markScroll() { lastScrollTime() = juce::Time::getMillisecondCounter(); }

    inline bool isScrolling()
    {
        return lastScrollTime() != 0 && juce::Time::getMillisecondCounter() - lastScrollTime() < 300;
    }
}

// Ctrl + glisser = réglage fin (Q6) : le knob passe en mode « vitesse » avec une sensibilité de 0,2 (cinq fois plus
// de mouvement pour la même course). Sans Ctrl, rien ne change.
inline void enableFineDrag (juce::Slider& slider)
{
    slider.setVelocityModeParameters (0.2, 1, 0.0, true, juce::ModifierKeys::ctrlModifier);
}

// Knob qui laisse passer la molette au panneau quand il ne doit pas la prendre.
class SafeKnob : public juce::Slider
{
public:
    SafeKnob() { enableFineDrag (*this); }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        if (isEnabled() && ! ScrollGuard::isScrolling())
            juce::Slider::mouseWheelMove (e, wheel);
        else
            juce::Component::mouseWheelMove (e, wheel);  // remonte au parent (le panneau qui défile)
    }
};

// Zone qui défile : chaque défilement à la molette arme la protection des knobs.
class ScrollingViewport : public juce::Viewport
{
public:
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        if (getViewedComponent() != nullptr && getViewedComponent()->getHeight() > getMaximumVisibleHeight())
            ScrollGuard::markScroll();

        juce::Viewport::mouseWheelMove (e, wheel);
    }
};
