#include "EffectsManager.h"

namespace
{
    constexpr int cardWidth = 380;
    constexpr int rowHeight = 30;
    constexpr int headerHeight = 28;
    constexpr int titleHeight = 54;
    constexpr int footerHeight = 50;

    constexpr ModuleCategory categoryOrder[] { ModuleCategory::modulation, ModuleCategory::space,
                                               ModuleCategory::color, ModuleCategory::creative };
}

juce::Colour EffectsManager::categoryColour (ModuleCategory category)
{
    switch (category)
    {
        case ModuleCategory::modulation: return Theme::iris;
        case ModuleCategory::space:      return Theme::mint;
        case ModuleCategory::color:      return Theme::gold;
        case ModuleCategory::creative:   return Theme::petal;
    }

    return Theme::cyan;
}

EffectsManager::EffectsManager (std::vector<Entry> entries)
{
    for (auto category : categoryOrder)
    {
        for (const auto& entry : entries)
        {
            if (entry.category != category)
                continue;

            Row row;
            row.entry = entry;
            row.show = std::make_unique<CheckBox> ("Show " + entry.name, categoryColour (category));
            row.add = std::make_unique<TextKey> ("ADD", categoryColour (category));

            const auto module = entry.module;
            row.show->onClick = [this, module, box = row.show.get()]
            {
                if (onVisibilityChanged != nullptr)
                    onVisibilityChanged (module, box->getToggleState());
            };
            row.add->onClick = [this, module]
            {
                if (onVisibilityChanged != nullptr)
                    onVisibilityChanged (module, true);
            };

            row.show->setTooltip ("Show / hide this effect. A hidden effect is switched off and costs nothing.");
            row.add->setTooltip ("Add this effect to the rack");
            addAndMakeVisible (*row.show);
            addChildComponent (*row.add);
            rows.push_back (std::move (row));
        }
    }

    closeButton.onClick = [this] { if (onClose != nullptr) onClose(); };
    addAndMakeVisible (closeButton);

    setWantsKeyboardFocus (true);
}

void EffectsManager::visibilityChanged()
{
    // Ouvert : il prend le clavier pour Échap (rendu à l'hôte à la fermeture).
    if (isShowing())
        grabKeyboardFocus();
}

void EffectsManager::setVisibleModules (const std::vector<bool>& visible)
{
    for (auto& row : rows)
    {
        const auto shown = juce::isPositiveAndBelow (row.entry.module, (int) visible.size()) && visible[(size_t) row.entry.module];
        row.show->setToggleState (shown, juce::dontSendNotification);
        row.add->setVisible (! shown);
    }

    repaint();
}

juce::Rectangle<int> EffectsManager::cardBounds() const
{
    int categories = 0;

    for (auto category : categoryOrder)
        if (std::any_of (rows.begin(), rows.end(), [category] (const Row& r) { return r.entry.category == category; }))
            ++categories;

    const auto height = titleHeight + categories * headerHeight + (int) rows.size() * rowHeight + footerHeight;
    return getLocalBounds().withSizeKeepingCentre (juce::jmin (cardWidth, getWidth() - 24), juce::jmin (height, getHeight() - 24));
}

void EffectsManager::resized()
{
    auto card = cardBounds();
    auto area = card.reduced (20, 0);
    area.removeFromTop (titleHeight);
    headers.clear();

    for (auto category : categoryOrder)
    {
        bool first = true;

        for (auto& row : rows)
        {
            if (row.entry.category != category)
                continue;

            if (first)
            {
                headers.push_back ({ category, area.removeFromTop (headerHeight) });
                first = false;
            }

            row.bounds = area.removeFromTop (rowHeight);
            auto line = row.bounds;
            row.add->setBounds (line.removeFromRight (56).reduced (0, 4));
            line.removeFromRight (8);
            row.show->setBounds (line.removeFromRight (28));
        }
    }

    closeButton.setBounds (card.removeFromBottom (footerHeight).withSizeKeepingCentre (96, 30));
}

void EffectsManager::paint (juce::Graphics& g)
{
    // Voile sur le plugin, puis la carte.
    g.fillAll (Theme::background.withAlpha (0.72f));

    const auto card = cardBounds().toFloat();
    g.setColour (Theme::panel);
    g.fillRoundedRectangle (card, 10.0f);
    g.setColour (Theme::cyan.withAlpha (0.4f));
    g.drawRoundedRectangle (card.reduced (0.5f), 10.0f, 1.0f);

    auto title = card.reduced (20.0f, 0.0f).removeFromTop ((float) titleHeight);
    g.setFont (Fonts::get (Fonts::Role::title, 16.0f));
    Theme::drawDigitalText (g, "EFFECTS", title.removeFromTop (34.0f).withTrimmedTop (12.0f), juce::Justification::centredLeft, Theme::text);
    g.setFont (Theme::font (12.0f));
    g.setColour (Theme::textDim);
    g.drawText ("Show or hide effects. Hidden = off, no CPU.", title, juce::Justification::centredLeft, false);

    for (const auto& [category, area] : headers)
    {
        const auto colour = categoryColour (category);
        g.setColour (colour);
        g.setFont (Theme::font (12.0f, true).withKerningFactor (0.2f));
        g.drawText (categoryName (category).toUpperCase(), area.toFloat().withTrimmedTop (8.0f), juce::Justification::centredLeft, false);
        g.setColour (colour.withAlpha (0.3f));
        g.fillRect ((float) area.getX(), (float) area.getBottom() - 2.0f, (float) area.getWidth(), 1.0f);
    }

    for (const auto& row : rows)
    {
        auto line = row.bounds.toFloat();
        const auto shown = row.show->getToggleState();

        g.setColour (row.entry.colour.withAlpha (shown ? 1.0f : 0.35f));
        g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ line.getX() + 6.0f, line.getCentreY() }));

        g.setColour (shown ? Theme::text : Theme::textDim);
        g.setFont (Theme::font (13.0f, true));
        g.drawText (row.entry.name.toUpperCase(), line.withTrimmedLeft (20.0f).withTrimmedRight (100.0f),
                    juce::Justification::centredLeft, true);
    }
}

void EffectsManager::mouseUp (const juce::MouseEvent& e)
{
    // Un clic à côté de la carte ferme le panneau.
    if (! cardBounds().contains (e.getPosition()) && onClose != nullptr)
        onClose();
}

bool EffectsManager::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey && onClose != nullptr)
    {
        onClose();
        return true;
    }

    return false;
}
