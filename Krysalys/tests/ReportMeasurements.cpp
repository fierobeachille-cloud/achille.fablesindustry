// Mesures du rapport technique (brief v9 §14) : rendu hors ligne du plugin, graphiques et tableaux générés.
// Test caché, lancé à la demande :
//   Tests.exe "[.report]"   -> docs/rapport/figures/*.png et docs/rapport/mesures-generees.md
//   set CHRYSALIS_REPORT_DIR=...  -> pour choisir le dossier (défaut : docs/rapport du dépôt)
// Méthode : chaque effet est mesuré seul (les autres éteints, Dry / Wet 100 %), à 48 kHz, blocs de 512.

#include "helpers/AudioTestHelpers.h"
#include "PluginEditor.h"
#include "dsp/modules/Distortion.h"

#include <catch2/catch_test_macros.hpp>

#include <complex>

using namespace TestAudio;

namespace
{
    // Texte accentué (UTF-8) : juce::String (const char*) le lirait comme de l'ASCII.
    juce::String operator""_u (const char* text, size_t length) { return juce::String::fromUTF8 (text, (int) length); }

    constexpr double rate = 48000.0;
    constexpr int fftOrder = 14;
    constexpr int fftSize = 1 << fftOrder;

    juce::File reportFolder()
    {
        const auto dirFromEnv = juce::SystemStats::getEnvironmentVariable ("CHRYSALIS_REPORT_DIR", {});

        if (dirFromEnv.isNotEmpty())
            return juce::File (dirFromEnv);

        // Dossier docs/rapport du dépôt (le test tourne depuis la racine ou depuis build/).
        auto dir = juce::File::getCurrentWorkingDirectory();

        for (int i = 0; i < 4 && ! dir.getChildFile ("docs").isDirectory(); ++i)
            dir = dir.getParentDirectory();

        return dir.getChildFile ("docs").getChildFile ("rapport");
    }

    //==============================================================================
    // Graphiques (fond clair, lisible à l'impression).
    struct Series
    {
        juce::String name;
        juce::Colour colour;
        std::vector<juce::Point<float>> points;
        bool stems = false;   // bâtons verticaux (profil d'harmoniques) au lieu d'une courbe
        float offset = 0.0f;  // décalage horizontal des bâtons, pour ne pas cacher les autres séries
    };

    juce::String tickText (float value, bool logX)
    {
        if (logX && value >= 1000.0f)
            return juce::String (value / 1000.0f, value < 10000.0f && std::fmod (value, 1000.0f) != 0.0f ? 1 : 0) + "k";

        return std::abs (value - std::round (value)) < 1.0e-3f ? juce::String ((int) std::round (value)) : juce::String (value, 1);
    }

