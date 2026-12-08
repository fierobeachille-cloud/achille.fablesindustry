#include "Rack.h"

#include "dsp/modules/Bitcrusher.h"
#include "Ekoz/EkozProcessor.h"
#include "Reflekt/ReflektProcessor.h"
#include "dsp/modules/Distortion.h"
#include "dsp/modules/Doubler.h"
#include "dsp/modules/Flanger.h"
#include "dsp/modules/HyperChorus.h"
#include "dsp/modules/LoFi.h"
#include "dsp/modules/PitchShift.h"
#include "dsp/modules/StereoWidth.h"
#include "dsp/modules/ToneEQ.h"
#include "dsp/modules/VintagePhaser.h"

namespace
{
    // Calibrage des branches (FX LEVEL à 100 %) : chaque famille arrive à un niveau voisin pour un même geste
    // (docs/TEST_REPORT.md, mesure « [calibration] » sur une voix de synthèse). Les branches d'espace sont un peu plus
    // basses : à niveau égal, une réverb ou un delay paraissent plus forts qu'une couleur.
    constexpr std::array<float, Params::numModules> branchTrim { 1.0f, 0.85f, 1.0f, 1.0f, 1.0f, 0.9f, 0.85f };

    // Correction par mode (dB), mesurée le 01/11/2026 avec Tests.exe "[.calibration]" (voix à -20 dBFS RMS, petit knob
    // par défaut). Cibles : échos, doublages, modulations et couleurs vers -20 dBFS RMS, Delay -21, Pitch -21, Reverb -24.
    // Elle évite les sauts de volume entre modes et entre presets (brief §7, OUTPUT MATCH) ; le lissage du niveau de la
    // branche (30 ms) la rend sans clic.
    constexpr float modeTrimDb[Params::numModules][4] {
        { 0.0f, 0.5f, 0.5f, 0.0f },     // Slap : Clean, Tape, Vintage
        { 0.0f, 0.6f, 3.5f, 0.0f },     // Delay : Mono, Stereo, Ping Pong
        { 8.2f, -1.2f, 3.5f, -0.8f },   // Reverb : Room, Plate, Hall, Shimmer
        { 0.0f, 0.0f, 0.0f, 0.0f },     // Doubler
        { 0.0f, 0.0f, 0.4f, 0.0f },     // Mod : Chorus, Flanger, Phaser
        { -0.2f, -1.8f, -4.6f, 1.8f },  // Color : Saturation, Distortion, Telephone, Lo-Fi
        { 1.7f, 1.4f, 1.4f, 0.0f },     // Pitch : -12, +12, Both
    };

    float branchGain (Params::Module m, int mode, float levelPercent) noexcept
    {
        return Params::levelToGain (levelPercent) * branchTrim[(size_t) m]
             * juce::Decibels::decibelsToGain (modeTrimDb[(size_t) m][juce::jlimit (0, 3, mode)]);
    }

    // Types de la Distortion de Chrysalis (son enum Type est privé) : Soft, Hard, Tube, Fold dans cet ordre.
    constexpr float distSoft = 0.0f, distHard = 1.0f, distTube = 2.0f;

    void processModule (ModuleHost& host, float* const* data, int numSamples) noexcept
    {
        host.get().process (juce::dsp::AudioBlock<float> (data, 2, (size_t) numSamples));
    }

    void copyTo (const float* const* from, float* const* to, int numSamples) noexcept
    {
        for (int c = 0; c < 2; ++c)
            juce::FloatVectorOperations::copy (to[c], from[c], numSamples);
    }

    // ------------------------------------------------------------------------------------------------------------------
    // SLAP : moteur neuf (SlapEngine).
    class SlapBranch : public Branch
    {
    protected:
        void prepare (double sampleRate, int) override { engine.prepare (sampleRate, 2); }
        void configure (int mode, float knob) noexcept override
        {
            engine.setMode (mode);
            engine.setTimeMs (Params::slapTimeMs (knob));
        }
        void render (float* const* data, int numSamples) noexcept override { engine.process (data, 2, numSamples); }
        void sleep() noexcept override { engine.reset(); }

        SlapEngine engine;
    };

