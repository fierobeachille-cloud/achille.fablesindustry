#pragma once

// Dessins du centre des plugins seuls The Mix x Fables, portés des maquettes (plugins/styles.js, tableau FXS, champ d).
// Chaque dessin travaille dans l'espace de la maquette (380 x 214) ; l'appelant le met à l'échelle de la zone.

#include <juce_gui_basics/juce_gui_basics.h>

namespace MixViz
{
    constexpr float W = 380.0f, H = 214.0f;

    inline const juce::Colour violet { 0xff7b3fe4 }, violetB { 0xff6b35d4 }, violetDeep { 0xff3b0f8c },
                              violetLight { 0xff9a68ff }, lime { 0xffc8f135 }, grey { 0xff34343a },
                              paper { 0xffe8e8e8 }, ink { 0xff0d0d0d };

    // Ce que le dessin lit à chaque image (thread interface).
    struct State
    {
        float amount = 0.5f;  // gros bouton, 0..1
        double time = 0.0;    // secondes, pour l'animation
        int beat = -1;        // temps en cours dans la mesure (hôte), -1 = inconnu : animation libre
        float value = 0.0f;   // valeur propre au dessin (demi-tons, nombre de prises...)
        juce::Font font { juce::FontOptions {} };  // Big Shoulders Display (chiffres)
    };

    inline double rnd (double i)
    {
        const auto s = std::sin (i * 127.1 + 3.0) * 43758.5;
        return s - std::floor (s);
    }

    inline void bar (juce::Graphics& g, float x, float y, float w, float h, juce::Colour c, float r = 2.0f)
    {
        if (w <= 0.0f || h <= 0.0f)
            return;

        g.setColour (c);
        g.fillRoundedRectangle (x, y, w, h, juce::jmin (r, w * 0.5f, h * 0.5f));
    }