    void writeChart (const juce::File& file, const juce::String& title, const std::vector<Series>& series, bool logX,
                     juce::Range<float> xRange, juce::Range<float> yRange, const juce::String& xLabel, const juce::String& yLabel,
                     const std::vector<float>& xTicks, const std::vector<float>& yTicks, int height = 680)
    {
        constexpr int width = 1200;
        juce::Image image (juce::Image::RGB, width, height, true, juce::SoftwareImageType());
        juce::Graphics g (image);
        g.fillAll (juce::Colours::white);

        const juce::Rectangle<float> plot (90.0f, 60.0f, (float) width - 300.0f, (float) height - 130.0f);
        auto toX = [&] (float x)
        {
            const auto t = logX ? std::log (x / xRange.getStart()) / std::log (xRange.getEnd() / xRange.getStart())
                                : (x - xRange.getStart()) / xRange.getLength();
            return plot.getX() + t * plot.getWidth();
        };
        auto toY = [&] (float y) { return plot.getBottom() - (y - yRange.getStart()) / yRange.getLength() * plot.getHeight(); };

        g.setColour (juce::Colours::black);
        g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
        g.drawText (title, 20, 14, width - 40, 30, juce::Justification::centredLeft);

        g.setFont (juce::FontOptions (15.0f));

        for (auto x : xTicks)
        {
            g.setColour (juce::Colour (0xffe2e2e2));
            g.drawVerticalLine (juce::roundToInt (toX (x)), plot.getY(), plot.getBottom());
            g.setColour (juce::Colour (0xff555555));
            g.drawText (tickText (x, logX), juce::Rectangle<float> (toX (x) - 40.0f, plot.getBottom() + 6.0f, 80.0f, 20.0f), juce::Justification::centred);
        }

        for (auto y : yTicks)
        {
            g.setColour (y == 0.0f ? juce::Colour (0xffb0b0b0) : juce::Colour (0xffe2e2e2));
            g.drawHorizontalLine (juce::roundToInt (toY (y)), plot.getX(), plot.getRight());
            g.setColour (juce::Colour (0xff555555));
            g.drawText (tickText (y, false), juce::Rectangle<float> (plot.getX() - 70.0f, toY (y) - 10.0f, 62.0f, 20.0f), juce::Justification::centredRight);
        }

        g.setColour (juce::Colour (0xff333333));
        g.drawRect (plot, 1.0f);
        g.drawText (xLabel, juce::Rectangle<float> (plot.getX(), plot.getBottom() + 30.0f, plot.getWidth(), 22.0f), juce::Justification::centred);
        g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, 24.0f, plot.getCentreY()));
        g.drawText (yLabel, juce::Rectangle<float> (24.0f - 150.0f, plot.getCentreY() - 11.0f, 300.0f, 22.0f), juce::Justification::centred);
        g.addTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::halfPi, 24.0f, plot.getCentreY()));

        {
            juce::Graphics::ScopedSaveState state (g);
            g.reduceClipRegion (plot.toNearestInt());

            for (const auto& s : series)
            {
                g.setColour (s.colour);

                if (s.stems)
                {
                    for (const auto& p : s.points)
                    {
                        if (! std::isfinite (p.y) || p.y < yRange.getStart())
                            continue;

                        const auto x = toX (p.x + s.offset);
                        g.drawLine (x, plot.getBottom(), x, toY (p.y), 4.0f);
                        g.fillEllipse (x - 4.0f, toY (p.y) - 4.0f, 8.0f, 8.0f);
                    }

                    continue;
                }

                juce::Path path;
                bool started = false;

                for (const auto& p : s.points)
                {
                    if (! std::isfinite (p.y) || p.x < xRange.getStart() || p.x > xRange.getEnd())
                        continue;

                    const juce::Point<float> q (toX (p.x), toY (juce::jlimit (yRange.getStart() - 1000.0f, yRange.getEnd() + 1000.0f, p.y)));
                    started ? path.lineTo (q) : path.startNewSubPath (q);
                    started = true;
                }

                g.strokePath (path, juce::PathStrokeType (2.2f));
            }
        }

        // Légende.
        auto legend = juce::Rectangle<float> (plot.getRight() + 24.0f, plot.getY(), 180.0f, 24.0f);

        for (const auto& s : series)
        {
            g.setColour (s.colour);
            g.fillRect (legend.getX(), legend.getCentreY() - 2.0f, 26.0f, 4.0f);
            g.setColour (juce::Colours::black);
            g.drawText (s.name, legend.withTrimmedLeft (34.0f), juce::Justification::centredLeft, true);
            legend.translate (0.0f, 26.0f);
        }

        file.getParentDirectory().createDirectory();
        file.deleteFile();
        juce::FileOutputStream out (file);
        REQUIRE (juce::PNGImageFormat().writeImageToStream (image, out));
    }

    const juce::Colour palette[] { juce::Colour (0xff1f77b4), juce::Colour (0xffd62728), juce::Colour (0xff2ca02c),
                                   juce::Colour (0xffff7f0e), juce::Colour (0xff9467bd), juce::Colour (0xff8c564b),
                                   juce::Colour (0xffe377c2), juce::Colour (0xff17becf) };

    std::vector<float> logTicks() { return { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 }; }

    //==============================================================================
    // Rendu hors ligne.
    std::unique_ptr<ChrysalisProcessor> solo (const juce::String& moduleId, int mode = -1)
    {
        auto p = makeProcessor (rate, defaultBlock);
        const auto index = p->getRack().indexOf (moduleId);
        set (*p, moduleId + "_on", 1.0f);

        if (mode >= 0)
            p->selectMode (index, mode);

        return p;
    }

    // Sortie (canal gauche, ou les deux) pour une entrée donnée (même signal sur les deux canaux).
    std::vector<float> render (ChrysalisProcessor& p, const std::vector<float>& input, std::vector<float>* right = nullptr)
    {
        std::vector<float> out;
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;

        for (size_t start = 0; start < input.size(); start += (size_t) defaultBlock)
        {
            const auto n = (int) juce::jmin ((size_t) defaultBlock, input.size() - start);
            buffer.setSize (2, n, false, false, true);

            for (int i = 0; i < n; ++i)
            {
                buffer.setSample (0, i, input[start + (size_t) i]);
                buffer.setSample (1, i, input[start + (size_t) i]);
            }

            p.processBlock (buffer, midi);

            for (int i = 0; i < n; ++i)
            {
                out.push_back (buffer.getSample (0, i));

                if (right != nullptr)
                    right->push_back (buffer.getSample (1, i));
            }
        }

        return out;
    }

    std::vector<float> sine (double frequency, float amplitude, double seconds)
    {
        std::vector<float> s ((size_t) (seconds * rate));

        for (size_t i = 0; i < s.size(); ++i)
            s[i] = amplitude * (float) std::sin (juce::MathConstants<double>::twoPi * frequency * (double) i / rate);

        return s;
    }

    // Spectre complexe d'un bloc (fenêtre optionnelle Blackman-Harris).
    std::vector<std::complex<float>> spectrum (const std::vector<float>& signal, size_t start, bool window)
    {
        juce::dsp::FFT fft (fftOrder);
        std::vector<juce::dsp::Complex<float>> in ((size_t) fftSize), out ((size_t) fftSize);

        for (int i = 0; i < fftSize; ++i)
        {
            auto w = 1.0f;

            if (window)
            {
                const auto t = juce::MathConstants<float>::twoPi * (float) i / (float) (fftSize - 1);
                w = 0.35875f - 0.48829f * std::cos (t) + 0.14128f * std::cos (2.0f * t) - 0.01168f * std::cos (3.0f * t);
            }

            const auto index = start + (size_t) i;
            in[(size_t) i] = { index < signal.size() ? signal[index] * w : 0.0f, 0.0f };
        }

        fft.perform (in.data(), out.data(), false);
        return { out.begin(), out.end() };
    }

    float binFrequency (int bin) { return (float) (bin * rate / fftSize); }

    // Réponse en fréquence (amplitude dB, phase degrés) d'un module seul, par sa réponse impulsionnelle,
    // latence du plugin retirée de la phase.
    void frequencyResponse (ChrysalisProcessor& p, std::vector<juce::Point<float>>& magnitude, std::vector<juce::Point<float>>& phase)
    {
        // Mise en route (lissages), puis impulsion.
        render (p, std::vector<float> ((size_t) (rate * 0.5), 0.0f));
        std::vector<float> impulse ((size_t) fftSize, 0.0f);
        impulse[0] = 1.0f;
        const auto ir = render (p, impulse);
        const auto latency = p.getLatencySamples();
        const auto spec = spectrum (ir, 0, false);

        for (int bin = 1; bin < fftSize / 2; ++bin)
        {
            const auto f = binFrequency (bin);

            if (f < 15.0f || (bin > 64 && bin % 8 != 0))
                continue;

            const auto value = spec[(size_t) bin] * std::polar (1.0f, juce::MathConstants<float>::twoPi * f * (float) latency / (float) rate);
            magnitude.push_back ({ f, juce::Decibels::gainToDecibels (std::abs (value), -200.0f) });
            phase.push_back ({ f, juce::radiansToDegrees (std::arg (value)) });
        }
    }

    struct Harmonics
    {
        float thdPercent = 0.0f;
        float aliasingDb = -200.0f;
        std::vector<juce::Point<float>> spectrumDb;
    };

    // THD (harmoniques 2 à 10 / fondamentale) et repliement (énergie hors harmoniques, relative à la fondamentale).
    Harmonics analyse (const std::vector<float>& out, double f0)
    {
        Harmonics h;
        const auto spec = spectrum (out, out.size() - (size_t) fftSize, true);
        const auto nyquist = rate * 0.5;
        auto power = [&] (int bin) { return std::norm (spec[(size_t) bin]); };
        auto bandPower = [&] (double f)
        {
            const auto centre = (int) std::round (f * fftSize / rate);
            double sum = 0.0;

            for (int b = juce::jmax (1, centre - 4); b <= juce::jmin (fftSize / 2 - 1, centre + 4); ++b)
                sum += power (b);

            return sum;
        };

        const auto fundamental = bandPower (f0);
        double harmonics = 0.0;

        for (int k = 2; k <= 10 && k * f0 < nyquist; ++k)
            harmonics += bandPower (k * f0);

        h.thdPercent = (float) (100.0 * std::sqrt (harmonics / juce::jmax (1.0e-30, fundamental)));

        // Repliement : tout ce qui n'est ni une harmonique (sous Nyquist) ni le continu.
        double aliasing = 0.0;

        for (int b = (int) (30.0 * fftSize / rate); b < fftSize / 2; ++b)
        {
            const auto f = (double) b * rate / fftSize;
            const auto k = std::round (f / f0);
            const bool nearHarmonic = k >= 1.0 && std::abs (f - k * f0) < 6.0 * rate / fftSize;

            if (! nearHarmonic)
                aliasing += power (b);
        }

        h.aliasingDb = (float) (10.0 * std::log10 (juce::jmax (1.0e-30, aliasing) / juce::jmax (1.0e-30, fundamental)));

        // Profil : niveau de chaque harmonique (1 à 20) relatif à la fondamentale.
        for (int k = 1; k <= 20 && k * f0 < nyquist; ++k)
            h.spectrumDb.push_back ({ (float) k, (float) (10.0 * std::log10 (juce::jmax (1.0e-30, bandPower (k * f0)) / juce::jmax (1.0e-30, fundamental))) });

        return h;
    }

    // Perte de niveau en sommation mono : signal riche identique sur L et R, niveau de (L + R) / 2 comparé au
    // niveau moyen des deux canaux.
    float monoLossDb (ChrysalisProcessor& p)
    {
        std::vector<float> input ((size_t) (rate * 4.0));
        juce::Random random (7);
        double phases[4] {};
        const double freqs[4] { 110.0, 164.8, 220.0, 329.6 };

        for (auto& x : input)
        {
            float v = 0.0f;

            for (int n = 0; n < 4; ++n)
            {
                phases[n] += freqs[n] / rate;
                v += (float) (2.0 * (phases[n] - std::floor (phases[n])) - 1.0) * 0.12f;
            }

            x = v + 0.02f * (random.nextFloat() * 2.0f - 1.0f);
        }

        std::vector<float> right;
        const auto left = render (p, input, &right);
        double stereo = 0.0, mono = 0.0;

        for (size_t i = input.size() / 2; i < input.size(); ++i)
        {
            stereo += 0.5 * (left[i] * left[i] + right[i] * right[i]);
            const auto m = 0.5 * (left[i] + right[i]);
            mono += m * m;
        }

        return (float) (10.0 * std::log10 (mono / juce::jmax (1.0e-30, stereo)));
    }

    float percentOfCore (ChrysalisProcessor& p)
    {
        juce::AudioBuffer<float> buffer (2, 256);
        juce::MidiBuffer midi;
        double phase = 0.0, seconds = 0.0;
        const auto blocks = (int) (8.0 * rate / 256.0);

        for (int b = 0; b < 200 + blocks; ++b)
        {
            for (int i = 0; i < 256; ++i)
            {
                phase += 261.63 / rate;
                phase -= std::floor (phase);
                buffer.setSample (0, i, (float) (0.3 * (2.0 * phase - 1.0)));
                buffer.setSample (1, i, (float) (0.24 * (2.0 * phase - 1.0)));
            }

            const auto start = juce::Time::getHighResolutionTicks();
            p.processBlock (buffer, midi);

            if (b >= 200)
                seconds += juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start);
        }

        return (float) (100.0 * seconds / (blocks * 256.0 / rate));
    }

    juce::String figure (const juce::String& file, const juce::String& caption)
    {
        return "![" + caption + "](figures/" + file + ")\n\n*" + caption + "*\n\n";
    }

    juce::String formatValue (juce::RangedAudioParameter& p, float value)
    {
        return p.getText (p.convertTo0to1 (value), 32);
    }
}