    // ------------------------------------------------------------------------------------------------------------------
    // DELAY : Delay de Chrysalis. Le mode pilote son état spatial (Mono / Stereo / Ping Pong), le petit knob sa réinjection
    // (FEEDBACK, qui assombrit aussi les répétitions), la division rythmique son temps (tempo de l'hôte). Couleur Clean,
    // son ducking interne coupé : c'est celui du rack (calculé sur la voix) qui agit.
    // Delay et Reverb de The Mix x Fables (v1.0) : Ekoz (Tape, trois têtes, usure Age) et Reflekt (Plate de Dattorro, Hall,
    // Room, Cloud à 8 lignes, époque Now) remplacent ceux de Chrysalis. Chacun tourne à Amount 100 %, sorties sèche +
    // échos ; le sec n'y est jamais touché, on le retire donc pour garder la branche 100 % wet.
    struct FixedHead : juce::AudioPlayHead
    {
        double bpm = 120.0;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (bpm);
            return info;
        }
    };

    template <class Processor>
    class HostedBranch : public Branch
    {
    protected:
        HostedBranch() { processor.setPlayHead (&head); }

        void set (const char* id, float value) noexcept
        {
            if (auto* p = processor.getState().getRawParameterValue (id))
                p->store (value);
        }

        void prepare (double sampleRate, int maxBlock) override
        {
            processor.setPlayConfigDetails (2, 2, sampleRate, maxBlock);
            processor.prepareToPlay (sampleRate, maxBlock);
            dry.setSize (2, maxBlock);
            maxSamples = maxBlock;
        }

        void render (float* const* data, int numSamples) noexcept override
        {
            for (int start = 0; start < numSamples; start += maxSamples)
            {
                const auto n = juce::jmin (maxSamples, numSamples - start);
                float* chunk[2] { data[0] + start, data[1] + start };
                for (int c = 0; c < 2; ++c)
                    dry.copyFrom (c, 0, chunk[c], n);
                juce::AudioBuffer<float> view (chunk, 2, n);
                processor.processBlock (view, midi);
                for (int c = 0; c < 2; ++c)
                    juce::FloatVectorOperations::subtract (chunk[c], dry.getReadPointer (c), n);
            }
        }

        // Pas de remise à zéro au thread audio (elle allouerait) : la branche ne dort qu'une fois sa traîne éteinte.
        void sleep() noexcept override {}

        Processor processor;
        FixedHead head;
        juce::AudioBuffer<float> dry;
        juce::MidiBuffer midi;
        int maxSamples = 512;
    };

    // DELAY (Ekoz) : le mode pilote la stéréo (Mono / Wide / Ping Pong), FEEDBACK les répétitions, la division le temps
    // au tempo de l'hôte. Moteur Tape, tête 1, un peu d'usure. Le ducking est celui du rack.
    class DelayBranch : public HostedBranch<EkozProcessor>
    {
    public:
        DelayBranch()
        {
            set ("amount", 100.0f); set ("sync", 1.0f); set ("engine", 0.0f); set ("heads", 0.0f);
            set ("age", 30.0f); set ("tone", 50.0f); set ("duck", 0.0f); set ("output", 0.0f);
        }

        void setDivision (int index) noexcept { divisionIndex = index; }
        void setTransport (const TransportInfo& t) noexcept { if (t.bpm > 0.0) head.bpm = t.bpm; }

    protected:
        void configure (int mode, float knob) noexcept override
        {
            set ("stereo", (float) juce::jlimit (0, 2, mode));
            set ("repeats", juce::jlimit (0.0f, 85.0f, knob) / 85.0f * 90.0f);
            // 1/4, 1/8D, 1/8, 1/8T, 1/16 -> divisions d'Ekoz.
            static constexpr int divisions[] { 6, 5, 3, 1, 0 };
            set ("division", (float) divisions[juce::jlimit (0, 4, divisionIndex)]);
        }

    private:
        int divisionIndex = 1;
    };

    // REVERB (Reflekt) : Room / Plate / Hall / Cloud, époque Now. DECAY règle le déclin dans une plage propre au mode.
    class ReverbBranch : public HostedBranch<ReflektProcessor>
    {
    public:
        ReverbBranch()
        {
            set ("amount", 100.0f); set ("era", 2.0f); set ("size", 60.0f); set ("width", 100.0f);
            set ("modulation", 30.0f); set ("freeze", 0.0f); set ("tone", 50.0f);
        }

    protected:
        void configure (int mode, float knob) noexcept override
        {
            static constexpr float spaces[] { 2.0f, 0.0f, 1.0f, 3.0f };  // Room, Plate, Hall, Cloud
            static constexpr float preDelayMs[] { 8.0f, 22.0f, 30.0f, 28.0f };
            const auto m = juce::jlimit (0, 3, mode);
            set ("space", spaces[m]);
            set ("predelay", preDelayMs[m]);
            set ("decay", Params::reverbDecaySeconds (m, knob));
        }
    };

    // ------------------------------------------------------------------------------------------------------------------
    // DOUBLER : Doubler de Chrysalis (modes Tight et Wide). Character = mode Natural de Chrysalis + un décalage de formants
    // très discret, vers le haut à gauche et vers le bas à droite (FormantShifter, extension). Le retard du doublage est
    // raccourci de la latence du décaleur : le doublage garde sa place dans le temps.
    class DoublerBranch : public Branch
    {
    public:
        static constexpr float characterSemitones = 0.6f;

        DoublerBranch() : host (std::make_unique<Doubler>())
        {
            presets[0] = host.chrysalisMode ("Tight");
            presets[1] = host.chrysalisMode ("Wide");
            presets[2] = host.chrysalisMode ("Natural");
            width = host.param ("width");
            time = host.param ("time");
        }

    protected:
        void prepare (double sampleRate, int maxBlock) override
        {
            host.get().prepare ({ sampleRate, (juce::uint32) maxBlock, 2 });
            shifter.prepare (sampleRate, 2);
            shifter.setShiftSemitones (0, characterSemitones);
            shifter.setShiftSemitones (1, -characterSemitones);
            shifter.reset();
            characterMix.reset (sampleRate, 0.06);
            temp.setSize (2, maxBlock);
            shifterLatencyMs = 1000.0f * (float) shifter.getLatencySamples() / (float) sampleRate;
        }

        void configure (int mode, float knob) noexcept override
        {
            mode = juce::jlimit (0, 2, mode);

            if (mode != appliedMode)
            {
                presets[(size_t) mode].apply();

                if (mode == 2)
                    time->store (juce::jmax (5.0f, 17.0f - shifterLatencyMs));

                appliedMode = mode;
            }

            width->store (knob);
            characterMix.setTargetValue (mode == 2 ? 1.0f : 0.0f);
        }

        void render (float* const* data, int numSamples) noexcept override
        {
            processModule (host, data, numSamples);

            if (characterMix.getTargetValue() > 0.0f || characterMix.isSmoothing())
            {
                auto* const* t = temp.getArrayOfWritePointers();
                copyTo (data, t, numSamples);
                shifter.process (t, 2, numSamples);

                for (int i = 0; i < numSamples; ++i)
                {
                    const auto w = characterMix.getNextValue();

                    for (int c = 0; c < 2; ++c)
                        data[c][i] += w * (t[c][i] - data[c][i]);
                }
            }
            else
            {
                shifter.reset();
            }
        }

        void sleep() noexcept override
        {
            host.get().markInactive();
            shifter.reset();
            characterMix.setCurrentAndTargetValue (characterMix.getTargetValue());
            appliedMode = -1;
        }

    private:
        ModuleHost host;
        std::array<ModuleHost::Preset, 3> presets;
        ModuleHost::Param width, time;
        FormantShifter shifter;
        juce::SmoothedValue<float> characterMix;
        juce::AudioBuffer<float> temp;
        float shifterLatencyMs = 10.0f;
        int appliedMode = -1;
    };

    // ------------------------------------------------------------------------------------------------------------------
    // Branches qui fondent plusieurs moteurs (Mod, Pitch) : chaque moteur a son poids lissé, un moteur à poids nul dort.
    struct WeightedEngine
    {
        std::unique_ptr<ModuleHost> host;
        juce::SmoothedValue<float> weight;

        bool active() const noexcept { return weight.getTargetValue() > 0.0f || weight.isSmoothing(); }
    };

    void renderWeighted (std::vector<WeightedEngine>& engines, const float* const* input, float* const* scratch,
                         float* const* sum, int numSamples) noexcept
    {
        for (int c = 0; c < 2; ++c)
            juce::FloatVectorOperations::clear (sum[c], numSamples);

        for (auto& e : engines)
        {
            if (! e.active())
            {
                e.host->get().markInactive();
                continue;
            }

            copyTo (input, scratch, numSamples);
            processModule (*e.host, scratch, numSamples);

            for (int i = 0; i < numSamples; ++i)
            {
                const auto w = e.weight.getNextValue();

                for (int c = 0; c < 2; ++c)
                    sum[c][i] += w * scratch[c][i];
            }
        }
    }

    // MOD : Chorus (Hyper Chorus de Chrysalis, mode Wide), Flanger (mode Smooth), Phaser (mode Vintage). SPEED = leur Rate.
    // Wet seul : le peigne du flanger et les encoches du phaser naissent de la somme avec la piste sèche (envoi parallèle).
    class ModBranch : public Branch
    {
    public:
        ModBranch()
        {
            engines.resize (3);
            engines[0].host = std::make_unique<ModuleHost> (std::make_unique<HyperChorus>());
            engines[1].host = std::make_unique<ModuleHost> (std::make_unique<Flanger>());
            engines[2].host = std::make_unique<ModuleHost> (std::make_unique<VintagePhaser>());
            engines[0].host->chrysalisMode ("Wide").apply();
            engines[1].host->chrysalisMode ("Smooth").apply();
            engines[2].host->chrysalisMode ("Vintage").apply();

            for (size_t i = 0; i < 3; ++i)
                rates[i] = engines[i].host->param ("rate");
        }

    protected:
        void prepare (double sampleRate, int maxBlock) override
        {
            for (auto& e : engines)
            {
                e.host->get().prepare ({ sampleRate, (juce::uint32) maxBlock, 2 });
                e.weight.reset (sampleRate, 0.05);
            }

            scratch.setSize (2, maxBlock);
            source.setSize (2, maxBlock);
        }

        void configure (int mode, float knob) noexcept override
        {
            mode = juce::jlimit (0, 2, mode);

            for (int i = 0; i < 3; ++i)
            {
                engines[(size_t) i].weight.setTargetValue (i == mode ? 1.0f : 0.0f);
                rates[(size_t) i]->store (Params::modSpeedHz (i, knob));
            }
        }

        void render (float* const* data, int numSamples) noexcept override
        {
            auto* const* in = source.getArrayOfWritePointers();
            copyTo (data, in, numSamples);
            renderWeighted (engines, in, scratch.getArrayOfWritePointers(), data, numSamples);
        }

        void sleep() noexcept override
        {
            for (auto& e : engines)
            {
                e.host->get().markInactive();
                e.weight.setCurrentAndTargetValue (e.weight.getTargetValue());
            }
        }

    private:
        std::vector<WeightedEngine> engines;
        std::array<ModuleHost::Param, 3> rates {};
        juce::AudioBuffer<float> scratch, source;
    };

    // PITCH : deux Pitch Shift de Chrysalis (modes Octave Down et Octave Up) ; BOTH = les deux à -3 dB chacun. Puis le
    // décaleur de formants (extension) réglé par FORMANT. Pour que l'octave reste collée à la voix (audit R2) :
    //   - fenêtres raccourcies (Chrysalis : 70 / 40 ms, ici 36 / 26 ms ; le retard moyen d'un transpositeur à têtes
    //     tournantes est d'une demi-fenêtre) ;
    //   - à FORMANT 0, le décaleur de formants (10,7 ms de latence) est contourné, avec un fondu de 60 ms.
    // Mesuré (Tests.exe "[pitch]", centre de gravité d'une salve) : -12 passe de 56 à 18 ms (29 ms avec FORMANT), +12 de 33 à
    // 15 ms (26 ms avec FORMANT).
    class PitchBranch : public Branch
    {
    public:
        PitchBranch()
        {
            engines.resize (2);
            engines[0].host = std::make_unique<ModuleHost> (std::make_unique<PitchShift>());
            engines[1].host = std::make_unique<ModuleHost> (std::make_unique<PitchShift>());
            engines[0].host->chrysalisMode ("Octave Down").apply();
            engines[1].host->chrysalisMode ("Octave Up").apply();
            engines[0].host->param ("window")->store (windowDownMs);
            engines[1].host->param ("window")->store (windowUpMs);
        }

        static constexpr float windowDownMs = 36.0f, windowUpMs = 26.0f;

    protected:
        void prepare (double sampleRate, int maxBlock) override
        {
            for (auto& e : engines)
            {
                e.host->get().prepare ({ sampleRate, (juce::uint32) maxBlock, 2 });
                e.weight.reset (sampleRate, 0.04);
            }

            shifter.prepare (sampleRate, 2);
            formantMix.reset (sampleRate, 0.06);
            scratch.setSize (2, maxBlock);
            source.setSize (2, maxBlock);
        }

        void configure (int mode, float knob) noexcept override
        {
            mode = juce::jlimit (0, 2, mode);
            engines[0].weight.setTargetValue (mode == 0 ? 1.0f : (mode == 2 ? 0.7071f : 0.0f));
            engines[1].weight.setTargetValue (mode == 1 ? 1.0f : (mode == 2 ? 0.7071f : 0.0f));
            shifter.setShiftSemitones (0, knob);
            shifter.setShiftSemitones (1, knob);
            formantMix.setTargetValue (std::abs (knob) > 0.05f ? 1.0f : 0.0f);
        }

        void render (float* const* data, int numSamples) noexcept override
        {
            auto* const* in = source.getArrayOfWritePointers();
            copyTo (data, in, numSamples);
            renderWeighted (engines, in, scratch.getArrayOfWritePointers(), data, numSamples);

            if (formantMix.getTargetValue() > 0.0f || formantMix.isSmoothing())
            {
                auto* const* shifted = scratch.getArrayOfWritePointers();
                copyTo (data, shifted, numSamples);
                shifter.process (shifted, 2, numSamples);

                for (int i = 0; i < numSamples; ++i)
                {
                    const auto w = formantMix.getNextValue();

                    for (int c = 0; c < 2; ++c)
                        data[c][i] += w * (shifted[c][i] - data[c][i]);
                }
            }
            else
            {
                shifter.reset();
            }
        }

        void sleep() noexcept override
        {
            for (auto& e : engines)
            {
                e.host->get().markInactive();
                e.weight.setCurrentAndTargetValue (e.weight.getTargetValue());
            }

            shifter.reset();
            formantMix.setCurrentAndTargetValue (formantMix.getTargetValue());
        }

    private:
        std::vector<WeightedEngine> engines;
        FormantShifter shifter;
        juce::SmoothedValue<float> formantMix;
        juce::AudioBuffer<float> scratch, source;
    };

    // ------------------------------------------------------------------------------------------------------------------
    // COLOR : compositions de moteurs Chrysalis (brief §3), toujours terminées par la Distortion (latence constante) puis le
    // Tone EQ (nettoyage) :
    //   Saturation : Distortion Tube douce -> Tone EQ (coupe-bas).
    //   Distortion : Distortion Hard -> Tone EQ (coupe-bas, aigus adoucis).
    //   Telephone  : Distortion Soft -> Tone EQ (passe-haut 24 dB/oct ~450 Hz, bosse à 1,6 kHz, aigus coupés) ->
    //                Bitcrusher (fréquence d'échantillonnage réduite, passe-bas 3,4 kHz).
    //   Lo-Fi      : Bitcrusher (mode Sampler) -> Lo-Fi (mode Cassette, usure dosée) -> Distortion Tube légère -> Tone EQ.
    // Changement de mode : la branche s'efface en 15 ms, change de réglages, revient en 15 ms (pas de clic).
    class ColorBranch : public Branch
    {
    public:
        ColorBranch()
            : dist (std::make_unique<Distortion>()), eq (std::make_unique<ToneEQ>()),
              crush (std::make_unique<Bitcrusher>()), lofi (std::make_unique<LoFi>())
        {
            samplerPreset = crush.chrysalisMode ("Sampler");
            cassettePreset = lofi.chrysalisMode ("Cassette");

            distType = dist.param ("type");
            distDrive = dist.param ("drive");
            distTone = dist.param ("tone");

            for (auto* s : { "low", "lowfreq", "mid", "midfreq", "high", "highfreq", "tilt", "filter", "slope" })
                eqParams.push_back (eq.param (s));

            crushBits = crush.param ("bits");
            crushRate = crush.param ("rate");
            crushTone = crush.param ("tone");
            crushJitter = crush.param ("jitter");
            crushDrive = crush.param ("drive");
            lofiWear = lofi.param ("macro");
        }

        int getLatencySamples() const noexcept override { return latency; }

    protected:
        void prepare (double sampleRate, int maxBlock) override
        {
            for (auto* h : { &dist, &eq, &crush, &lofi })
                h->get().prepare ({ sampleRate, (juce::uint32) maxBlock, 2 });

            latency = dist.get().getLatencySamples();
            fadeStep = 1.0f / (0.015f * (float) sampleRate);
        }

        void configure (int mode, float knob) noexcept override
        {
            pendingMode = juce::jlimit (0, 3, mode);
            character = juce::jlimit (0.0f, 1.0f, knob * 0.01f);

            if (appliedMode < 0)
            {
                applyMode (pendingMode);
                fade = 0.0f;  // réveil : entrée en fondu
            }

            applyCharacter();
        }

        void render (float* const* data, int numSamples) noexcept override
        {
            processModeChain (data, numSamples);

            // Fondu de changement de mode : on descend, on change de mode au fond, on remonte.
            for (int i = 0; i < numSamples; ++i)
            {
                if (pendingMode != appliedMode)
                {
                    fade = juce::jmax (0.0f, fade - fadeStep);

                    if (fade <= 0.0f)
                    {
                        applyMode (pendingMode);
                        applyCharacter();
                    }
                }
                else
                {
                    fade = juce::jmin (1.0f, fade + fadeStep);
                }

                const auto g = fade * fade * (3.0f - 2.0f * fade);

                for (int c = 0; c < 2; ++c)
                    data[c][i] *= g;
            }
        }

        void sleep() noexcept override
        {
            for (auto* h : { &dist, &eq, &crush, &lofi })
                h->get().markInactive();

            appliedMode = -1;
        }

    private:
        void setEq (float low, float lowFreq, float mid, float midFreq, float high, float highFreq, float filter, float slope) noexcept
        {
            const float values[] { low, lowFreq, mid, midFreq, high, highFreq, 0.0f, filter, slope };

            for (size_t i = 0; i < eqParams.size(); ++i)
                eqParams[i]->store (values[i], std::memory_order_relaxed);
        }

        void applyMode (int mode) noexcept
        {
            // Les moteurs qui ne servent plus repartiront d'un état propre.
            for (auto* h : { &dist, &eq, &crush, &lofi })
                h->get().markInactive();

            switch (mode)
            {
                case 0:  // Saturation
                    distType->store (distTube);
                    distTone->store (55.0f);
                    setEq (0.0f, 150.0f, 0.0f, 1000.0f, -2.0f, 9000.0f, 32.0f, 0.0f);
                    break;
                case 1:  // Distortion
                    distType->store (distHard);
                    distTone->store (62.0f);
                    setEq (-2.0f, 150.0f, 0.0f, 1000.0f, -4.0f, 7000.0f, 40.0f, 0.0f);
                    break;
                case 2:  // Telephone
                    distType->store (distSoft);
                    distTone->store (50.0f);
                    setEq (-6.0f, 300.0f, 6.0f, 1600.0f, -18.0f, 3300.0f, 62.0f, 1.0f);
                    crushJitter->store (0.0f);
                    crushDrive->store (10.0f);
                    crushTone->store (3400.0f);
                    break;
                case 3:  // Lo-Fi
                default:
                    samplerPreset.apply();
                    cassettePreset.apply();
                    distType->store (distTube);
                    distTone->store (45.0f);
                    setEq (0.0f, 150.0f, 0.0f, 1000.0f, 0.0f, 7000.0f, 25.0f, 0.0f);
                    break;
            }

            appliedMode = mode;
        }

        void applyCharacter() noexcept
        {
            const auto c = character;

            switch (appliedMode)
            {
                case 0: distDrive->store (15.0f + 55.0f * c); break;
                case 1: distDrive->store (35.0f + 60.0f * c); break;
                case 2:
                    distDrive->store (15.0f + 45.0f * c);
                    crushBits->store (16.0f - 6.0f * c);
                    crushRate->store (11025.0f - 4000.0f * c);
                    break;
                case 3:
                    distDrive->store (10.0f + 20.0f * c);
                    crushBits->store (12.0f - 4.0f * c);
                    crushRate->store (26000.0f - 12000.0f * c);
                    crushTone->store (12000.0f - 5000.0f * c);
                    lofiWear->store (30.0f + 50.0f * c);
                    break;
                default: break;
            }
        }

        void processModeChain (float* const* data, int numSamples) noexcept
        {
            switch (appliedMode)
            {
                case 2:
                    processModule (dist, data, numSamples);
                    processModule (eq, data, numSamples);
                    processModule (crush, data, numSamples);
                    break;
                case 3:
                    processModule (crush, data, numSamples);
                    processModule (lofi, data, numSamples);
                    processModule (dist, data, numSamples);
                    processModule (eq, data, numSamples);
                    break;
                default:
                    processModule (dist, data, numSamples);
                    processModule (eq, data, numSamples);
                    break;
            }
        }

        ModuleHost dist, eq, crush, lofi;
        ModuleHost::Preset samplerPreset, cassettePreset;
        ModuleHost::Param distType, distDrive, distTone, crushBits, crushRate, crushTone, crushJitter, crushDrive, lofiWear;
        std::vector<ModuleHost::Param> eqParams;
        int appliedMode = -1, pendingMode = 0, latency = 0;
        float character = 0.4f, fade = 0.0f, fadeStep = 0.001f;
    };
}