    inline void stroke (juce::Graphics& g, const juce::Path& p, juce::Colour c, float w = 4.0f)
    {
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    inline juce::Path polyline (const std::vector<juce::Point<float>>& pts)
    {
        juce::Path p;

        for (size_t i = 0; i < pts.size(); ++i)
            i == 0 ? p.startNewSubPath (pts[i]) : p.lineTo (pts[i]);

        return p;
    }

    inline void chorus (juce::Graphics& g, const State& s)
    {
        const auto a = s.amount;

        for (int i = 0; i < 6; ++i)
        {
            const auto o = (float) ((i - 2.5) * a * 38.0 + std::sin (s.time * 0.9 + i) * 6.0 * a);
            g.setColour ((i % 2 ? violetB : violet).withAlpha (0.4f));
            g.fillEllipse (W / 2 + o - 72, H / 2 - 72, 144, 144);
        }

        g.setColour (juce::Colours::white);
        g.drawEllipse (W / 2 - 72, H / 2 - 72, 144, 144, 3.0f);
    }

    inline void phaser (juce::Graphics& g, const State& s)
    {
        const auto c = 0.5 + 0.28 * std::sin (s.time * 0.8);

        for (int i = 0; i < 38; ++i)
        {
            const auto f = i / 37.0;
            double gain = 1.0;

            for (int k = 0; k < 4; ++k)
                gain *= 1.0 - s.amount * std::exp (-std::pow ((f - c - (k - 1.5) * 0.17) / 0.035, 2.0));

            const auto h = (float) ((H - 40) * gain);
            bar (g, 20.0f + i * 9.0f, H - 18 - h, 5, h, gain < 0.55 ? violet : paper);
        }
    }

    inline void flanger (juce::Graphics& g, const State& s)
    {
        std::vector<juce::Point<float>> pts;
        const auto d = 5.0 + 3.0 * std::sin (s.time * 0.6);

        for (int i = 0; i <= 220; ++i)
        {
            const auto f = i / 220.0;
            const auto c = std::abs (std::cos (juce::MathConstants<double>::pi * f * d));
            pts.push_back ({ (float) (20 + f * (W - 40)), (float) (26 + (H - 52) * (1 - std::pow (c, 0.6)) * s.amount) });
        }

        auto area = polyline (pts);
        area.lineTo (W - 20, H - 12);
        area.lineTo (20, H - 12);
        area.closeSubPath();
        g.setColour (violetB.withAlpha (0.55f));
        g.fillPath (area);
        stroke (g, polyline (pts), juce::Colours::white, 4.0f);
    }

    inline void pumper (juce::Graphics& g, const State& s)
    {
        const auto current = s.beat >= 0 ? s.beat % 4 : (int) std::fmod (s.time * 1.6, 4.0);

        for (int k = 0; k < 4; ++k)
        {
            const auto x0 = 18.0f + k * 88.0f;
            juce::Path p;
            p.startNewSubPath (x0, H - 16);

            for (int i = 0; i <= 40; ++i)
            {
                const auto u = i / 40.0f;
                const auto gain = 1.0f - s.amount * std::pow (1.0f - juce::jmin (1.0f, u / 0.7f), 2.0f);
                p.lineTo (x0 + u * 80, H - 16 - (H - 36) * gain);
            }

            p.lineTo (x0 + 80, H - 16);
            p.closeSubPath();
            g.setColour (k == current ? lime : violet);
            g.fillPath (p);
        }
    }

    inline void modulation (juce::Graphics& g, const State& s)
    {
        const auto w = (W / 2 - 50) * s.amount;

        for (int i = 26; i >= 0; --i)
        {
            const auto q = (float) std::sin ((s.time - i * 0.022) * 3.2);
            const auto x = W / 2 + q * w;
            const auto r = i ? 30.0f * (1.0f - i / 40.0f) : 30.0f;
            g.setColour (i ? violet.withAlpha (0.5f * (1.0f - i / 27.0f)) : juce::Colours::white);
            g.fillEllipse (x - r, H / 2 - r, 2 * r, 2 * r);
        }

        bar (g, W / 2 - w - 30, H - 26, 2 * w + 60, 6, grey, 3);
    }

    inline void doubler (juce::Graphics& g, const State& s)
    {
        const auto text = juce::String (s.value >= 0.5f ? 4 : 2);  // value = choix « Takes » (0 : 2 prises, 1 : 4)
        const auto font = s.font.withHeight (200.0f);

        for (int k : { -2, 2, -1, 1 })
        {
            juce::Path glyph;
            juce::GlyphArrangement ga;
            ga.addLineOfText (font, text, 0, 0);
            ga.createPath (glyph);
            const auto b = glyph.getBounds();
            const auto x = W / 2 + k * s.amount * 72 + (float) std::sin (s.time + k) * 3;
            glyph.applyTransform (juce::AffineTransform::translation (x - b.getCentreX(), H / 2 + 10 - b.getCentreY()));
            g.setColour (std::abs (k) == 2 ? violetB : violetLight);
            g.strokePath (glyph, juce::PathStrokeType (2.5f));
        }

        g.setColour (juce::Colours::white);
        g.setFont (font);
        g.drawText (text, juce::Rectangle<float> (0, 10, W, H), juce::Justification::centred, false);
    }

    inline void width (juce::Graphics& g, const State& s)
    {
        const auto c = W / 2, y = H - 14;
        const int n = 31;
        const auto spread = s.amount * juce::MathConstants<float>::pi * 0.47f;

        for (int i = 0; i < n; ++i)
        {
            const auto u = i / (float) (n - 1) * 2 - 1;
            const auto q = u * spread - juce::MathConstants<float>::halfPi;
            const auto r = 100.0f + 76.0f * (0.5f + 0.5f * (float) std::sin (s.time * 3 + i * 1.7)) * (1 - 0.35f * std::abs (u));
            juce::Path p;
            p.startNewSubPath (c + 34 * std::cos (q), y + 34 * std::sin (q));
            p.lineTo (c + r * std::cos (q), y + r * std::sin (q));
            stroke (g, p, i == 15 ? juce::Colours::white : violet, 5.0f);
        }
    }

    inline void distortion (juce::Graphics& g, const State& s)
    {
        const auto gain = 1.0 + s.amount * s.amount * 16.0;
        const auto curveAt = [gain] (double u) { return std::tanh (u * gain) / std::tanh (gain); };
        std::vector<juce::Point<float>> pts;

        for (int i = 0; i <= 120; ++i)
            pts.push_back ({ 40 + i / 120.0f * (W - 80), (float) (H / 2 - curveAt (i / 60.0 - 1) * (H / 2 - 24)) });

        juce::Path diagonal;
        diagonal.startNewSubPath (40, H - 24);
        diagonal.lineTo (W - 40, 24);
        stroke (g, diagonal, grey, 6.0f);
        stroke (g, polyline (pts), violet, 18.0f);

        const auto e = 0.62 * std::sin (s.time * 2.6);
        const auto bx = (float) (W / 2 + e * (W / 2 - 40)), by = (float) (H / 2 - curveAt (e) * (H / 2 - 24));
        g.setColour (juce::Colours::white);
        g.fillEllipse (bx - 12, by - 12, 24, 24);
    }

    inline void bitcrusher (juce::Graphics& g, const State& s)
    {
        const auto step = (float) juce::jmax (3, juce::roundToInt (4 + s.amount * 26));
        const auto R = 92.0f, levels = 9.0f - s.amount * 6.0f;

        for (auto x = W / 2 - R - step; x < W / 2 + R; x += step)
            for (auto y = H / 2 - R - step; y < H / 2 + R; y += step)
            {
                const auto dx = x + step / 2 - W / 2, dy = y + step / 2 - H / 2;

                if (std::hypot (dx, dy) >= R)
                    continue;

                const auto l = std::round ((0.5f - dx / R * 0.35f - dy / R * 0.45f) * levels) / levels;
                g.setColour (l > 0.75f ? juce::Colours::white : l > 0.5f ? juce::Colour (0xffa87bff) : l > 0.28f ? violet : violetDeep);
                g.fillRect (x, y, step - 1.2f, step - 1.2f);
            }
    }

    inline void halftime (juce::Graphics& g, const State& s)
    {
        const float widths[] = { 0.3f, 0.15f, 0.4f, 0.15f };
        const auto L = W - 40;

        for (int r = 0; r < 2; ++r)
        {
            auto x = 20.0f;
            const auto y = r ? 112.0f : 26.0f, h = r ? 86.0f : 70.0f, L2 = r ? L * 2 : L;
            {
                juce::Graphics::ScopedSaveState save (g);
                juce::Path clip;
                clip.addRoundedRectangle (20, y, L, h, 10);
                g.reduceClipRegion (clip);

                for (int k = 0; k < 2; ++k)
                    for (int i = 0; i < 4; ++i)
                    {
                        if (x < W - 20)
                            bar (g, x, y, widths[i] * L2 / 2 - 4, h,
                                 r ? (i % 2 ? violetDeep : violet) : (i % 2 ? juce::Colour (0xff4a4a51) : paper), 6);
                        x += widths[i] * L2 / 2;
                    }
            }

            const auto u = (float) std::fmod (s.time * (r ? 0.25 : 0.5), 1.0);
            bar (g, 20 + u * L - 2, y - 6, 5, h + 12, r ? lime : juce::Colours::white, 2);
        }
    }

    inline void reverse (juce::Graphics& g, const State& s)
    {
        const auto u = 1.0f - (float) std::fmod (s.time * 0.35, 1.0);

        for (int i = 0; i < 40; ++i)
        {
            const auto rise = (i % 20) / 19.0f;
            const auto h = (H - 40) * std::pow (rise, 0.5f + s.amount * 2.2f) + 5;
            const bool on = std::abs (i / 39.0f - u) < 0.02f;
            bar (g, 20 + i * 8.6f, H - 16 - h, 5.6f, h, on ? lime : i < u * 39 ? violet : paper);
        }
    }

    // value = demi-tons (-24..24) ; l'escalier en montre ±12.
    inline void pitch (juce::Graphics& g, const State& s)
    {
        const auto st = juce::roundToInt (s.value);
        const auto shown = juce::jlimit (-12, 12, st);

        for (int i = -12; i <= 12; ++i)
        {
            const auto x = W / 2 + i * 14 - 5;
            const bool on = i == shown && i != 0;
            const bool lit = i > 0 ? i <= st : (i >= st && i < 0);
            const auto h = 12.0f + std::abs (i) * 7.0f;
            bar (g, x, i >= 0 ? H / 2 - h : H / 2, 10, i == 0 ? 0 : h, on ? lime : lit ? violet : grey, 3);
        }

        bar (g, W / 2 - 5, H / 2 - 24, 10, 48, juce::Colours::white, 3);
    }

    inline void granular (juce::Graphics& g, const State& s)
    {
        for (int i = 0; i < 150; ++i)
        {
            const auto life = std::fmod (s.time * 0.5 + rnd (i), 1.0);
            const auto cycle = std::floor (s.time * 0.5 + rnd (i));
            const auto x = (float) (W / 2 + (rnd (i + cycle * 7) - 0.5) * (60 + s.amount * 330));
            const auto y = (float) (H / 2 + (rnd (i * 3 + cycle) - 0.5) * (30 + s.amount * 200));
            const auto r = (float) juce::jmax (0.0, (1.5 + rnd (i * 5) * 7) * std::sin (life * juce::MathConstants<double>::pi));
            g.setColour ((i % 9 == 0 ? juce::Colours::white : i % 2 ? violet : violetLight).withAlpha (0.9f));
            g.fillEllipse (x - r, y - r, 2 * r, 2 * r);
        }
    }

    inline void splinter (juce::Graphics& g, const State& s)
    {
        const auto current = s.beat >= 0 ? s.beat % 16 : (int) std::fmod (s.time * 4, 16.0);
        g.setFont (s.font.withHeight (20.0f));

        for (int i = 0; i < 16; ++i)
        {
            const auto x = 22 + (i % 8) * 42.5f, y = 24.0f + (i / 8) * 88.0f;
            const bool moved = rnd (i + 9) < s.amount;
            const auto slice = moved ? (int) (rnd (i + 40) * 16) : i;
            bar (g, x, y, 37, 76, i == current ? lime : moved ? violet : paper, 7);
            g.setColour (moved && i != current ? juce::Colours::white : ink);
            g.drawText (juce::String (slice + 1), juce::Rectangle<float> (x, y, 37, 80), juce::Justification::centred, false);
        }
    }

    // Bobine du X de The Mix (rendu 3D du projet). Elle tourne, de plus en plus de travers avec Wear.
    // phase = angle cumulé par l'appelant (vitesse qui fluctue avec Wear).
    inline void lofi (juce::Graphics& g, const State& s, const juce::Image& reel, float phase)
    {
        if (! reel.isValid())
            return;

        const auto size = 204.0f * 1.04f;
        const auto wobble = s.amount * 0.035f * (float) std::sin (s.time * 1.7);
        const auto scale = size / (float) reel.getWidth();
        const auto t = juce::AffineTransform::translation (-reel.getWidth() * 0.5f, -reel.getHeight() * 0.5f)
                           .rotated (phase)
                           .scaled (scale * (1.0f + wobble), scale * (1.0f - wobble))
                           .translated (W / 2 + s.amount * 3.0f * (float) std::sin (s.time * 5.3), H / 2 + 2);
        g.drawImageTransformed (reel, t);
    }

    inline void mutation (juce::Graphics& g, const State& s)
    {
        const auto gene = [] (int generation, int i)
        {
            auto v = rnd (i + 5);

            for (int k = 1; k <= generation; ++k)
            {
                const auto p = (int) (rnd (k * 3.3) * 16), q = (int) (rnd (k * 7.7) * 16);

                if (i == p || i == q)
                    v = rnd (i + k * 31);
            }

            return v;
        };

        const auto g0 = (int) std::floor (s.time * 0.5);

        for (int r = 0; r < 4; ++r)
        {
            const auto generation = g0 % 40 + r;

            for (int i = 0; i < 16; ++i)
            {
                const auto v = gene (generation, i);
                const bool mutated = generation > 0 && v != gene (generation - 1, i) && r == 3;
                const auto c = mutated ? lime
                             : v < s.amount * 0.8 ? (v < s.amount * 0.4 ? violet : violetLight)
                                                  : juce::Colours::white.withAlpha (0.1f);
                bar (g, 20 + i * 21.4f, 22.0f + r * 44.0f, 17, 36, c, 4);
            }
        }
    }
}