TEST_CASE ("Mesures et figures du rapport technique", "[.report]")
{
    const auto folder = reportFolder();
    const auto figures = folder.getChildFile ("figures");
    figures.createDirectory();
    juce::String md;

    md << "# Mesures générées (rapport technique)\n\n"
       << "Généré par `Tests.exe \"[.report]\"` (tests/ReportMeasurements.cpp) le "
       << juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M") << ", version " << CHRYSALIS_VERSION
       << ". 48 kHz, chaque effet seul (les autres éteints), Dry / Wet global 100 %, bypass coupé.\n\n";

    auto reference = makeProcessor (rate, defaultBlock);
    const auto& modules = reference->getRack().getModules();

    //==============================================================================
    // Latence.
    md << "## Latence\n\n| Module | 44,1 kHz | 48 kHz | 96 kHz |\n|---|---|---|---|\n";

    for (size_t m = 0; m < modules.size(); ++m)
    {
        md << "| " << modules[m]->getInfo().name;

        for (const auto sr : { 44100.0, 48000.0, 96000.0 })
        {
            auto p = makeProcessor (sr, 512);
            md << " | " << p->getRack().getModules()[m]->getLatencySamples() << " éch.";
        }

        md << " |\n";
    }

    md << "| **Plugin (fixe, tous modules)**";

    for (const auto sr : { 44100.0, 48000.0, 96000.0 })
    {
        auto p = makeProcessor (sr, 512);
        md << " | **" << p->getLatencySamples() << " éch. (" << juce::String (1000.0 * p->getLatencySamples() / sr, 2) << " ms)**";
    }

    md << " |\n\n";

    //==============================================================================
    // Paramètres et modes de chaque module (générés depuis le code).
    md << "## Paramètres (générés depuis le code)\n\n";

    for (const auto& module : modules)
    {
        const auto& info = module->getInfo();
        md << "### " << info.name << " (`" << info.id << "_*`)\n\n| Paramètre | Id | Plage | Courbe | Défaut |\n|---|---|---|---|---|\n";

        for (auto* parameter : reference->getParameters())
        {
            auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter);

            if (ranged == nullptr || ! ranged->getParameterID().startsWith (info.id + "_"))
                continue;

            const auto& range = ranged->getNormalisableRange();
            juce::String span, curve;

            if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (ranged))
            {
                span = choice->choices.joinIntoString (" / ");
                curve = "choix";
            }
            else if (dynamic_cast<juce::AudioParameterBool*> (ranged) != nullptr)
            {
                span = "off / on";
                curve = "interrupteur";
            }
            else
            {
                span = formatValue (*ranged, range.start) + " à " + formatValue (*ranged, range.end);
                curve = std::abs (range.skew - 1.0f) < 1.0e-3f ? "linéaire"_u
                                                               : "log (milieu à "_u + formatValue (*ranged, range.convertFrom0to1 (0.5f)) + ")";
            }

            md << "| " << ranged->getName (64) << " | `" << ranged->getParameterID() << "` | " << span << " | " << curve << " | "
               << ranged->getText (ranged->getDefaultValue(), 32) << " |\n";
        }

        md << "\n**Modes** (valeurs exactes posées par chaque mode) :\n\n| Mode | Réglages |\n|---|---|\n";

        for (const auto& mode : info.modes)
        {
            juce::StringArray values;

            for (const auto& [suffix, value] : mode.values)
                if (auto* parameter = reference->apvts.getParameter (info.id + "_" + suffix))
                    values.add (suffix + " = " + formatValue (*parameter, value));

            md << "| " << mode.name << " | " << values.joinIntoString (", ") << " |\n";
        }

        md << "\n";
    }

    //==============================================================================
    // Tone EQ : réponses en fréquence par mode, Shine aux extrémités, Tilt.
    md << "## Tone EQ : réponses mesurées\n\n";
    const auto eqIndex = reference->getRack().indexOf ("eq");
    const auto& eqModes = modules[(size_t) eqIndex]->getInfo().modes;
    std::vector<Series> eqMagnitude, eqPhase;

    for (int m = 0; m < (int) eqModes.size(); ++m)
    {
        auto p = solo ("eq", m);
        Series mag { eqModes[(size_t) m].name, palette[m] }, ph { eqModes[(size_t) m].name, palette[m] };
        frequencyResponse (*p, mag.points, ph.points);
        eqMagnitude.push_back (mag);
        eqPhase.push_back (ph);
    }

    writeChart (figures.getChildFile ("eq-modes-amplitude.png"), "Tone EQ - amplitude par mode (Shine 50 %)", eqMagnitude, true,
                { 20.0f, 20000.0f }, { -36.0f, 18.0f }, "Fréquence (Hz)"_u, "Gain (dB)", logTicks(), { -36, -24, -12, 0, 12, 18 });
    writeChart (figures.getChildFile ("eq-modes-phase.png"), "Tone EQ - phase par mode", eqPhase, true,
                { 20.0f, 20000.0f }, { -180.0f, 180.0f }, "Fréquence (Hz)"_u, "Phase (degrés)"_u, logTicks(), { -180, -90, 0, 90, 180 });
    md << figure ("eq-modes-amplitude.png", "Tone EQ : amplitude de chaque mode") << figure ("eq-modes-phase.png", "Tone EQ : phase de chaque mode (latence retirée)"_u);

    std::vector<Series> shine;

    for (const auto& [value, colour] : { std::pair { 0.0f, palette[0] }, std::pair { 50.0f, palette[2] }, std::pair { 100.0f, palette[1] } })
    {
        auto p = solo ("eq", 1);  // Warm
        set (*p, "eq_macro", value);
        Series mag { "Shine " + juce::String ((int) value) + " %", colour }, ph;
        frequencyResponse (*p, mag.points, ph.points);
        shine.push_back (mag);
    }

    writeChart (figures.getChildFile ("eq-shine.png"), "Tone EQ (mode Warm) - macro Shine 0 / 50 / 100 %", shine, true,
                { 20.0f, 20000.0f }, { -36.0f, 24.0f }, "Fréquence (Hz)"_u, "Gain (dB)", logTicks(), { -36, -24, -12, 0, 12, 24 });
    md << figure ("eq-shine.png", "Tone EQ : macro Shine aux extrémités"_u);

    // Pente du filtre (v12) : passe-bas vers 1 kHz, 12 puis 24 dB/oct.
    std::vector<Series> slopes;

    for (const auto& [value, colour, label] : { std::tuple { 0.0f, palette[0], "12 dB/oct" }, std::tuple { 1.0f, palette[1], "24 dB/oct" } })
    {
        auto p = solo ("eq");
        set (*p, "eq_filter", -60.0f);
        set (*p, "eq_slope", value);
        Series mag { label, colour }, ph;
        frequencyResponse (*p, mag.points, ph.points);
        slopes.push_back (mag);
    }

    writeChart (figures.getChildFile ("eq-pente.png"), "Tone EQ - filtre passe-bas (Filter -60), pente 12 / 24 dB/oct", slopes, true,
                { 20.0f, 20000.0f }, { -72.0f, 6.0f }, "Fréquence (Hz)"_u, "Gain (dB)", logTicks(), { -72, -60, -48, -36, -24, -12, 0 });
    md << figure ("eq-pente.png", "Tone EQ : pente du filtre, 12 et 24 dB/oct (sans bosse en 24)"_u);

    std::vector<Series> tilt;
    float pivotGain = 0.0f;

    for (const auto& [value, colour] : { std::pair { -6.0f, palette[0] }, std::pair { 6.0f, palette[1] } })
    {
        auto p = solo ("eq");
        set (*p, "eq_tilt", value);
        Series mag { "Tilt " + juce::String ((int) value) + " dB", colour }, ph;
        frequencyResponse (*p, mag.points, ph.points);

        for (const auto& point : mag.points)
            if (std::abs (point.x - 1000.0f) < 2.0f)
                pivotGain = point.y;

        tilt.push_back (mag);
    }

    writeChart (figures.getChildFile ("eq-tilt.png"), "Tone EQ - Tilt -6 / +6 dB (pivot 1 kHz)", tilt, true,
                { 20.0f, 20000.0f }, { -6.0f, 6.0f }, "Fréquence (Hz)"_u, "Gain (dB)", logTicks(), { -6, -3, 0, 3, 6 });
    md << figure ("eq-tilt.png", "Tone EQ : Tilt (pivot mesuré : "_u + juce::String (pivotGain, 2) + " dB à 1 kHz pour +6 dB)");

    //==============================================================================
    // Vintage Phaser : creux figés (Depth 0) au centre et aux deux bouts du balayage du mode Vintage (± 1,75 octave).
    md << "## Vintage Phaser : creux mesurés\n\n";

    for (const auto& [stagesIndex, label, file] : { std::tuple { 0, "4 stages", "phaser-creux-4.png" }, std::tuple { 2, "8 stages", "phaser-creux-8.png" } })
    {
        std::vector<Series> notches;
        int colour = 0;

        for (const auto [centre, name] : { std::pair { 208.0f, "bas du balayage (208 Hz)" }, std::pair { 700.0f, "centre (700 Hz)" },
                                           std::pair { 2354.0f, "haut du balayage (2,35 kHz)" } })
        {
            auto p = solo ("phaser", 0);
            set (*p, "phaser_stages", (float) stagesIndex);
            set (*p, "phaser_depth", 0.0f);
            set (*p, "phaser_center", centre);
            Series mag { juce::String::fromUTF8 (name), palette[colour++] }, ph;
            frequencyResponse (*p, mag.points, ph.points);
            notches.push_back (mag);
        }

        writeChart (figures.getChildFile (file), juce::String ("Vintage Phaser - ") + label + ", Feedback +30 %, Mix 50 %, LFO figé", notches, true,
                    { 20.0f, 20000.0f }, { -36.0f, 6.0f }, "Fréquence (Hz)"_u, "Gain (dB)", logTicks(), { -36, -30, -24, -18, -12, -6, 0, 6 });
        md << figure (file, "Vintage Phaser, "_u + label + " : creux aux deux bouts et au centre du balayage");
    }

    //==============================================================================
    // Hyper Chorus : réponse impulsionnelle gauche / droite (une prise de vue, les retards bougent ensuite).
    md << "## Hyper Chorus : voix\n\n";

    for (const auto& [mode, file] : { std::pair { 0, "chorus-impulsion-classic.png" }, std::pair { 1, "chorus-impulsion-lush.png" } })
    {
        auto p = solo ("chorus", mode);
        set (*p, "chorus_mix", 100.0f);
        render (*p, std::vector<float> ((size_t) (rate * 0.5), 0.0f));
        std::vector<float> impulse ((size_t) (rate * 0.04), 0.0f), right;
        impulse[0] = 1.0f;
        const auto left = render (*p, impulse, &right);
        const auto latency = p->getLatencySamples();
        Series l { "Gauche", palette[0] }, r { "Droite", palette[1] };

        for (size_t i = (size_t) latency; i < left.size(); ++i)
        {
            const auto t = (float) (1000.0 * (double) (i - (size_t) latency) / rate);
            l.points.push_back ({ t, left[i] });
            r.points.push_back ({ t, -right[i] });
        }

        const auto& name = modules[(size_t) reference->getRack().indexOf ("chorus")]->getInfo().modes[(size_t) mode].name;
        writeChart (figures.getChildFile (file), "Hyper Chorus " + name + " - impulsion (gauche en haut, droite en bas, Mix 100 %)", { l, r }, false,
                    { 0.0f, 40.0f }, { -0.5f, 0.5f }, "Temps (ms)", "Amplitude", { 0, 5, 10, 15, 20, 25, 30, 35, 40 }, { -0.5f, -0.25f, 0, 0.25f, 0.5f });
        md << figure (file, "Hyper Chorus "_u + name + " : chaque pic est une voix (retard et gain du moment), droite inversée pour la lisibilité");
    }

    //==============================================================================
    // HalfTime : enveloppe d'une suite de notes (une par temps à 120 BPM) avant et après, LOOP 1/4.
    // Delay : réponse impulsionnelle gauche / droite (Digital, Ping-Pong, Tape), 1/8 à 120 BPM.
    md << "## Delay : échos\n\n";

    for (const auto& [mode, file] : { std::pair { 0, "delay-impulsion-digital.png" }, std::pair { 3, "delay-impulsion-pingpong.png" },
                                      std::pair { 2, "delay-impulsion-tape.png" } })
    {
        auto p = solo ("delay", mode);
        set (*p, "delay_mix", 100.0f);
        set (*p, "delay_division", 1.0f);  // 1/8 = 0,25 s
        render (*p, std::vector<float> ((size_t) (rate * 0.5), 0.0f));
        std::vector<float> impulse ((size_t) (rate * 1.6), 0.0f), right;
        impulse[0] = 1.0f;
        const auto left = render (*p, impulse, &right);
        const auto latency = (size_t) p->getLatencySamples();
        Series l { "Gauche", palette[0] }, r { "Droite (inversée)"_u, palette[1] };

        for (size_t i = latency; i < left.size(); i += 4)
        {
            const auto t = (float) ((double) (i - latency) / rate);
            l.points.push_back ({ t, left[i] });
            r.points.push_back ({ t, -right[i] });
        }

        const auto& name = modules[(size_t) reference->getRack().indexOf ("delay")]->getInfo().modes[(size_t) mode].name;
        writeChart (figures.getChildFile (file), "Delay " + name + " - impulsion, 1/8 à 120 BPM, Mix 100 %", { l, r }, false,
                    { 0.0f, 1.6f }, { -0.8f, 0.8f }, "Temps (s)", "Amplitude", { 0, 0.25f, 0.5f, 0.75f, 1.0f, 1.25f, 1.5f },
                    { -0.8f, -0.4f, 0, 0.4f, 0.8f });
        md << figure (file, "Delay "_u + name + " : un écho toutes les 0,25 s, chacun plus faible (Feedback x 0,95) et filtré");
    }

    // Reverb : courbes de décroissance (intégration inverse de Schroeder) et RT60 mesuré, par mode.
    md << "## Reverb : décroissance\n\n| Mode | Decay réglé | RT60 mesuré (-5 à -25 dB, x 3) |\n|---|---|---|\n";

    {
        const auto index = reference->getRack().indexOf ("reverb");
        const auto& info = modules[(size_t) index]->getInfo();
        std::vector<Series> curves;

        for (int m = 0; m < (int) info.modes.size(); ++m)
        {
            auto p = solo ("reverb", m);
            set (*p, "reverb_mix", 100.0f);
            render (*p, std::vector<float> ((size_t) (rate * 0.3), 0.0f));
            std::vector<float> impulse ((size_t) (rate * 12.0), 0.0f), right;
            impulse[0] = 1.0f;
            const auto left = render (*p, impulse, &right);

            std::vector<double> remaining (left.size());
            double sum = 0.0;

            for (size_t i = left.size(); i-- > 0;)
                remaining[i] = (sum += (double) left[i] * left[i] + (double) right[i] * right[i]);

            Series curve { info.modes[(size_t) m].name, palette[m % 8] };
            double t5 = -1.0, t25 = -1.0;

            for (size_t i = 0; i < remaining.size(); ++i)
            {
                const auto db = 10.0 * std::log10 (remaining[i] / remaining.front() + 1.0e-30);

                if (t5 < 0.0 && db <= -5.0)
                    t5 = (double) i / rate;

                if (t25 < 0.0 && db <= -25.0)
                    t25 = (double) i / rate;

                if (i % 480 == 0)
                    curve.points.push_back ({ (float) ((double) i / rate), (float) juce::jmax (-90.0, db) });
            }

            curves.push_back (curve);
            const auto decay = p->apvts.getRawParameterValue ("reverb_decay")->load();
            md << "| " << info.modes[(size_t) m].name << " | " << juce::String (decay, 1) << " s | "
               << (t25 > t5 && t5 >= 0.0 ? juce::String ((t25 - t5) * 3.0, 2) + " s" : juce::String ("-")) << " |\n";
        }

        md << "\n";
        writeChart (figures.getChildFile ("reverb-decroissance.png"), "Reverb - énergie restante après une impulsion, par mode (Mix 100 %)"_u,
                    curves, false, { 0.0f, 12.0f }, { -90.0f, 0.0f }, "Temps (s)", "Énergie restante (dB)"_u,
                    { 0, 2, 4, 6, 8, 10, 12 }, { -90, -75, -60, -45, -30, -15, 0 });
        md << figure ("reverb-decroissance.png", "Reverb : la pente de chaque courbe donne la durée (-60 dB en « Decay » secondes)"_u);
    }

    // Flanger : peigne figé (Depth 0, Manual 1 ms, Mix 50 %) pour trois résonances.
    md << "## Flanger : peigne\n\n";

    {
        std::vector<Series> combs;
        int colour = 0;

        for (const auto feedback : { -70.0f, 0.0f, 70.0f })
        {
            auto p = solo ("flanger", 0);
            set (*p, "flanger_depth", 0.0f);
            set (*p, "flanger_manual", 1.0f);
            set (*p, "flanger_feedback", feedback);
            set (*p, "flanger_mix", 50.0f);
            Series mag { "Resonance " + juce::String ((int) feedback) + " %", palette[colour++] }, ph;
            frequencyResponse (*p, mag.points, ph.points);
            combs.push_back (mag);
        }

        writeChart (figures.getChildFile ("flanger-peigne.png"), "Flanger - peigne figé (Manual 1 ms, Mix 50 %), résonance -70 / 0 / +70 %"_u,
                    combs, true, { 20.0f, 20000.0f }, { -36.0f, 12.0f }, "Fréquence (Hz)"_u, "Gain (dB)", logTicks(), { -36, -24, -12, 0, 12 });
        md << figure ("flanger-peigne.png", "Flanger : creux à 500 Hz, 1,5 kHz, 2,5 kHz... ; la résonance creuse les creux et lève les pics (négative : décalés d'une demi-période)"_u);
    }

    // Modulation : gain du Tremolo (entrée constante) sur 1 s à 2 Hz (Free), par forme d'onde.
    md << "## Modulation : formes d'onde\n\n";

    {
        std::vector<Series> curves;
        const char* names[] { "Sine", "Triangle", "Square", "Saw", "Random" };

        for (int shape = 0; shape < 5; ++shape)
        {
            auto p = solo ("modulation", 0);
            set (*p, "modulation_sync", 0.0f);
            set (*p, "modulation_rate", 2.0f);
            set (*p, "modulation_depth", 50.0f);
            set (*p, "modulation_wave", (float) shape);
            const auto latency = (size_t) p->getLatencySamples();
            const auto out = render (*p, std::vector<float> ((size_t) (rate * 1.3) + latency, 0.5f));
            Series curve { names[shape], palette[shape] };

            for (size_t i = latency + (size_t) (rate * 0.3); i < out.size(); i += 48)
                curve.points.push_back ({ (float) ((double) (i - latency) / rate - 0.3), out[i] / 0.5f });

            curves.push_back (curve);
        }

        writeChart (figures.getChildFile ("modulation-formes.png"), "Modulation (Tremolo, 2 Hz, Depth 50 %) - gain par forme d'onde"_u,
                    curves, false, { 0.0f, 1.0f }, { 0.4f, 1.05f }, "Temps (s)", "Gain", { 0, 0.25f, 0.5f, 0.75f, 1.0f },
                    { 0.5f, 0.75f, 1.0f });
        md << figure ("modulation-formes.png", "Modulation : les cinq formes du LFO (bords adoucis en 2 ms pour Square, Saw et Random)"_u);
    }

    // Bitcrusher : une sinusoïde de 200 Hz à travers trois modes (marches de bits et de cadence).
    md << "## Bitcrusher : marches\n\n";

    {
        std::vector<Series> curves;
        int colour = 0;

        for (const auto mode : { 0, 2, 3 })
        {
            auto p = solo ("bitcrusher", mode);
            set (*p, "bitcrusher_mix", 100.0f);
            set (*p, "bitcrusher_tone", 20000.0f);
            std::vector<float> sine ((size_t) (rate * 0.2));

            for (size_t i = 0; i < sine.size(); ++i)
                sine[i] = 0.8f * (float) std::sin (juce::MathConstants<double>::twoPi * 200.0 * (double) i / rate);

            const auto out = render (*p, sine);
            const auto& name = modules[(size_t) reference->getRack().indexOf ("bitcrusher")]->getInfo().modes[(size_t) mode].name;
            Series curve { name, palette[colour++] };
            const auto start = (size_t) (rate * 0.1) + (size_t) p->getLatencySamples();

            for (size_t i = start; i < start + (size_t) (rate * 0.005) && i < out.size(); ++i)
                curve.points.push_back ({ (float) ((double) (i - start) / rate * 1000.0), out[i] });

            curves.push_back (curve);
        }

        writeChart (figures.getChildFile ("bitcrusher-marches.png"), "Bitcrusher - sinus 200 Hz, 5 ms, modes Sampler / Console / Lo-Res"_u,
                    curves, false, { 0.0f, 5.0f }, { -1.0f, 1.0f }, "Temps (ms)", "Amplitude", { 0, 1, 2, 3, 4, 5 }, { -1, -0.5f, 0, 0.5f, 1 });
        md << figure ("bitcrusher-marches.png", "Bitcrusher : marches de hauteur (bits) et de durée (cadence) ; Lo-Res : 3 bits à 6 kHz"_u);
    }

    // Pumper : gain appliqué (entrée constante) sur deux noires à 120 BPM, par mode, division 1/4, sans hôte (horloge
    // interne : le premier temps tombe à 0).
    md << "## Pumper : courbes\n\n";

    {
        const auto& info = modules[(size_t) reference->getRack().indexOf ("pumper")]->getInfo();
        std::vector<Series> curves;

        for (int m = 0; m < (int) info.modes.size(); ++m)
        {
            auto p = solo ("pumper", m);
            set (*p, "pumper_mix", 100.0f);
            set (*p, "pumper_division", 2.0f);
            const auto latency = (size_t) p->getLatencySamples();
            const auto out = render (*p, std::vector<float> ((size_t) (rate * 1.0) + latency, 0.5f));
            Series curve { info.modes[(size_t) m].name, palette[m % 8] };

            for (size_t i = latency; i < out.size(); i += 48)
                curve.points.push_back ({ (float) ((double) (i - latency) / rate), out[i] / 0.5f });

            curves.push_back (curve);
        }

        writeChart (figures.getChildFile ("pumper-courbes.png"), "Pumper - gain appliqué sur deux noires (120 BPM, 1/4), par mode"_u,
                    curves, false, { 0.0f, 1.0f }, { 0.0f, 1.05f }, "Temps (s)", "Gain", { 0, 0.25f, 0.5f, 0.75f, 1.0f },
                    { 0, 0.25f, 0.5f, 0.75f, 1.0f });
        md << figure ("pumper-courbes.png", "Pumper : le volume plonge sur chaque temps puis remonte selon la courbe du mode"_u);
    }

    // Stereo Width : gain du side (L - R) par fréquence, pour chaque mode (le mid ne change jamais).
    md << "## Stereo Width : largeur par fréquence\n\n";

    {
        const auto index = reference->getRack().indexOf ("stereo");
        const auto& info = modules[(size_t) index]->getInfo();
        std::vector<Series> curves;
        std::vector<float> freqs;

        for (auto f = 25.0f; f < 20000.0f; f *= 1.25f)
            freqs.push_back (f);

        for (int m = 0; m < (int) info.modes.size(); ++m)
        {
            Series curve { info.modes[(size_t) m].name, palette[m % 8] };

            for (const auto f : freqs)
            {
                auto p = makeProcessor (rate, defaultBlock);

                for (const auto& module : p->getRack().getModules())
                    set (*p, module->getInfo().onParamId, module->getInfo().id == "stereo" ? 1.0f : 0.0f);

                p->selectMode (index, m);
                juce::AudioBuffer<float> buffer (2, defaultBlock);
                juce::MidiBuffer midi;
                double phase = 0.0, sideIn = 0.0, sideOut = 0.0;

                for (int b = 0; b < blocksFor (0.4); ++b)
                {
                    for (int i = 0; i < defaultBlock; ++i)
                    {
                        const auto x = (float) (0.25 * std::sin (juce::MathConstants<double>::twoPi * f * phase / rate));
                        phase += 1.0;
                        buffer.setSample (0, i, x);   // side pur : gauche = x, droite = -x
                        buffer.setSample (1, i, -x);
                    }

                    p->processBlock (buffer, midi);

                    if (b >= blocksFor (0.2))
                        for (int i = 0; i < defaultBlock; ++i)
                        {
                            const auto side = 0.5 * ((double) buffer.getSample (0, i) - (double) buffer.getSample (1, i));
                            sideOut += side * side;
                            sideIn += 0.0625 * 0.5;
                        }
                }

                curve.points.push_back ({ f, (float) juce::jmax (-40.0, 10.0 * std::log10 (sideOut / sideIn + 1.0e-30)) });
            }

            curves.push_back (curve);
        }

        writeChart (figures.getChildFile ("stereo-side-par-frequence.png"), "Stereo Width - gain du side (L - R) par fréquence, par mode"_u,
                    curves, true, { 20.0f, 20000.0f }, { -40.0f, 12.0f }, "Fréquence (Hz)"_u, "Gain du side (dB)",
                    logTicks(), { -40, -30, -20, -10, 0, 6, 12 });
        md << figure ("stereo-side-par-frequence.png", "Stereo Width : 0 dB = image d'origine ; au-dessus, plus large ; la chute dans le grave = Bass mono. Le mid (somme mono) n'est jamais touché."_u);
    }

    md << "## HalfTime : enveloppe\n\n";

    {
        std::vector<float> plucks ((size_t) (rate * 4.0), 0.0f);
        const auto beat = (size_t) (rate * 0.5);

        for (size_t i = 0; i < plucks.size(); ++i)
        {
            const auto n = i / beat;
            const auto t = (double) (i % beat) / rate;
            plucks[i] = (float) (0.5 * std::exp (-t * 9.0) * std::sin (juce::MathConstants<double>::twoPi * (220.0 + 55.0 * (double) (n % 4)) * t));
        }

        auto envelope = [&] (const std::vector<float>& signal, const juce::String& name, juce::Colour colour)
        {
            Series s { name, colour };
            const auto window = (size_t) (rate * 0.01);

            for (size_t start = 0; start + window <= signal.size(); start += window)
            {
                float peak = 0.0f;

                for (size_t i = start; i < start + window; ++i)
                    peak = juce::jmax (peak, std::abs (signal[i]));

                s.points.push_back ({ (float) ((double) start / rate), peak });
            }

            return s;
        };

        std::vector<Series> curves { envelope (plucks, "Entrée"_u, juce::Colour (0xff999999)) };
        int colour = 0;

        for (const auto [speed, name] : { std::pair { 1.0f, "2X (Tape)" }, std::pair { 3.0f, "4X (Tape)" } })
        {
            auto p = solo ("halftime", 0);
            set (*p, "halftime_speed", speed);
            render (*p, std::vector<float> ((size_t) (rate * 2.0), 0.0f));  // une mesure de silence : mise en route
            curves.push_back (envelope (render (*p, plucks), name, palette[colour++]));
        }

        writeChart (figures.getChildFile ("halftime-enveloppe.png"), "HalfTime - LOOP 1/4, 120 BPM : une note par temps en entrée"_u, curves, false,
                    { 0.0f, 4.0f }, { 0.0f, 0.6f }, "Temps (s)", "Crête (10 ms)"_u, { 0, 0.5f, 1, 1.5f, 2, 2.5f, 3, 3.5f, 4 }, { 0, 0.2f, 0.4f, 0.6f });
        md << figure ("halftime-enveloppe.png", "HalfTime : à 2X chaque temps capturé est rejoué sur deux temps, à 4X sur quatre (cycle calé sur le temps)"_u);
    }

    //==============================================================================
    // Distortion : courbes de transfert, spectres, THD, repliement.
    md << "## Distortion : mesures\n\n";
    const auto distIndex = reference->getRack().indexOf ("dist");
    const auto& distModes = modules[(size_t) distIndex]->getInfo().modes;

    {
        std::vector<Series> transfer;
        const char* types[] { "Soft", "Hard", "Tube", "Fold" };

        for (int type = 0; type < 4; ++type)
        {
            Series s { types[type], palette[type] };

            for (int i = 0; i <= 800; ++i)
            {
                const auto x = -1.0 + 2.0 * i / 800.0;
                s.points.push_back ({ (float) x, (float) Distortion::transferCurve (type, 50.0f, x) });
            }

            transfer.push_back (s);
        }

        writeChart (figures.getChildFile ("dist-transfert.png"), "Distortion - courbes de transfert statiques (Drive 50 %, compensation de niveau comprise)",
                    transfer, false, { -1.0f, 1.0f }, { -1.2f, 1.2f }, "Entrée"_u, "Sortie", { -1, -0.5f, 0, 0.5f, 1 }, { -1, -0.5f, 0, 0.5f, 1 });
        md << figure ("dist-transfert.png", "Distortion : courbes de transfert des 4 types (Soft, Hard, Tube, Fold), calculées par la fonction du traitement (Distortion::transferCurve)");
    }

    md << "**THD** (harmoniques 2 à 10, sinus 1 kHz, mode tel quel, Mix du mode compris) et **repliement** (énergie hors "
          "harmoniques sous Nyquist, relative à la fondamentale, sinus à -6 dBFS) :\n\n"
          "| Mode | THD -18 dBFS | THD -6 dBFS | THD 0 dBFS | Repliement 5 kHz | Repliement 15 kHz |\n|---|---|---|---|---|---|\n";

    for (int m = 0; m < (int) distModes.size(); ++m)
    {
        std::vector<Series> spectra;
        juce::String row = "| " + distModes[(size_t) m].name;

        for (const auto& [levelDb, colour] : { std::pair { -18.0f, palette[0] }, std::pair { -6.0f, palette[2] }, std::pair { 0.0f, palette[1] } })
        {
            auto p = solo ("dist", m);
            const auto out = render (*p, sine (1000.0, juce::Decibels::decibelsToGain (levelDb), 1.0));
            const auto h = analyse (out, 1000.0);
            row << " | " << juce::String (h.thdPercent, 2) << " %";
            spectra.push_back ({ juce::String ((int) levelDb) + " dBFS", colour, h.spectrumDb, true, 0.22f * ((float) spectra.size() - 1.0f) });
        }

        for (const auto f0 : { 5000.0, 15000.0 })
        {
            auto p = solo ("dist", m);
            const auto out = render (*p, sine (f0, juce::Decibels::decibelsToGain (-6.0f), 1.0));
            row << " | " << juce::String (analyse (out, f0).aliasingDb, 1) << " dB";
        }

        md << row << " |\n";

        const auto name = distModes[(size_t) m].name.toLowerCase();
        writeChart (figures.getChildFile ("dist-harmoniques-" + name + ".png"), "Distortion " + distModes[(size_t) m].name + " - harmoniques, sinus 1 kHz",
                    spectra, false, { 0.5f, 20.5f }, { -120.0f, 5.0f }, "Harmonique (1 = fondamentale)", "Niveau relatif à la fondamentale (dB)"_u,
                    { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20 }, { -120, -100, -80, -60, -40, -20, 0 }, 470);
    }

    md << "\n";

    for (const auto& mode : distModes)
        md << figure ("dist-harmoniques-" + mode.name.toLowerCase() + ".png", "Distortion " + mode.name + " : harmoniques (sinus 1 kHz à -18, -6, 0 dBFS)");

    //==============================================================================
    // Sommation mono (modules de modulation et de largeur).
    md << "## Sommation mono\n\nNiveau de (L + R) / 2 comparé au niveau moyen des deux canaux, entrée identique sur L et R "
          "(accord de dents de scie + bruit léger). 0 dB = aucune perte.\n\n| Module, mode | Perte en mono |\n|---|---|\n";

    for (const juce::String id : { "chorus", "phaser", "halftime", "delay", "reverb", "stereo" })
    {
        const auto index = reference->getRack().indexOf (id);
        const auto& info = modules[(size_t) index]->getInfo();

        for (int m = 0; m < (int) info.modes.size(); ++m)
        {
            auto p = solo (id, m);
            md << "| " << info.name << ", " << info.modes[(size_t) m].name << " | " << juce::String (monoLossDb (*p), 2) << " dB |\n";
        }
    }

    md << "\n";

    //==============================================================================
    // CPU.
    md << "## Coût CPU (48 kHz, blocs de 256, % d'un cœur, 8 s de dents de scie)\n\n| Cas | CPU |\n|---|---|\n";

    {
        auto p = makeProcessor (rate, 256);
        md << "| Rien d'allumé | " << juce::String (percentOfCore (*p), 2) << " % |\n";
    }

    for (const auto& module : modules)
    {
        auto p = makeProcessor (rate, 256);
        set (*p, module->getInfo().onParamId, 1.0f);
        md << "| " << module->getInfo().name << " (réglages par défaut) | " << juce::String (percentOfCore (*p), 2) << " % |\n";
    }

    md << "\n";

    //==============================================================================
    // Presets d'usine.
    md << "## Presets d'usine\n\n| Preset | Tag | Chaîne (ordre) | Modes | Réglages principaux |\n|---|---|---|---|---|\n";
    auto& presets = reference->getPresets();

    for (int i = 0; i < presets.getNumPresets(); ++i)
    {
        const auto& preset = presets.getPreset (i);
        juce::StringArray modes, values;

        for (const auto& [id, value] : preset.values)
        {
            auto* parameter = reference->apvts.getParameter (id);

            if (parameter == nullptr || id.endsWith ("_on"))
                continue;

            if (id.endsWith ("_mode"))
                modes.add (id.upToFirstOccurrenceOf ("_", false, false) + " " + formatValue (*parameter, value));
            else
                values.add (id + " " + formatValue (*parameter, value));
        }

        md << "| " << preset.name << " | " << (preset.tag.isEmpty() ? "-" : preset.tag) << " | "
           << (preset.chain.isEmpty() ? "-" : preset.chain.joinIntoString (" > ")) << " | " << modes.joinIntoString (", ") << " | "
           << values.joinIntoString (", ") << " |\n";
    }

    const auto file = folder.getChildFile ("mesures-generees.md");
    file.replaceWithText (md, false, false, "\n");
    WARN ("Rapport : " << file.getFullPathName().toStdString());
}