// ----------------------------------------------------------------------------------------------------------------------

bool Branch::processBranch (const float* const* input, float* const* out, int numSamples, int mode, float knob,
                            float levelGain, bool on) noexcept
{
    gate.setTargetValue (on ? 1.0f : 0.0f);
    gain.setTargetValue (levelGain);

    const bool audible = gain.getTargetValue() > 0.0f || gain.isSmoothing();
    const bool feeding = gate.getTargetValue() > 0.0f || gate.isSmoothing();

    if (! audible)
    {
        if (! asleep)
        {
            asleep = true;
            sleep();
        }

        gate.setCurrentAndTargetValue (0.0f);
        peak.store (0.0f, std::memory_order_relaxed);
        return false;
    }

    if (asleep)
    {
        if (! feeding)
            return false;  // coupée et sans queue : rien à faire

        asleep = false;
        silentSamples = 0;
        gate.setCurrentAndTargetValue (0.0f);
        gate.setTargetValue (1.0f);
    }

    // Entrée (porte ON / OFF lissée : une branche coupée laisse finir sa queue).
    for (int c = 0; c < 2; ++c)
        juce::FloatVectorOperations::copy (out[c], input[c], numSamples);

    if (gate.isSmoothing() || gate.getCurrentValue() < 1.0f)
        for (int i = 0; i < numSamples; ++i)
        {
            const auto g = gate.getNextValue();
            out[0][i] *= g;
            out[1][i] *= g;
        }

    configure (mode, knob);
    render (out, numSamples);

    // Niveau (FX LEVEL lissé).
    if (gain.isSmoothing())
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const auto g = gain.getNextValue();
            out[0][i] *= g;
            out[1][i] *= g;
        }
    }
    else
    {
        juce::FloatVectorOperations::multiply (out[0], gain.getCurrentValue(), numSamples);
        juce::FloatVectorOperations::multiply (out[1], gain.getCurrentValue(), numSamples);
    }

    float blockPeak = 0.0f;

    for (int c = 0; c < 2; ++c)
    {
        const auto r = juce::FloatVectorOperations::findMinAndMax (out[c], numSamples);
        blockPeak = juce::jmax (blockPeak, std::abs (r.getStart()), std::abs (r.getEnd()));
    }

    if (blockPeak > peak.load (std::memory_order_relaxed))
        peak.store (blockPeak, std::memory_order_relaxed);

    // Coupée : on attend la fin de la queue (250 ms sous -100 dB), puis veille.
    if (! feeding)
    {
        silentSamples = blockPeak < 1.0e-5f ? silentSamples + numSamples : 0;

        if (silentSamples > silenceLimit)
        {
            asleep = true;
            sleep();
        }
    }
    else
    {
        silentSamples = 0;
    }

    return true;
}

// ----------------------------------------------------------------------------------------------------------------------

Rack::Rack()
{
    branches[Params::slap] = std::make_unique<SlapBranch>();
    branches[Params::delay] = std::make_unique<DelayBranch>();
    branches[Params::reverb] = std::make_unique<ReverbBranch>();
    branches[Params::doubler] = std::make_unique<DoublerBranch>();
    branches[Params::mod] = std::make_unique<ModBranch>();
    branches[Params::color] = std::make_unique<ColorBranch>();
    branches[Params::pitch] = std::make_unique<PitchBranch>();

    width = std::make_unique<ModuleHost> (std::make_unique<StereoWidth>());
    widthParams.width = width->param ("width");
    widthParams.highWidth = width->param ("highwidth");
    widthParams.spread = width->param ("spread");
    widthParams.bassMono = width->param ("bassmono");
    width->param ("balance")->store (0.0f);
    widthParams.bassMono->store (110.0f);
}

Rack::~Rack() = default;

void Rack::prepare (double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate;
    maxBlock = juce::jmax (1, maxBlockSize);

    for (auto& b : branches)
        b->prepareBranch (sampleRate, maxBlock);

    width->get().prepare ({ sampleRate, (juce::uint32) maxBlock, 2 });
    ducker.prepare (sampleRate);
    comp.prepare (sampleRate);
    sendFilter.prepare (sampleRate);
    leveler.prepare (sampleRate, maxBlock);

    latency = branches[Params::color]->getLatencySamples();
    alignDelay.prepare (2, maxBlock, latency);

    for (auto* b : { &inBuffer, &sendBuffer, &stagedBuffer, &branchBuffer, &wetBuffer, &alignedBuffer, &reverbInput })
        b->setSize (2, maxBlock);

    duckDb.assign ((size_t) maxBlock, 0.0f);
    outputGain.reset (sampleRate, 0.05);
    cutGain.reset (sampleRate, 0.05);
    cutGain.setCurrentAndTargetValue (1.0f);
    cutting = false;
    delaySend.reset (sampleRate, 0.05);
    rmsCoeff = 1.0f - std::exp (-1.0f / (0.3f * (float) sampleRate));
    reset();
}