// Reverb (brief v12 §4.5) : RT60 et niveau de la queue à Size 0, 50 et 100 % pour chaque mode, avant / après.
//   Tests.exe "[.report-rt60]" -> docs/rapport/reverb-rt60-<version>.md
TEST_CASE ("Reverb : RT60 et niveau par mode à Size 0 / 50 / 100 %", "[.report-rt60]")
{
    juce::String md;
    md << "| Mode | RT60 Size 0 % | RT60 Size 50 % | RT60 Size 100 % | Niveau Size 0 / 50 / 100 % (dB) |\n|---|---|---|---|---|\n";
    auto reference = makeProcessor (rate, defaultBlock);
    const auto& info = reference->getRack().getModules()[(size_t) reference->getRack().indexOf ("reverb")]->getInfo();

    for (int m = 0; m < (int) info.modes.size(); ++m)
    {
        md << "| " << info.modes[(size_t) m].name;
        juce::String levels;

        for (const auto size : { 0.0f, 50.0f, 100.0f })
        {
            // RT60 : intégration inverse de Schroeder sur la réponse à une impulsion (wet seul).
            auto p = solo ("reverb", m);
            set (*p, "reverb_mix", 100.0f);
            set (*p, "reverb_macro", size);
            render (*p, std::vector<float> ((size_t) (rate * 0.5), 0.0f));
            std::vector<float> impulse ((size_t) (rate * (size > 75.0f ? 50.0 : 20.0)), 0.0f), right;
            impulse[0] = 1.0f;
            const auto left = render (*p, impulse, &right);

            std::vector<double> remaining (left.size());
            double sum = 0.0;

            for (size_t i = left.size(); i-- > 0;)
                remaining[i] = (sum += (double) left[i] * left[i] + (double) right[i] * right[i]);

            double t5 = -1.0, t25 = -1.0;

            for (size_t i = 0; i < remaining.size() && t25 < 0.0; ++i)
            {
                const auto db = 10.0 * std::log10 (remaining[i] / remaining.front() + 1.0e-30);

                if (t5 < 0.0 && db <= -5.0)
                    t5 = (double) i / rate;

                if (db <= -25.0)
                    t25 = (double) i / rate;
            }

            md << " | " << (t25 > t5 && t5 >= 0.0 ? juce::String ((t25 - t5) * 3.0, 2) + " s" : juce::String ("> mesure"));

            // Niveau : accord en dents de scie tenu 4 s, Mix 100 % (wet seul), RMS des 2 dernières secondes.
            auto q = solo ("reverb", m);
            set (*q, "reverb_mix", 100.0f);
            set (*q, "reverb_macro", size);
            std::vector<float> chord ((size_t) (rate * 4.0));
            double phases[3] {};

            for (size_t i = 0; i < chord.size(); ++i)
                for (int n = 0; n < 3; ++n)
                {
                    phases[n] += std::array { 220.0, 277.2, 329.6 }[(size_t) n] / rate;
                    phases[n] -= std::floor (phases[n]);
                    chord[i] += 0.15f * (float) (2.0 * phases[n] - 1.0);
                }

            const auto out = render (*q, chord);
            double energy = 0.0;

            for (size_t i = out.size() / 2; i < out.size(); ++i)
                energy += (double) out[i] * out[i];

            levels << (levels.isEmpty() ? "" : " / ") << juce::String (10.0 * std::log10 (energy / (double) (out.size() / 2) + 1.0e-30), 1);
        }

        md << " | " << levels << " |\n";
    }

    const auto file = reportFolder().getChildFile ("reverb-rt60-" + juce::String (CHRYSALIS_VERSION) + ".md");
    file.replaceWithText (md, false, false, "\n");
    WARN ("RT60 : " << file.getFullPathName().toStdString());
}