void Rack::reset() noexcept
{
    for (auto& b : branches)
        b->resetBranch();

    width->get().reset();
    ducker.reset();
    comp.reset();
    throwHold = 0;
    throwBoost = 0.0f;
    sendFilter.reset();
    leveler.reset();
    alignDelay.reset();
    inRmsState = outRmsState = 0.0f;
}

void Rack::process (const float* const* input, int numInputChannels, float* const* output, int numOutputChannels,
                    int numSamples, const RackSettings& settings, const TransportInfo& transport) noexcept
{
    static_cast<DelayBranch&> (*branches[Params::delay]).setTransport (transport);
    static_cast<DelayBranch&> (*branches[Params::delay]).setDivision (settings.delayDivision);
    comp.setAmount (settings.comp * 0.01f);
    ducker.setFast (settings.duckFast);

    if (settings.cutTails && ! cutting)
    {
        cutting = true;
        cutGain.setTargetValue (0.0f);
    }
    outputGain.setTargetValue (juce::Decibels::decibelsToGain (settings.outputDb));
    delaySend.setTargetValue (settings.delayToReverb * 0.01f);
    widthParams.width->store (settings.width);
    widthParams.highWidth->store (settings.width);
    widthParams.spread->store (juce::jmax (0.0f, settings.width - 100.0f) * 0.35f);

    for (int start = 0; start < numSamples; start += maxBlock)
    {
        const auto n = juce::jmin (maxBlock, numSamples - start);
        const float* in[2] { input[0] + start, input[juce::jmin (1, numInputChannels - 1)] + start };
        float* out[2] { output[0] + start, output[juce::jmin (1, numOutputChannels - 1)] + start };
        processChunk (in, numInputChannels, out, numOutputChannels, n, settings);
    }
}

RackSettings Rack::effectiveSettings (const RackSettings& settings, int n) noexcept
{
    using namespace Params;
    auto s = settings;

    if (s.bypass)
        s.throwOn = false;

    if (s.throwOn)
    {
        throwHold = (int) (throwHoldSeconds * sampleRate);
        throwBoost = 1.0f;
        s.on[delay] = s.on[reverb] = true;
    }
    else if (throwHold > 0)
    {
        throwHold -= n;
    }
    else if (throwBoost > 0.0f)
    {
        throwBoost = juce::jmax (0.0f, throwBoost - (float) n / (throwFadeSeconds * (float) sampleRate));
    }

    if (throwBoost > 0.0f)
    {
        auto raise = [this, &s] (Module m, float target)
        {
            if (target > s.level[(size_t) m])
                s.level[(size_t) m] += (target - s.level[(size_t) m]) * throwBoost;
        };

        raise (delay, throwDelayLevel);
        raise (reverb, throwReverbLevel);
    }

    if (juce::isPositiveAndBelow (s.solo, (int) numModules))
        for (int m = 0; m < numModules; ++m)
            if (m != s.solo)
                s.level[(size_t) m] = 0.0f;

    // BYPASS : comme si chaque module était coupé (ON / OFF) : son entrée se ferme en 12 ms, ce qui joue encore finit
    // (écho du Slap, répétitions du Delay, queue de la Reverb), puis chaque branche se met en veille.
    if (s.bypass)
        s.on.fill (false);

    return s;
}

void Rack::processChunk (const float* const* input, int numInputChannels, float* const* output, int numOutputChannels,
                         int n, const RackSettings& settings) noexcept
{
    using namespace Params;
    const auto s = effectiveSettings (settings, n);

    // 1. Entrée en stéréo (une voix mono est dupliquée : les effets stéréo l'élargissent).
    auto* const* in = inBuffer.getArrayOfWritePointers();
    juce::FloatVectorOperations::copy (in[0], input[0], n);
    juce::FloatVectorOperations::copy (in[1], input[numInputChannels > 1 ? 1 : 0], n);

    float inPeak = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        const auto x = juce::jmax (std::abs (in[0][i]), std::abs (in[1][i]));
        inPeak = juce::jmax (inPeak, x);
        inRmsState += rmsCoeff * (0.5f * (in[0][i] * in[0][i] + in[1][i] * in[1][i]) - inRmsState);
    }

    // 2. Enveloppe de la voix -> réduction de base du ducking.
    ducker.process (in, 2, n, s.duck * 0.01f, duckDb.data());

    // 3. Préparation : envoi filtré (coupe-bas + de-esser) pour Slap, Delay, Reverb, Pitch ; gain de niveau constant pour
    //    les saturations (Slap, Color), retiré à leur sortie.
    auto* const* send = sendBuffer.getArrayOfWritePointers();
    auto* const* staged = stagedBuffer.getArrayOfWritePointers();
    sendFilter.process (in, send, n);
    leveler.analyse (in, n);

    // 4. Branches. Tout sauf Color va dans wetBuffer (retardé ensuite de la latence de Color pour rester aligné).
    auto* const* wet = wetBuffer.getArrayOfWritePointers();
    auto* const* b = branchBuffer.getArrayOfWritePointers();
    wetBuffer.clear (0, n);

    const float* reverbIn[2] { send[0], send[1] };

    auto addBranch = [&] (Module m, float duckWeight, const float* const* source)
    {
        if (! branches[(size_t) m]->processBranch (source, b, n,
                                                   s.mode[(size_t) m], s.knob[(size_t) m],
                                                   branchGain (m, s.mode[(size_t) m], s.level[(size_t) m]), s.on[(size_t) m]))
            return false;

        if (m == slap)
            leveler.applyInverse (b, n);

        if (duckWeight > 0.0f && s.duck > 0.0f)
            for (int i = 0; i < n; ++i)
            {
                const auto g = Dynamics::dbToGain (-duckDb[(size_t) i] * duckWeight);
                b[0][i] *= g;
                b[1][i] *= g;
            }

        juce::FloatVectorOperations::add (wet[0], b[0], n);
        juce::FloatVectorOperations::add (wet[1], b[1], n);
        return true;
    };

    leveler.applyGain (send, staged, n);
    addBranch (slap, Ducker::slapWeight, staged);

    // Delay, puis éventuellement Delay -> Reverb (envoi interne des presets : les échos passent dans la réverb). Pas de
    // boucle : la réverb ne revient jamais dans le delay.
    const bool delayPlays = branches[delay]->processBranch (send, b, n, s.mode[delay], s.knob[delay],
                                                            branchGain (delay, s.mode[delay], s.level[delay]), s.on[delay]);

    if (delayPlays && (delaySend.getTargetValue() > 0.0f || delaySend.isSmoothing()))
    {
        auto* const* r = reverbInput.getArrayOfWritePointers();

        for (int i = 0; i < n; ++i)
        {
            const auto k = delaySend.getNextValue();
            r[0][i] = send[0][i] + k * b[0][i];
            r[1][i] = send[1][i] + k * b[1][i];
        }

        reverbIn[0] = r[0];
        reverbIn[1] = r[1];
    }
    else
    {
        delaySend.setCurrentAndTargetValue (delaySend.getTargetValue());
    }

    if (delayPlays)
    {
        if (s.duck > 0.0f)
            for (int i = 0; i < n; ++i)
            {
                const auto g = Dynamics::dbToGain (-duckDb[(size_t) i] * Ducker::delayWeight);
                b[0][i] *= g;
                b[1][i] *= g;
            }

        juce::FloatVectorOperations::add (wet[0], b[0], n);
        juce::FloatVectorOperations::add (wet[1], b[1], n);
    }

    addBranch (reverb, Ducker::reverbWeight, reverbIn);
    addBranch (doubler, 0.0f, in);
    addBranch (mod, 0.0f, in);
    addBranch (pitch, 0.0f, send);

    // 5. Alignement sur la latence de Color, puis Color.
    auto* const* aligned = alignedBuffer.getArrayOfWritePointers();

    for (int c = 0; c < 2; ++c)
        alignDelay.process (c, wet[c], aligned[c], n);

    alignDelay.advance (n);

    leveler.applyGain (in, staged, n);

    if (branches[color]->processBranch (staged, b, n, s.mode[color], s.knob[color],
                                        branchGain (color, s.mode[color], s.level[color]), s.on[color]))
    {
        leveler.applyInverse (b, n);
        juce::FloatVectorOperations::add (aligned[0], b[0], n);
        juce::FloatVectorOperations::add (aligned[1], b[1], n);
    }

    float wetPeak = 0.0f;

    for (int c = 0; c < 2; ++c)
    {
        const auto r = juce::FloatVectorOperations::findMinAndMax (aligned[c], n);
        wetPeak = juce::jmax (wetPeak, std::abs (r.getStart()), std::abs (r.getEnd()));
    }

    // 6. WIDTH (Stereo Width de Chrysalis : la somme mono reste exacte), COMP, OUTPUT.
    width->get().process (juce::dsp::AudioBlock<float> (aligned, 2, (size_t) n));
    comp.process (aligned, 2, n);

    float outPeak = 0.0f;
    bool finite = true, clipped = false;

    for (int i = 0; i < n; ++i)
    {
        const auto g = outputGain.getNextValue() * cutGain.getNextValue();
        auto l = aligned[0][i] * g, r = aligned[1][i] * g;
        const auto safeL = safetyClip (l), safeR = safetyClip (r);
        clipped = clipped || safeL != l || safeR != r;
        l = safeL;
        r = safeR;

        if (! std::isfinite (l) || ! std::isfinite (r))
        {
            finite = false;
            l = r = 0.0f;
        }

        if (numOutputChannels > 1)
        {
            output[0][i] = l;
            output[1][i] = r;
        }
        else
        {
            output[0][i] = 0.5f * (l + r);
        }

        outPeak = juce::jmax (outPeak, std::abs (l), std::abs (r));
        outRmsState += rmsCoeff * (0.5f * (l * l + r * r) - outRmsState);
    }

    // Coupure des traînes terminée (gain à 0) : tout le rack repart d'un état vide, puis le gain remonte. Les branches
    // se réveillent ensuite par leurs propres fondus.
    if (cutting && ! cutGain.isSmoothing())
    {
        for (auto& branch : branches)
            branch->resetBranch();

        alignDelay.reset();
        comp.reset();
        throwHold = 0;
        throwBoost = 0.0f;
        cutGain.setTargetValue (1.0f);
        cutting = false;
    }

    // Garde-fou : une valeur non finie remet tout le rack à zéro (jamais de NaN qui reste dans une boucle).
    if (! finite)
    {
        for (int c = 0; c < numOutputChannels; ++c)
            juce::FloatVectorOperations::clear (output[c], n);

        reset();
    }

    auto storeMax = [] (std::atomic<float>& a, float v) { if (v > a.load (std::memory_order_relaxed)) a.store (v, std::memory_order_relaxed); };
    storeMax (meters.inPeak, inPeak);
    storeMax (meters.wetPeak, wetPeak);
    storeMax (meters.outPeak, outPeak);

    if (clipped)
        meters.clipped.store (true, std::memory_order_relaxed);
    meters.inRms.store (std::sqrt (inRmsState), std::memory_order_relaxed);
    meters.outRms.store (std::sqrt (outRmsState), std::memory_order_relaxed);
    meters.duckDb.store (ducker.getLastReductionDb(), std::memory_order_relaxed);
    meters.compDb.store (comp.getReductionDb(), std::memory_order_relaxed);

    for (size_t m = 0; m < (size_t) numModules; ++m)
        storeMax (meters.branchPeak[m], branches[m]->takePeak());
}
