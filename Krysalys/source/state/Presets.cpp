#include "Presets.h"

#include "../PluginProcessor.h"
#include "Diagnostics.h"
#include "ParameterWrite.h"

namespace
{
    // Index des choix : distorsion 0 Soft, 1 Hard, 2 Tube, 3 Fold ; chorus : voix 0 = 2, 1 = 4, 2 = 6 (suivent le mode) ;
    // phaser 0 = 4 étages, 1 = 6, 2 = 8. Filtre de l'EQ : négatif = passe-bas, positif = passe-haut.
    // Un effet allumé dans un mode : toutes les valeurs du mode (comme un clic sur le mode), puis la macro.
    // Les retouches ajoutées après dans la liste du preset l'emportent (elles sont appliquées dans l'ordre).
    std::vector<std::pair<juce::String, float>> moduleInMode (const juce::String& id, int mode, float macro)
    {
        static const Rack catalogue;
        std::vector<std::pair<juce::String, float>> values { { id + "_on", 1.0f }, { id + "_mode", (float) mode },
                                                             { id + "_macro", macro } };
        const auto index = catalogue.indexOf (id);

        if (index < 0)
            return values;

        const auto& info = catalogue.getModules()[(size_t) index]->getInfo();

        if (juce::isPositiveAndBelow (mode, (int) info.modes.size()))
            for (const auto& [suffix, value] : info.modes[(size_t) mode].values)
                values.push_back ({ id + "_" + suffix, value });

        return values;
    }

    // Assemble les morceaux d'un preset (modules en mode + retouches).
    std::vector<std::pair<juce::String, float>> join (std::initializer_list<std::vector<std::pair<juce::String, float>>> parts)
    {
        std::vector<std::pair<juce::String, float>> all;

        for (const auto& part : parts)
            all.insert (all.end(), part.begin(), part.end());

        return all;
    }

    std::vector<FactoryPreset> makeFactoryPresets()
    {
        return {
            { "Init", {}, {} },

            // Chorus 8 voix épais, saturation douce, graves chauds et aigus coupés.
            { "Dark Orchidae", { "chorus", "dist", "eq" }, {
                { "chorus_on", 1.0f }, { "chorus_delay", 14.0f }, { "chorus_depth", 45.0f },
                { "chorus_rate", 0.35f }, { "chorus_feedback", 10.0f }, { "chorus_width", 85.0f },
                { "chorus_movement", 25.0f }, { "chorus_highcut", 3800.0f }, { "chorus_mix", 55.0f },
                { "dist_on", 1.0f }, { "dist_type", 0.0f }, { "dist_drive", 30.0f }, { "dist_tone", 35.0f },
                { "dist_mix", 60.0f },
                { "eq_on", 1.0f }, { "eq_low", 3.0f }, { "eq_lowfreq", 160.0f }, { "eq_high", -5.0f }, { "eq_highfreq", 5500.0f } } },

            // Délai court + feedback : flanger 8 voix très large, passe-haut pour garder les graves propres.
            { "Wide Orchidae", { "chorus", "eq" }, {
                { "chorus_on", 1.0f }, { "chorus_delay", 2.5f }, { "chorus_depth", 55.0f },
                { "chorus_rate", 0.18f }, { "chorus_feedback", 70.0f }, { "chorus_width", 100.0f },
                { "chorus_movement", 45.0f }, { "chorus_lowcut", 220.0f }, { "chorus_highcut", 16000.0f },
                { "chorus_mix", 50.0f },
                { "eq_on", 1.0f }, { "eq_filter", 40.0f }, { "eq_high", 2.0f }, { "eq_highfreq", 9000.0f } } },

            // Modulation lente et profonde façon bande qui tangue, saturation à lampe, passe-bas.
            { "Wobble Lotus", { "chorus", "dist", "eq" }, {
                { "chorus_on", 1.0f }, { "chorus_delay", 18.0f }, { "chorus_depth", 65.0f },
                { "chorus_rate", 0.6f }, { "chorus_width", 15.0f }, { "chorus_movement", 0.0f },
                { "chorus_lowcut", 80.0f }, { "chorus_highcut", 6000.0f }, { "chorus_mix", 80.0f },
                { "dist_on", 1.0f }, { "dist_type", 2.0f }, { "dist_drive", 25.0f }, { "dist_tone", 35.0f },
                { "dist_mix", 70.0f },
                { "eq_on", 1.0f }, { "eq_filter", -35.0f }, { "eq_low", 2.0f }, { "eq_lowfreq", 120.0f } } },

            // Phaser lent à 6 étages, chorus léger, aigus brillants.
            { "Glass Iris", { "phaser", "chorus", "eq" }, {
                { "phaser_on", 1.0f }, { "phaser_stages", 1.0f }, { "phaser_rate", 0.12f }, { "phaser_depth", 70.0f },
                { "phaser_feedback", 35.0f }, { "phaser_center", 900.0f }, { "phaser_stereo", 60.0f }, { "phaser_mix", 50.0f },
                { "chorus_on", 1.0f }, { "chorus_delay", 9.0f }, { "chorus_depth", 20.0f },
                { "chorus_rate", 0.3f }, { "chorus_width", 60.0f }, { "chorus_movement", 15.0f }, { "chorus_mix", 30.0f },
                { "eq_on", 1.0f }, { "eq_high", 5.0f }, { "eq_highfreq", 7500.0f } } },

            // Phaser profond à 8 étages, chorus large, saturation sombre.
            { "Midnight Bloom", { "phaser", "chorus", "dist" }, {
                { "phaser_on", 1.0f }, { "phaser_stages", 2.0f }, { "phaser_rate", 0.08f }, { "phaser_depth", 95.0f },
                { "phaser_feedback", 60.0f }, { "phaser_center", 500.0f }, { "phaser_stereo", 80.0f }, { "phaser_mix", 55.0f },
                { "chorus_on", 1.0f }, { "chorus_delay", 16.0f }, { "chorus_depth", 40.0f },
                { "chorus_rate", 0.25f }, { "chorus_width", 100.0f }, { "chorus_movement", 40.0f },
                { "chorus_highcut", 7000.0f }, { "chorus_mix", 45.0f },
                { "dist_on", 1.0f }, { "dist_type", 2.0f }, { "dist_drive", 35.0f }, { "dist_tone", 25.0f }, { "dist_mix", 45.0f } } },

            // Phaser rapide, wavefolder, aigus brillants.
            { "Neon Dahlia", { "phaser", "dist", "eq" }, {
                { "phaser_on", 1.0f }, { "phaser_stages", 0.0f }, { "phaser_rate", 2.2f }, { "phaser_depth", 60.0f },
                { "phaser_feedback", 55.0f }, { "phaser_center", 1400.0f }, { "phaser_stereo", 40.0f }, { "phaser_mix", 50.0f },
                { "dist_on", 1.0f }, { "dist_type", 3.0f }, { "dist_drive", 30.0f }, { "dist_tone", 75.0f }, { "dist_mix", 35.0f },
                { "eq_on", 1.0f }, { "eq_high", 4.0f }, { "eq_highfreq", 6000.0f }, { "eq_low", -2.0f }, { "eq_tilt", 2.0f } } },

            // EQ en pente chaude, phaser à peine présent, saturation douce.
            { "Velvet Peony", { "eq", "phaser", "dist" }, {
                { "eq_on", 1.0f }, { "eq_tilt", -5.0f }, { "eq_low", 2.0f }, { "eq_lowfreq", 120.0f },
                { "phaser_on", 1.0f }, { "phaser_stages", 0.0f }, { "phaser_rate", 0.15f }, { "phaser_depth", 35.0f },
                { "phaser_feedback", 10.0f }, { "phaser_center", 700.0f }, { "phaser_stereo", 30.0f }, { "phaser_mix", 25.0f },
                { "dist_on", 1.0f }, { "dist_type", 0.0f }, { "dist_drive", 20.0f }, { "dist_tone", 50.0f }, { "dist_mix", 40.0f } } },

            // Chorus subtil, phaser très lent, passe-bas qui adoucit le tout.
            { "Soft Magnolia", { "chorus", "phaser", "eq" }, {
                { "chorus_on", 1.0f }, { "chorus_delay", 11.0f }, { "chorus_depth", 25.0f },
                { "chorus_rate", 0.4f }, { "chorus_width", 50.0f }, { "chorus_movement", 20.0f }, { "chorus_mix", 30.0f },
                { "phaser_on", 1.0f }, { "phaser_stages", 1.0f }, { "phaser_rate", 0.05f }, { "phaser_depth", 60.0f },
                { "phaser_feedback", 20.0f }, { "phaser_center", 800.0f }, { "phaser_stereo", 50.0f }, { "phaser_mix", 35.0f },
                { "eq_on", 1.0f }, { "eq_filter", -30.0f } } },

            // HalfTime Tape (une octave plus bas, 1/4 en 2X), EQ sombre, chorus lent qui laisse les graves propres.
            { "Slow Nightshade", { "halftime", "eq", "chorus" }, {
                { "halftime_on", 1.0f }, { "halftime_pitch", 0.0f }, { "halftime_division", 2.0f }, { "halftime_speed", 1.0f },
                { "halftime_smooth", 30.0f }, { "halftime_lowcut", 25.0f }, { "halftime_highcut", 9000.0f },
                { "eq_on", 1.0f }, { "eq_low", 3.0f }, { "eq_lowfreq", 120.0f }, { "eq_high", -6.0f }, { "eq_highfreq", 5000.0f },
                { "eq_filter", -20.0f },
                { "chorus_on", 1.0f }, { "chorus_delay", 16.0f }, { "chorus_depth", 35.0f },
                { "chorus_rate", 0.2f }, { "chorus_width", 40.0f }, { "chorus_lowcut", 150.0f }, { "chorus_mix", 30.0f } } },

            // HalfTime Crystal (hauteur gardée, 1/2 en 2X), phaser très lent, air.
            { "Frozen Lotus", { "halftime", "phaser", "eq" }, {
                { "halftime_on", 1.0f }, { "halftime_pitch", 1.0f }, { "halftime_division", 3.0f }, { "halftime_speed", 1.0f },
                { "halftime_smooth", 35.0f }, { "halftime_grain", 80.0f }, { "halftime_lowcut", 60.0f }, { "halftime_highcut", 20000.0f },
                { "phaser_on", 1.0f }, { "phaser_stages", 0.0f }, { "phaser_rate", 0.08f }, { "phaser_depth", 50.0f },
                { "phaser_feedback", 15.0f }, { "phaser_center", 900.0f }, { "phaser_stereo", 60.0f }, { "phaser_mix", 35.0f },
                { "eq_on", 1.0f }, { "eq_high", 5.0f }, { "eq_highfreq", 10000.0f }, { "eq_filter", 10.0f } } },

            // HalfTime Heavy (saturation + sous-grave), saturation douce, graves posés.
            { "Heavy Peony", { "halftime", "dist", "eq" }, {
                { "halftime_on", 1.0f }, { "halftime_pitch", 0.0f }, { "halftime_division", 2.0f }, { "halftime_speed", 1.0f },
                { "halftime_smooth", 25.0f }, { "halftime_drive", 45.0f }, { "halftime_sub", 6.0f }, { "halftime_lowcut", 25.0f },
                { "halftime_highcut", 8000.0f },
                { "dist_on", 1.0f }, { "dist_type", 0.0f }, { "dist_drive", 20.0f }, { "dist_tone", 40.0f }, { "dist_mix", 35.0f },
                { "eq_on", 1.0f }, { "eq_low", 3.0f }, { "eq_lowfreq", 90.0f } } },

            // HalfTime Soft (fondus longs, peu d'artefacts), chorus très large qui fait flotter le tout.
            { "Drift Iris", { "halftime", "chorus" }, {
                { "halftime_on", 1.0f }, { "halftime_pitch", 1.0f }, { "halftime_division", 3.0f }, { "halftime_speed", 1.0f },
                { "halftime_smooth", 90.0f }, { "halftime_grain", 160.0f }, { "halftime_lowcut", 40.0f }, { "halftime_highcut", 9000.0f },
                { "chorus_on", 1.0f }, { "chorus_delay", 12.0f }, { "chorus_depth", 40.0f },
                { "chorus_rate", 0.3f }, { "chorus_width", 100.0f }, { "chorus_movement", 60.0f }, { "chorus_mix", 45.0f } } },

            // Phaser creux (feedback négatif), médiums creusés, chorus léger.
            { "Hollow Jasmine", { "phaser", "eq", "chorus" }, {
                { "phaser_on", 1.0f }, { "phaser_stages", 2.0f }, { "phaser_rate", 0.2f }, { "phaser_depth", 50.0f },
                { "phaser_feedback", -70.0f }, { "phaser_center", 1200.0f }, { "phaser_stereo", 50.0f }, { "phaser_mix", 50.0f },
                { "eq_on", 1.0f }, { "eq_mid", -7.0f }, { "eq_midfreq", 900.0f }, { "eq_high", 2.0f }, { "eq_highfreq", 9000.0f },
                { "chorus_on", 1.0f }, { "chorus_delay", 7.0f }, { "chorus_depth", 20.0f },
                { "chorus_rate", 0.5f }, { "chorus_width", 70.0f }, { "chorus_mix", 25.0f } } },

            // Delay Ping-Pong en 1/8 pointé qui s'efface sous la mélodie, chorus léger, aigus brillants.
            { "Echo Lily", { "chorus", "eq", "delay" }, {
                { "chorus_on", 1.0f }, { "chorus_delay", 10.0f }, { "chorus_depth", 25.0f },
                { "chorus_rate", 0.4f }, { "chorus_width", 60.0f }, { "chorus_mix", 25.0f },
                { "eq_on", 1.0f }, { "eq_high", 4.0f }, { "eq_highfreq", 7000.0f }, { "eq_tilt", 1.0f },
                { "delay_on", 1.0f }, { "delay_division", 2.0f }, { "delay_dotted", 1.0f }, { "delay_space", 2.0f },
                { "delay_width", 100.0f }, { "delay_feedback", 40.0f }, { "delay_lowcut", 150.0f }, { "delay_highcut", 12000.0f },
                { "delay_duck", 25.0f }, { "delay_ducking", 1.0f }, { "delay_mix", 28.0f } } },

            // Delay Dub (sombre, saturé, en glissé) en 1/8 pointé, saturation chaude, EQ sombre.
            { "Dub Anemone", { "dist", "eq", "delay" }, {
                { "dist_on", 1.0f }, { "dist_type", 2.0f }, { "dist_drive", 25.0f }, { "dist_tone", 35.0f }, { "dist_mix", 45.0f },
                { "eq_on", 1.0f }, { "eq_low", 2.0f }, { "eq_lowfreq", 120.0f }, { "eq_high", -4.0f }, { "eq_highfreq", 6000.0f },
                { "delay_on", 1.0f }, { "delay_division", 2.0f }, { "delay_dotted", 1.0f }, { "delay_space", 2.0f },
                { "delay_width", 70.0f }, { "delay_feedback", 50.0f }, { "delay_lowcut", 200.0f }, { "delay_highcut", 2600.0f },
                { "delay_drive", 50.0f }, { "delay_wobble", 20.0f }, { "delay_duck", 35.0f }, { "delay_ducking", 1.0f }, { "delay_glide", 1.0f },
                { "delay_mix", 32.0f } } },

            // Reverb Shimmer (halo qui monte à l'octave) sur un chorus ample et des aigus ouverts : nappe givrée.
            { "Frost Camellia", { "chorus", "eq", "reverb" }, {
                { "chorus_on", 1.0f }, { "chorus_delay", 14.0f }, { "chorus_depth", 35.0f },
                { "chorus_rate", 0.3f }, { "chorus_width", 85.0f }, { "chorus_mix", 35.0f },
                { "eq_on", 1.0f }, { "eq_high", 3.0f }, { "eq_highfreq", 9000.0f }, { "eq_filter", 15.0f },
                { "reverb_on", 1.0f }, { "reverb_room", 80.0f }, { "reverb_decay", 6.0f }, { "reverb_predelay", 20.0f },
                { "reverb_diffusion", 100.0f }, { "reverb_early", 0.0f }, { "reverb_lowcut", 300.0f }, { "reverb_highcut", 9000.0f },
                { "reverb_modulation", 30.0f }, { "reverb_shimmer", 55.0f }, { "reverb_width", 100.0f }, { "reverb_mix", 30.0f } } },

            // Basse chaude : saturation douce, graves tenus au centre, une petite pièce seulement au-dessus de 350 Hz.
            { "Velvet Hyacinth", { "dist", "eq", "reverb" }, {
                { "dist_on", 1.0f }, { "dist_type", 2.0f }, { "dist_drive", 20.0f }, { "dist_tone", 35.0f }, { "dist_mix", 50.0f },
                { "eq_on", 1.0f }, { "eq_low", 2.0f }, { "eq_lowfreq", 100.0f }, { "eq_high", -2.0f }, { "eq_highfreq", 7000.0f },
                { "reverb_on", 1.0f }, { "reverb_room", 25.0f }, { "reverb_decay", 0.8f }, { "reverb_predelay", 5.0f },
                { "reverb_diffusion", 70.0f }, { "reverb_early", 50.0f }, { "reverb_lowcut", 350.0f }, { "reverb_highcut", 7000.0f },
                { "reverb_modulation", 10.0f }, { "reverb_shimmer", 0.0f }, { "reverb_width", 70.0f }, { "reverb_mix", 18.0f } } },

            // Phaser doux et aigus ouverts, image élargie surtout dans les aigus (Stereo Width Air), graves au centre.
            { "Wide Freesia", { "phaser", "eq", "stereo" }, {
                { "phaser_on", 1.0f }, { "phaser_stages", 1.0f }, { "phaser_rate", 0.08f }, { "phaser_depth", 55.0f },
                { "phaser_feedback", 20.0f }, { "phaser_center", 1000.0f }, { "phaser_stereo", 50.0f }, { "phaser_mix", 35.0f },
                { "eq_on", 1.0f }, { "eq_high", 3.0f }, { "eq_highfreq", 8000.0f }, { "eq_filter", 15.0f },
                { "stereo_on", 1.0f }, { "stereo_width", 110.0f }, { "stereo_spread", 20.0f }, { "stereo_highwidth", 180.0f },
                { "stereo_split", 3500.0f }, { "stereo_bassmono", 120.0f }, { "stereo_mix", 100.0f } } },

            // Basse saturée, chorus large sur le haut, puis Mono Bass : le grave reste au centre, le haut s'ouvre.
            { "Stone Clover", { "dist", "chorus", "stereo" }, {
                { "dist_on", 1.0f }, { "dist_type", 2.0f }, { "dist_drive", 30.0f }, { "dist_tone", 45.0f }, { "dist_mix", 55.0f },
                { "chorus_on", 1.0f }, { "chorus_delay", 12.0f }, { "chorus_depth", 30.0f },
                { "chorus_rate", 0.35f }, { "chorus_width", 100.0f }, { "chorus_lowcut", 300.0f }, { "chorus_mix", 35.0f },
                { "stereo_on", 1.0f }, { "stereo_width", 120.0f }, { "stereo_spread", 0.0f }, { "stereo_highwidth", 100.0f },
                { "stereo_split", 2500.0f }, { "stereo_bassmono", 160.0f }, { "stereo_mix", 100.0f } } },

            // Nappe large qui respire en noires (Pumper Classic après la reverb : la queue pompe aussi).
            { "Pulse Tulip", { "chorus", "reverb", "pumper" }, join ({
                moduleInMode ("chorus", 2, 100.0f), { { "chorus_mix", 40.0f }, { "chorus_output", 1.5f } },
                moduleInMode ("reverb", 0, 55.0f), { { "reverb_mix", 30.0f } },
                moduleInMode ("pumper", 0, 50.0f), { { "pumper_division", 2.0f } } }) },

            // Basse chaude qui rebondit en croches (Pumper Punch), graves protégés par l'EQ Warm.
            { "Heartbeat Marigold", { "dist", "eq", "pumper" }, join ({
                moduleInMode ("dist", 1, 40.0f), { { "dist_mix", 45.0f } },
                moduleInMode ("eq", 1, 50.0f), { { "eq_low", 3.0f }, { "eq_mid", -1.0f }, { "eq_high", -2.0f }, { "eq_tilt", -3.0f } },
                moduleInMode ("pumper", 2, 45.0f), { { "pumper_division", 1.0f } } }) },

            // Lead qui décolle : flanger Jet lent, delay ping-pong derrière, image élargie.
            { "Jet Lavender", { "flanger", "delay", "stereo" }, join ({
                moduleInMode ("flanger", 1, 100.0f), { { "flanger_mix", 35.0f } },
                moduleInMode ("delay", 0, 90.0f), { { "delay_space", 2.0f } }, { { "delay_division", 2.0f }, { "delay_mix", 22.0f } },
                moduleInMode ("stereo", 1, 50.0f) }) },

            // Basse métallique : distorsion chaude, flanger Metallic discret, graves gardés au centre.
            { "Iron Thistle", { "dist", "flanger", "stereo" }, join ({
                moduleInMode ("dist", 1, 45.0f), { { "dist_mix", 50.0f } },
                moduleInMode ("flanger", 2, 90.0f), { { "flanger_mix", 25.0f } },
                moduleInMode ("stereo", 4, 50.0f) }) },

            // Keys qui vacillent : tremolo en croches, chorus doux, reverb courte.
            { "Flicker Primula", { "modulation", "chorus", "reverb" }, join ({
                moduleInMode ("modulation", 0, 50.0f),
                moduleInMode ("chorus", 0, 90.0f), { { "chorus_mix", 35.0f } },
                moduleInMode ("reverb", 1, 50.0f), { { "reverb_mix", 20.0f } } }) },

            // Nappe qui flotte : vibrato lent (Wobble) sur une EQ chaude, puis l'image qui dérive (Drift).
            { "Drifting Cosmos", { "eq", "modulation", "delay" }, join ({
                moduleInMode ("eq", 1, 50.0f), { { "eq_low", 3.0f }, { "eq_mid", -1.0f }, { "eq_high", -2.0f }, { "eq_tilt", -3.0f } },
                moduleInMode ("modulation", 3, 45.0f),
                moduleInMode ("delay", 1, 80.0f), { { "delay_dotted", 0.0f } }, { { "delay_division", 3.0f }, { "delay_mix", 20.0f } } }) },

            // Lead doublé large, un peu d'air en haut, reverb Plate discrète.
            { "Twin Gardenia", { "doubler", "eq", "reverb" }, join ({
                moduleInMode ("doubler", 2, 50.0f),
                moduleInMode ("eq", 3, 50.0f), { { "eq_high", 4.0f }, { "eq_highfreq", 10000.0f }, { "eq_tilt", 0.0f }, { "eq_filter", 10.0f } },
                moduleInMode ("reverb", 2, 45.0f), { { "reverb_mix", 15.0f } } }) },

            // Basse épaissie : Doubler Thick au-dessus du grave (Stereo Width Mono Bass garde le bas au centre).
            { "Velvet Snapdragon", { "dist", "doubler", "stereo" }, join ({
                moduleInMode ("dist", 0, 40.0f), { { "dist_mix", 40.0f } },
                moduleInMode ("doubler", 3, 45.0f), { { "doubler_mix", 35.0f } },
                moduleInMode ("stereo", 4, 50.0f) }) },

            // Mélodie de console : 8 bits, puis delay en croches pour l'écho des vieux jeux.
            { "Pixel Daisy", { "bitcrusher", "eq", "delay" }, join ({
                moduleInMode ("bitcrusher", 1, 50.0f), { { "bitcrusher_mix", 80.0f } },
                moduleInMode ("eq", 2, 50.0f), { { "eq_low", -1.0f }, { "eq_high", 3.0f }, { "eq_highfreq", 6000.0f }, { "eq_tilt", 1.0f } },
                moduleInMode ("delay", 0, 80.0f), { { "delay_division", 2.0f }, { "delay_mix", 20.0f } } }) },

            // Basse d'échantillonneur 12 bits : granuleuse mais ronde, un peu de saturation.
            { "Gritty Fern", { "bitcrusher", "dist", "eq" }, join ({
                moduleInMode ("bitcrusher", 0, 55.0f),
                moduleInMode ("dist", 1, 35.0f), { { "dist_mix", 40.0f } },
                moduleInMode ("eq", 1, 50.0f), { { "eq_low", 3.0f }, { "eq_mid", -1.0f }, { "eq_high", -2.0f }, { "eq_tilt", -3.0f } } }) },

            // Keys de vieux disque : vinyle, chorus discret, reverb Vintage.
            { "Dusty Camellia", { "lofi", "chorus", "reverb" }, join ({
                moduleInMode ("lofi", 1, 50.0f),
                moduleInMode ("chorus", 0, 80.0f), { { "chorus_mix", 30.0f } },
                moduleInMode ("reverb", 5, 45.0f), { { "reverb_mix", 18.0f } } }) },

            // Mélodie de cassette usée : wow, trous de niveau, delay Tape derrière.
            { "Worn Bluebell", { "lofi", "delay" }, join ({
                moduleInMode ("lofi", 2, 55.0f),
                moduleInMode ("delay", 1, 80.0f), { { "delay_dotted", 0.0f } }, { { "delay_division", 3.0f }, { "delay_mix", 22.0f } } }) },

            // Nappe aspirée : chaque demi-mesure rejouée à l'envers en montant (Swell), reverb Ambient derrière.
            { "Mirror Wisteria", { "reverse", "reverb" }, join ({
                moduleInMode ("reverse", 1, 50.0f), { { "reverse_mix", 70.0f } },
                moduleInMode ("reverb", 3, 45.0f), { { "reverb_mix", 25.0f } } }) },

            // Mélodie hachée : noires à l'envers mêlées au son d'origine, chorus pour lier.
            { "Backward Peony", { "reverse", "chorus", "eq" }, join ({
                moduleInMode ("reverse", 0, 50.0f), { { "reverse_mix", 50.0f } },
                moduleInMode ("chorus", 0, 90.0f), { { "chorus_mix", 30.0f } },
                moduleInMode ("eq", 2, 50.0f), { { "eq_low", -1.0f }, { "eq_high", 3.0f }, { "eq_highfreq", 6000.0f }, { "eq_tilt", 1.0f } } }) },

            // Lead en octave : l'octave haute mêlée, un peu de largeur, reverb Plate.
            { "Octave Orchid", { "pitch", "chorus", "reverb" }, join ({
                moduleInMode ("pitch", 0, 50.0f),
                moduleInMode ("chorus", 0, 80.0f), { { "chorus_mix", 30.0f } },
                moduleInMode ("reverb", 2, 45.0f), { { "reverb_mix", 18.0f } } }) },

            // Basse doublée à l'octave du dessous, saturée doucement, graves au centre.
            { "Deep Hollyhock", { "pitch", "dist", "stereo" }, join ({
                moduleInMode ("pitch", 1, 50.0f), { { "pitch_mix", 45.0f }, { "pitch_spread", 0.0f } },
                moduleInMode ("dist", 0, 35.0f), { { "dist_mix", 35.0f } },
                moduleInMode ("stereo", 4, 50.0f) }) },

            // Nappe de grains (Cloud) au-dessus d'une reverb Ambient : une mélodie qui devient un nuage.
            { "Cloud Edelweiss", { "granular", "reverb" }, join ({
                moduleInMode ("granular", 0, 50.0f), { { "granular_mix", 55.0f } },
                moduleInMode ("reverb", 3, 45.0f), { { "reverb_mix", 25.0f } } }) },

            // Grains en éclats (Glitch) sur une mélodie, delay ping-pong pour les éparpiller.
            { "Shattered Iris", { "granular", "eq", "delay" }, join ({
                moduleInMode ("granular", 3, 55.0f), { { "granular_mix", 50.0f } },
                moduleInMode ("eq", 2, 50.0f), { { "eq_low", -1.0f }, { "eq_high", 3.0f }, { "eq_highfreq", 6000.0f }, { "eq_tilt", 1.0f } },
                moduleInMode ("delay", 0, 80.0f), { { "delay_space", 2.0f } }, { { "delay_division", 2.0f }, { "delay_mix", 20.0f } } }) },

            // Presets trouvés au dé par Achille et Anis (vidéo du 14/10, non enregistrés) : refaits d'après l'image.
            // Modes et positions des knobs lus sur la vidéo ; réglages cachés du dé non visibles = valeurs du mode.
            { "Burning Poppy", { "dist", "halftime", "chorus", "reverb" }, join ({
                moduleInMode ("dist", 5, 45.0f), { { "dist_type", 1.0f } },
                moduleInMode ("halftime", 0, 45.0f), { { "halftime_division", 2.0f }, { "halftime_speed", 1.0f } },
                moduleInMode ("chorus", 1, 100.0f),
                moduleInMode ("reverb", 0, 68.0f),  // 74 % avant la v12 : même durée avec la nouvelle course de Size
                { { "reverb_room", 55.0f }, { "reverb_decay", 2.6f }, { "reverb_predelay", 20.0f }, { "reverb_diffusion", 70.0f },
                  { "reverb_early", 40.0f }, { "reverb_lowcut", 228.0f }, { "reverb_highcut", 8000.0f },
                  { "reverb_modulation", 30.0f }, { "reverb_shimmer", 37.0f }, { "reverb_width", 70.0f }, { "reverb_mix", 25.0f } } }) },

            { "Violet Foxglove", { "phaser", "halftime", "dist", "delay" }, join ({
                // Vintage d'avant la v13 P3 (le mode suit maintenant la spec d'Anis) : le son de la vidéo est gardé.
                moduleInMode ("phaser", 0, 100.0f), { { "phaser_stages", 0.0f }, { "phaser_rate", 0.3f }, { "phaser_depth", 70.0f }, { "phaser_feedback", 30.0f }, { "phaser_center", 700.0f }, { "phaser_stereo", 50.0f }, { "phaser_mix", 50.0f } },
                moduleInMode ("halftime", 0, 50.0f), { { "halftime_division", 2.0f }, { "halftime_speed", 1.0f } },
                moduleInMode ("dist", 1, 40.0f),
                // Digital d'avant la v12 (filtré 60 Hz - 16 kHz) : le son de la vidéo est gardé.
                moduleInMode ("delay", 0, 100.0f), { { "delay_division", 2.0f }, { "delay_lowcut", 60.0f }, { "delay_highcut", 16000.0f },
                                               { "delay_feedback", 35.0f }, { "delay_mix", 30.0f }, { "delay_width", 30.0f } } }) },

            { "Green Hellebore", { "eq", "phaser", "halftime", "delay" }, join ({
                // Warm d'avant la v12 (le mode Warm est maintenant deux fois plus marqué) : le son de la vidéo est gardé.
                moduleInMode ("eq", 1, 50.0f), { { "eq_low", 3.0f }, { "eq_mid", -1.0f }, { "eq_high", -2.0f }, { "eq_tilt", -3.0f } },
                // Soft d'avant la v13 P3 (mode retiré) : le son de la vidéo est gardé.
                moduleInMode ("phaser", 1, 100.0f), { { "phaser_stages", 0.0f }, { "phaser_rate", 0.12f }, { "phaser_depth", 45.0f }, { "phaser_feedback", 10.0f }, { "phaser_center", 800.0f }, { "phaser_stereo", 40.0f }, { "phaser_mix", 35.0f } },
                moduleInMode ("halftime", 0, 50.0f), { { "halftime_division", 2.0f }, { "halftime_speed", 1.0f } },
                moduleInMode ("delay", 1, 100.0f), { { "delay_dotted", 0.0f }, { "delay_division", 2.0f }, { "delay_feedback", 43.0f },
                                                     { "delay_lowcut", 90.0f }, { "delay_highcut", 7000.0f }, { "delay_mix", 30.0f }, { "delay_width", 50.0f } } }) },

            { "Tape Primrose", { "phaser", "delay" }, join ({
                moduleInMode ("phaser", 0, 100.0f), { { "phaser_stages", 0.0f }, { "phaser_rate", 0.3f }, { "phaser_depth", 70.0f }, { "phaser_feedback", 30.0f }, { "phaser_center", 700.0f }, { "phaser_stereo", 50.0f }, { "phaser_mix", 50.0f } },
                moduleInMode ("delay", 1, 100.0f), { { "delay_dotted", 0.0f }, { "delay_division", 2.0f }, { "delay_feedback", 25.0f },
                                                     { "delay_lowcut", 90.0f }, { "delay_highcut", 7000.0f }, { "delay_mix", 30.0f }, { "delay_width", 50.0f } } }) },

            { "Ambient Lilac", { "chorus", "reverb" }, join ({
                moduleInMode ("chorus", 2, 100.0f),
                moduleInMode ("reverb", 3, 25.0f) }) },

            // Q10 : basses pour le beatmaking (la critique en comptait 12 contre 30 mélodies).
            // 808 qui grogne : saturation chaude, sous-octave mêlée, graves au centre.
            { "Growl Aster", { "dist", "pitch", "stereo" }, join ({
                moduleInMode ("dist", 1, 50.0f), { { "dist_mix", 50.0f } },
                moduleInMode ("pitch", 4, 50.0f), { { "pitch_mix", 35.0f }, { "pitch_spread", 0.0f } },
                moduleInMode ("stereo", 4, 50.0f) }) },

            // Reese : basse doublée épaisse, flanger lent et discret qui la fait tourner, graves au centre.
            { "Reese Verbena", { "doubler", "flanger", "stereo" }, join ({
                moduleInMode ("doubler", 3, 55.0f), { { "doubler_mix", 40.0f } },
                moduleInMode ("flanger", 0, 90.0f), { { "flanger_mix", 30.0f } },
                moduleInMode ("stereo", 4, 50.0f) }) },

            // Sub qui rebondit en croches (Pumper Smooth), à peine saturé, graves chauds.
            { "Bounce Zinnia", { "eq", "dist", "pumper" }, join ({
                moduleInMode ("eq", 1, 50.0f), { { "eq_low", 3.0f }, { "eq_mid", -1.0f }, { "eq_high", -2.0f }, { "eq_tilt", -3.0f } },
                moduleInMode ("dist", 0, 35.0f), { { "dist_mix", 30.0f } },
                moduleInMode ("pumper", 1, 50.0f), { { "pumper_division", 1.0f } } }) },

            // Basse de vieux disque : poussière lo-fi, saturation à lampe, aigus éteints.
            // v14 Splinter : mélodie dont les doubles croches se mélangent, chorus pour lier, reverb courte.
            { "Shuffled Clematis", { "chorus", "scatter", "reverb" }, join ({
                moduleInMode ("chorus", 0, 90.0f), { { "chorus_mix", 30.0f } },
                moduleInMode ("scatter", 0, 55.0f), { { "scatter_seed", 1717.0f } },
                moduleInMode ("reverb", 1, 45.0f), { { "reverb_mix", 18.0f } } }) },

            // v14 Splinter : basse saturée, tranches cassées par CHAOS (tape stops, reverses), graves au centre.
            { "Broken Protea", { "dist", "scatter", "stereo" }, join ({
                moduleInMode ("dist", 1, 45.0f), { { "dist_mix", 45.0f } },
                moduleInMode ("scatter", 3, 45.0f), { { "scatter_seed", 2024.0f }, { "scatter_division", 1.0f } },
                moduleInMode ("stereo", 4, 50.0f) }) },

            // v14 Mutation : mélodie dont le cocon mute lentement (toutes les 4 mesures), reverb pour lier.
            { "Instar Columbine", { "mutation", "reverb" }, join ({
                moduleInMode ("mutation", 0, 45.0f), { { "mutation_gene", 1313.0f } },
                moduleInMode ("reverb", 2, 45.0f), { { "reverb_mix", 18.0f } } }) },

            // v14 Mutation : basse saturée qui mue à chaque mesure, graves au centre.
            { "Cocoon Lupine", { "dist", "mutation", "stereo" }, join ({
                moduleInMode ("dist", 1, 40.0f), { { "dist_mix", 40.0f } },
                moduleInMode ("mutation", 1, 40.0f), { { "mutation_gene", 808.0f }, { "mutation_division", 1.0f } },
                moduleInMode ("stereo", 4, 50.0f) }) },

            { "Dusty Begonia", { "lofi", "dist", "eq" }, join ({
                moduleInMode ("lofi", 0, 45.0f),
                moduleInMode ("dist", 2, 35.0f), { { "dist_mix", 35.0f } },
                moduleInMode ("eq", 0, 50.0f) }) },
        };
    }

    // Étiquette Melody / Bass et modes crantés affichés pour chaque preset (index des modes :
    // chorus Classic, Wide, Ensemble ; phaser Vintage, Liquid, Resonant ; EQ Dark, Warm, Bright, Air ;
    // distorsion Soft, Warm, Tube, Hard, Crystal, Extreme). Les basses protègent leurs graves.
    struct PresetExtras
    {
        const char* name;
        const char* tag;
        std::vector<std::pair<juce::String, float>> values;
    };

    const std::vector<PresetExtras> presetExtras {
        { "Dark Orchidae", "Bass", { { "chorus_mode", 2.0f }, { "dist_mode", 0.0f }, { "eq_mode", 1.0f }, { "chorus_lowcut", 180.0f } } },
        { "Wide Orchidae", "Melody", { { "chorus_mode", 1.0f }, { "eq_mode", 3.0f } } },
        { "Wobble Lotus", "Melody", { { "chorus_mode", 0.0f }, { "dist_mode", 1.0f }, { "eq_mode", 0.0f } } },
        { "Glass Iris", "Melody", { { "phaser_mode", 1.0f }, { "chorus_mode", 0.0f }, { "eq_mode", 2.0f } } },
        { "Midnight Bloom", "Melody", { { "phaser_mode", 2.0f }, { "chorus_mode", 2.0f }, { "dist_mode", 1.0f } } },
        { "Neon Dahlia", "Bass", { { "phaser_mode", 0.0f }, { "dist_mode", 4.0f }, { "eq_mode", 2.0f } } },
        { "Velvet Peony", "Bass", { { "eq_mode", 1.0f }, { "phaser_mode", 1.0f }, { "dist_mode", 0.0f } } },
        { "Soft Magnolia", "Melody", { { "chorus_mode", 0.0f }, { "phaser_mode", 1.0f }, { "eq_mode", 0.0f } } },
        { "Hollow Jasmine", "Melody", { { "phaser_mode", 1.0f }, { "eq_mode", 3.0f }, { "chorus_mode", 0.0f } } },
        // HalfTime : caractères 0 Tape, 1 Crystal, 2 Soft, 3 Heavy.
        { "Slow Nightshade", "Bass", { { "halftime_mode", 0.0f }, { "eq_mode", 0.0f }, { "chorus_mode", 0.0f } } },
        { "Frozen Lotus", "Melody", { { "halftime_mode", 1.0f }, { "phaser_mode", 1.0f }, { "eq_mode", 3.0f } } },
        { "Heavy Peony", "Bass", { { "halftime_mode", 3.0f }, { "dist_mode", 0.0f }, { "eq_mode", 1.0f } } },
        { "Drift Iris", "Melody", { { "halftime_mode", 2.0f }, { "chorus_mode", 1.0f } } },
        // Delay : modes 0 Digital, 1 Analog, 2 Tape, 3 Ping-Pong, 4 Dub.
        { "Echo Lily", "Melody", { { "delay_mode", 0.0f }, { "chorus_mode", 0.0f }, { "eq_mode", 2.0f } } },
        { "Dub Anemone", "Melody", { { "delay_mode", 1.0f }, { "dist_mode", 1.0f }, { "eq_mode", 0.0f } } },
        // Reverb : modes 0 Hall, 1 Room, 2 Plate, 3 Ambient, 4 Shimmer, 5 Vintage.
        { "Frost Camellia", "Melody", { { "reverb_mode", 4.0f }, { "chorus_mode", 2.0f }, { "eq_mode", 3.0f } } },
        { "Velvet Hyacinth", "Bass", { { "reverb_mode", 1.0f }, { "dist_mode", 1.0f }, { "eq_mode", 1.0f } } },
        // Stereo Width : modes 0 Natural, 1 Wide, 2 Huge, 3 Focus, 4 Mono Bass, 5 Air.
        { "Wide Freesia", "Melody", { { "stereo_mode", 5.0f }, { "phaser_mode", 1.0f }, { "eq_mode", 3.0f } } },
        { "Stone Clover", "Bass", { { "stereo_mode", 4.0f }, { "chorus_mode", 1.0f }, { "dist_mode", 1.0f } } },
        // Pumper : modes 0 Classic, 1 Smooth, 2 Punch, 3 Glue, 4 Choppy (modes déjà dans la liste du preset).
        { "Pulse Tulip", "Melody", {} },
        { "Heartbeat Marigold", "Bass", {} },
        // Flanger : modes 0 Smooth, 1 Vortex, 2 Metallic.
        { "Jet Lavender", "Melody", {} },
        { "Iron Thistle", "Bass", {} },
        // Modulation : modes 0 Tremolo, 1 Pulse, 2 Vibrato, 3 Wobble, 4 Auto Pan, 5 Drift.
        { "Flicker Primula", "Melody", {} },
        { "Drifting Cosmos", "Melody", {} },
        // Doubler : modes 0 Natural, 1 Tight, 2 Wide, 3 Thick, 4 Vintage.
        { "Twin Gardenia", "Melody", {} },
        { "Velvet Snapdragon", "Bass", {} },
        // Bitcrusher : modes 0 Sampler, 1 8-Bit, 2 Console, 3 Lo-Res, 4 Broken.
        { "Pixel Daisy", "Melody", {} },
        { "Gritty Fern", "Bass", {} },
        // Lo-Fi : modes 0 Dusty, 1 Vinyl, 2 Cassette, 3 Radio, 4 Broken Tape.
        { "Dusty Camellia", "Melody", {} },
        { "Worn Bluebell", "Melody", {} },
        // Reverse : modes 0 Classic, 1 Swell, 2 Long, 3 Stutter, 4 Triplet.
        { "Mirror Wisteria", "Melody", {} },
        { "Backward Peony", "Melody", {} },
        // Pitch Shift : modes 0 Octave Up, 1 Octave Down, 2 Fifth, 3 Fourth Down, 4 Sub.
        { "Octave Orchid", "Melody", {} },
        { "Deep Hollyhock", "Bass", {} },
        // Granular : modes 0 Cloud, 1 Shimmer, 2 Texture, 3 Glitch, 4 Dust.
        { "Cloud Edelweiss", "Melody", {} },
        { "Shattered Iris", "Melody", {} },
        // Presets d'Achille et Anis (vidéo du 14/10) : les modes sont déjà dans leur liste.
        { "Burning Poppy", "Melody", {} },
        { "Violet Foxglove", "Melody", {} },
        { "Green Hellebore", "Melody", {} },
        { "Tape Primrose", "Melody", {} },
        { "Ambient Lilac", "Melody", {} },
        // Q10 : basses ajoutées (modes déjà dans leur liste).
        { "Growl Aster", "Bass", {} },
        { "Reese Verbena", "Bass", {} },
        { "Bounce Zinnia", "Bass", {} },
        { "Dusty Begonia", "Bass", {} },
        // v14 Splinter : modes 0 Shuffle, 1 Stutter, 2 Sparse, 3 Broken (CHAOS).
        { "Shuffled Clematis", "Melody", {} },
        { "Broken Protea", "Bass", {} },
        // v14 Mutation : modes 0 Cocoon, 1 Molt, 2 Larva, 3 Fossil.
        { "Instar Columbine", "Melody", {} },
        { "Cocoon Lupine", "Bass", {} },
    };

    std::vector<FactoryPreset> withExtras (std::vector<FactoryPreset> presets)
    {
        for (auto& preset : presets)
        {
            for (const auto& extra : presetExtras)
            {
                if (preset.name == extra.name)
                {
                    preset.tag = extra.tag;
                    preset.values.insert (preset.values.end(), extra.values.begin(), extra.values.end());
                }
            }
        }

        return presets;
    }
}

namespace
{
    // v15 : catégorie FLIP, des presets qui transforment vraiment la mélodie (effet évident dès la première seconde ;
    // baisser les macros ramène vers le son d'origine). Étiquette Melody, catégorie FLIP, une phrase de description.
    // Ajoutés en fin de liste : les presets existants gardent leur place. Pas de Chorus, Phaser, Flanger, Delay ni
    // Distortion (refaits par v13) ; Splinter viendra en v15 suite.
    std::vector<FactoryPreset> makeFlipPresets()
    {
        auto flip = [] (const juce::String& name, juce::StringArray chain, std::vector<std::pair<juce::String, float>> values,
                        const juce::String& description)
        {
            FactoryPreset p { name, std::move (chain), std::move (values), "Melody" };
            p.category = "FLIP";
            p.description = description;
            return p;
        };

        return {
            flip ("Dark Halftime", { "halftime", "lofi", "reverb" }, join ({
                      moduleInMode ("halftime", 3, 60.0f), { { "halftime_division", 3.0f }, { "halftime_speed", 1.0f } },
                      moduleInMode ("lofi", 2, 45.0f),
                      moduleInMode ("reverb", 5, 50.0f), { { "reverb_mix", 22.0f }, { "reverb_highcut", 5000.0f } } }),
                  "Half speed, low and dark, like a slowed-down tape" ),

            flip ("Frozen Petal", { "granular", "reverb" }, join ({
                      moduleInMode ("granular", 1, 75.0f), { { "granular_mix", 55.0f } },
                      moduleInMode ("reverb", 4, 75.0f), { { "reverb_mix", 50.0f }, { "reverb_decay", 9.0f } } }),
                  "Each note freezes into a crystal pad" ),

            flip ("Portal Bloom", { "granular", "pitch", "reverb" }, join ({
                      moduleInMode ("granular", 0, 65.0f), { { "granular_mix", 65.0f } },
                      moduleInMode ("pitch", 0, 50.0f), { { "pitch_mix", 40.0f } },
                      moduleInMode ("reverb", 3, 60.0f), { { "reverb_mix", 30.0f } } }),
                  "The melody opens into a cloud of grains, an octave up" ),

            flip ("Shimmer Lotus", { "pitch", "reverb" }, join ({
                      moduleInMode ("pitch", 2, 50.0f), { { "pitch_mix", 35.0f } },
                      moduleInMode ("reverb", 4, 80.0f), { { "reverb_mix", 50.0f }, { "reverb_shimmer", 70.0f } } }),
                  "Every note rises in a halo of octaves" ),

            flip ("Crushed Dahlia", { "bitcrusher", "granular" }, join ({
                      moduleInMode ("bitcrusher", 1, 85.0f), { { "bitcrusher_mix", 100.0f } },
                      moduleInMode ("granular", 3, 55.0f), { { "granular_mix", 45.0f } } }),
                  "An 8-bit game console, nervous and bright" ),

            flip ("Sunken Orchid", { "pitch", "stereo", "pumper" }, join ({
                      moduleInMode ("pitch", 1, 50.0f), { { "pitch_mix", 60.0f }, { "pitch_spread", 12.0f } },
                      moduleInMode ("stereo", 2, 50.0f),
                      moduleInMode ("pumper", 1, 55.0f), { { "pumper_division", 2.0f } } }),
                  "A deep octave below, wide, breathing with the beat" ),

            flip ("Backwards Iris", { "reverse", "reverb" }, join ({
                      moduleInMode ("reverse", 1, 60.0f), { { "reverse_mix", 100.0f } },
                      moduleInMode ("reverb", 2, 55.0f), { { "reverb_mix", 25.0f } } }),
                  "Notes play backwards and swell back in" ),

            flip ("Tape Peony", { "halftime", "lofi", "pitch" }, join ({
                      moduleInMode ("halftime", 6, 60.0f), { { "halftime_division", 3.0f } },
                      moduleInMode ("lofi", 2, 60.0f),
                      moduleInMode ("pitch", 3, 50.0f), { { "pitch_mix", 25.0f } } }),
                  "The melody slows down and fades like a dying tape" ),

            flip ("Glitch Thistle", { "granular", "bitcrusher", "pumper" }, join ({
                      moduleInMode ("granular", 3, 75.0f), { { "granular_mix", 50.0f } },
                      moduleInMode ("bitcrusher", 0, 55.0f), { { "bitcrusher_mix", 60.0f } },
                      moduleInMode ("pumper", 2, 40.0f), { { "pumper_division", 1.0f } } }),
                  "Nervous grains and chopped, repeating slices" ),

            // v15 suite : Splinter. Une mélodie dont les doubles croches sont réordonnées au hasard (sans glitch), et une
            // autre cassée par CHAOS (seulement tape stops et reverses). La première mesure passe telle quelle.
            flip ("Mosaic Hyacinth", { "scatter", "reverb" }, join ({
                      moduleInMode ("scatter", 0, 75.0f), { { "scatter_seed", 3131.0f }, { "scatter_rest", 5.0f } },
                      moduleInMode ("reverb", 2, 45.0f), { { "reverb_mix", 15.0f } } }),
                  "The melody's notes are shuffled into a new phrase" ),

            flip ("Shattered Wisteria", { "scatter", "reverb" }, join ({
                      moduleInMode ("scatter", 3, 70.0f), { { "scatter_seed", 909.0f }, { "scatter_chaos_amount", 60.0f },
                                                            { "scatter_chaos_stutter", 0.0f }, { "scatter_chaos_half", 0.0f },
                                                            { "scatter_chaos_up", 0.0f }, { "scatter_chaos_gate", 0.0f } },
                      moduleInMode ("reverb", 1, 45.0f), { { "reverb_mix", 15.0f } } }),
                  "Shuffled steps, with tape stops and reversed slices" ),

            flip ("Cathedral Magnolia", { "granular", "reverb" }, join ({
                      moduleInMode ("granular", 2, 65.0f), { { "granular_mix", 45.0f } },
                      moduleInMode ("reverb", 4, 85.0f), { { "reverb_mix", 50.0f } } }),
                  "Drowned in a huge, bright space" ),

            // v0.11 : quinze presets radicaux. Aucun ne garde la mélodie intacte ; plusieurs utilisent les moteurs repris
            // d'Ekoz et de Reflekt (Delay Reel, BBD, Diffuse ; Reverb Plate 78, Hall 86, Cloud).
            flip ("Void Datura", { "halftime", "dist", "reverb" }, join ({
                      moduleInMode ("halftime", 4, 65.0f), { { "halftime_division", 3.0f } },
                      moduleInMode ("dist", 3, 55.0f), { { "dist_mix", 45.0f } },
                      moduleInMode ("reverb", 8, 60.0f), { { "reverb_mix", 45.0f } } }),
                  "Half speed, torn apart, falling into an endless void"),

            flip ("Rotten Camellia", { "lofi", "delay", "reverb" }, join ({
                      moduleInMode ("lofi", 4, 85.0f),
                      moduleInMode ("delay", 2, 100.0f), { { "delay_mix", 45.0f }, { "delay_feedback", 65.0f }, { "delay_output", 3.0f } },
                      moduleInMode ("reverb", 6, 55.0f), { { "reverb_mix", 30.0f } } }),
                  "A tape left in the rain, with three worn echo heads"),

            flip ("Razor Nettle", { "dist", "bitcrusher", "pumper" }, join ({
                      moduleInMode ("dist", 3, 80.0f), { { "dist_mix", 85.0f } },
                      moduleInMode ("bitcrusher", 4, 75.0f), { { "bitcrusher_mix", 60.0f } },
                      moduleInMode ("pumper", 4, 60.0f), { { "pumper_division", 0.0f } } }),
                  "Shredded, digital, chopped in sixteenths"),

            flip ("Demon Belladonna", { "pitch", "dist", "reverb" }, join ({
                      moduleInMode ("pitch", 1, 50.0f), { { "pitch_mix", 100.0f } },
                      moduleInMode ("dist", 5, 45.0f), { { "dist_mix", 40.0f } },
                      moduleInMode ("reverb", 7, 60.0f), { { "reverb_mix", 30.0f } } }),
                  "One octave down, possessed, in an 80s hall"),

            flip ("Stutter Foxglove", { "scatter", "reverse", "delay" }, join ({
                      moduleInMode ("scatter", 1, 90.0f), { { "scatter_seed", 666.0f } },
                      moduleInMode ("reverse", 3, 60.0f), { { "reverse_mix", 60.0f } },
                      moduleInMode ("delay", 4, 100.0f), { { "delay_mix", 30.0f } } }),
                  "Slices that jam, flip backwards and smear away"),

            flip ("Ghost Hemlock", { "reverse", "pitch", "reverb" }, join ({
                      moduleInMode ("reverse", 1, 40.0f), { { "reverse_mix", 100.0f } },
                      moduleInMode ("pitch", 0, 50.0f), { { "pitch_mix", 35.0f } },
                      moduleInMode ("reverb", 8, 65.0f), { { "reverb_mix", 35.0f } } }),
                  "Backwards voices from another room, an octave higher"),

            flip ("Acid Oleander", { "phaser", "dist", "delay" }, join ({
                      moduleInMode ("phaser", 2, 100.0f), { { "phaser_mix", 60.0f } },
                      moduleInMode ("dist", 2, 75.0f), { { "dist_mix", 65.0f } },
                      moduleInMode ("delay", 3, 100.0f), { { "delay_mix", 35.0f }, { "delay_feedback", 70.0f }, { "delay_output", -3.0f } } }),
                  "Screaming filter sweep with dark analog echoes"),

            flip ("Melting Poppy", { "halftime", "modulation", "delay" }, join ({
                      moduleInMode ("halftime", 6, 85.0f), { { "halftime_division", 3.0f } },
                      moduleInMode ("modulation", 2, 85.0f),
                      moduleInMode ("delay", 2, 100.0f), { { "delay_mix", 35.0f } } }),
                  "Drunk half speed, the pitch melts like wax"),

            flip ("Pirate Snapdragon", { "scatter", "lofi", "bitcrusher" }, join ({
                      moduleInMode ("scatter", 3, 85.0f), { { "scatter_seed", 1977.0f }, { "scatter_output", 4.5f } },
                      moduleInMode ("lofi", 3, 85.0f),
                      moduleInMode ("bitcrusher", 3, 65.0f), { { "bitcrusher_mix", 60.0f } } }),
                  "A pirate radio losing its signal"),

            flip ("Infinite Lily", { "granular", "delay", "reverb" }, join ({
                      moduleInMode ("granular", 0, 85.0f), { { "granular_mix", 85.0f } },
                      moduleInMode ("delay", 4, 100.0f), { { "delay_mix", 50.0f }, { "delay_feedback", 80.0f }, { "delay_output", 5.0f } },
                      moduleInMode ("reverb", 8, 75.0f), { { "reverb_mix", 55.0f } } }),
                  "The melody dissolves into a cloud that never lands"),

            flip ("Robot Nightshade", { "flanger", "modulation", "bitcrusher" }, join ({
                      moduleInMode ("flanger", 2, 100.0f), { { "flanger_mix", 60.0f }, { "flanger_output", 4.0f } },
                      moduleInMode ("modulation", 1, 65.0f),
                      moduleInMode ("bitcrusher", 3, 75.0f), { { "bitcrusher_mix", 70.0f } } }),
                  "Metal tubes, hard pulse, broken circuits"),

            flip ("Mutant Hellebore", { "mutation", "dist", "delay" }, join ({
                      moduleInMode ("mutation", 1, 90.0f), { { "mutation_gene", 4242.0f } },
                      moduleInMode ("dist", 4, 60.0f), { { "dist_mix", 40.0f } },
                      moduleInMode ("delay", 4, 100.0f), { { "delay_mix", 35.0f } } }),
                  "The melody rewrites itself every two bars, saturated"),

            flip ("Voltage Dracaena", { "dist", "eq", "pumper" }, join ({
                      moduleInMode ("dist", 5, 75.0f), { { "dist_mix", 75.0f } },
                      moduleInMode ("eq", 4, 55.0f), { { "eq_mix", 60.0f } },
                      moduleInMode ("pumper", 4, 30.0f), { { "pumper_division", 1.0f }, { "pumper_depth", 50.0f } } }),
                  "Pushed to the limit, bright and gated"),

            flip ("Drowned Narcissus", { "halftime", "delay", "reverb" }, join ({
                      moduleInMode ("halftime", 7, 60.0f), { { "halftime_division", 3.0f } },
                      moduleInMode ("delay", 3, 100.0f), { { "delay_mix", 45.0f }, { "delay_feedback", 60.0f }, { "delay_output", 4.0f } },
                      moduleInMode ("reverb", 7, 70.0f), { { "reverb_mix", 40.0f } } }),
                  "The tape stops, again and again, under water"),

            flip ("Carnivore Sundew", { "reverse", "pitch", "dist" }, join ({
                      moduleInMode ("reverse", 4, 70.0f), { { "reverse_mix", 100.0f } },
                      moduleInMode ("pitch", 4, 60.0f), { { "pitch_mix", 60.0f } },
                      moduleInMode ("dist", 1, 75.0f), { { "dist_mix", 70.0f } } }),
                  "Backwards triplets with a sub that bites"),
        };
    }

    // v13 P2 : Chorus refait (Classic 2 voix, Wide 4, Ensemble 6) : le nombre de voix suit le mode du preset.
    void chorusVoicesFromMode (FactoryPreset& preset)
    {
        if (! preset.chain.contains ("chorus"))
            return;

        float mode = 0.0f;

        for (const auto& [id, value] : preset.values)
            if (id == "chorus_mode")
                mode = value;

        preset.values.push_back ({ "chorus_voices", juce::jlimit (0.0f, 2.0f, mode) });
    }

    std::vector<FactoryPreset> allFactoryPresets()
    {
        auto presets = withExtras (makeFactoryPresets());

        for (auto& p : presets)
            chorusVoicesFromMode (p);

        for (auto& p : makeFlipPresets())
            presets.push_back (std::move (p));

        return presets;
    }
}

PresetManager::PresetManager (juce::AudioProcessorValueTreeState& state)
    : apvts (state), presets (allFactoryPresets())
{
}

bool PresetManager::isFlip (int index) const
{
    return juce::isPositiveAndBelow (index, getNumPresets()) && presets[(size_t) index].isFlip();
}

juce::String PresetManager::getDescription (int index) const
{
    return juce::isPositiveAndBelow (index, getNumPresets()) ? presets[(size_t) index].description : juce::String();
}

int PresetManager::browseStep (int current, int delta) const
{
    std::vector<int> order;

    for (int i = 0; i < getNumPresets(); ++i)
        if (presets[(size_t) i].isFlip())
            order.push_back (i);

    for (const auto* tag : { "", "Melody", "Bass" })
        for (int i = 0; i < getNumPresets(); ++i)
            if (! presets[(size_t) i].isFlip() && presets[(size_t) i].tag == tag)
                order.push_back (i);

    for (int i = 0; i < getNumPresets(); ++i)  // étiquette inconnue : à la fin, jamais perdue
        if (std::find (order.begin(), order.end(), i) == order.end())
            order.push_back (i);

    const auto count = (int) order.size();
    const auto at = (int) (std::find (order.begin(), order.end(), current) - order.begin());

    if (at >= count)
        return order[(size_t) (delta >= 0 ? 0 : count - 1)];

    return order[(size_t) (((at + delta) % count + count) % count)];
}

juce::String PresetManager::getTag (int index) const
{
    return juce::isPositiveAndBelow (index, getNumPresets()) ? presets[(size_t) index].tag : juce::String();
}

juce::String PresetManager::getName (int index) const
{
    return juce::isPositiveAndBelow (index, getNumPresets()) ? presets[(size_t) index].name : juce::String();
}

void PresetManager::markClean()
{
    cleanValues.clear();

    for (auto* parameter : apvts.processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter))
            if (! isGlobal (ranged->getParameterID()))
                cleanValues.push_back (ranged->getValue());

    cleanChain = apvts.state.getProperty (StateIDs::chain).toString();
}

bool PresetManager::isModified() const
{
    if (cleanValues.empty())
        return false;

    size_t i = 0;

    for (auto* parameter : apvts.processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter))
            if (! isGlobal (ranged->getParameterID()))
                if (i >= cleanValues.size() || std::abs (ranged->getValue() - cleanValues[i++]) > 1.0e-4f)
                    return true;

    return apvts.state.getProperty (StateIDs::chain).toString() != cleanChain;
}

int PresetManager::getCurrentIndex() const
{
    if (isUserPreset())
        return -1;

    const auto name = getCurrentName();

    for (int i = 0; i < getNumPresets(); ++i)
        if (presets[(size_t) i].name == name)
            return i;

    return -1;
}

juce::String PresetManager::getCurrentName() const
{
    const auto name = apvts.state.getProperty (StateIDs::preset).toString();
    return name.isEmpty() ? presets.front().name : name;
}

void PresetManager::load (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPresets()))
        return;

    apply (presets[(size_t) index], nullptr);
}

void PresetManager::apply (const FactoryPreset& preset, const juce::StringArray* visibleIds)
{

    // Valeur finale de chaque paramètre : son défaut, puis les réglages du preset. Le volume de sortie et le
    // bypass global ne font pas partie d'un preset.
    // On calcule tout avant d'écrire : un module allumé dans les deux presets n'est jamais éteint puis rallumé,
    // et seuls les paramètres qui changent vraiment sont envoyés à l'hôte, chacun dans un geste.
    const auto& parameters = apvts.processor.getParameters();
    std::vector<float> targets ((size_t) parameters.size(), -1.0f);

    for (auto* parameter : parameters)
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter))
            if (! isGlobal (ranged->getParameterID()))
                targets[(size_t) ranged->getParameterIndex()] = ranged->getDefaultValue();

    for (const auto& [id, value] : preset.values)
    {
        if (auto* parameter = apvts.getParameter (id))
            targets[(size_t) parameter->getParameterIndex()] = parameter->convertTo0to1 (value);
        else
            jassertfalse;  // id inconnu dans la liste des presets
    }

    if (onBeforeLoad != nullptr)
        onBeforeLoad (preset.name);

    // Ancien chargement (tout au défaut puis le preset, sans geste), gardé pour comparer dans l'hôte.
    if (Diagnostics::legacy ("load"))
    {
        for (auto* parameter : parameters)
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter))
                if (! isGlobal (ranged->getParameterID()))
                    ranged->setValueNotifyingHost (ranged->getDefaultValue());

        for (const auto& [id, value] : preset.values)
            if (auto* parameter = apvts.getParameter (id))
                parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));

        apvts.state.setProperty (StateIDs::chain, preset.chain.joinIntoString (" "), nullptr);
        apvts.state.setProperty (StateIDs::preset, preset.name, nullptr);
        return;
    }

    for (auto* parameter : parameters)
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter))
            if (const auto target = targets[(size_t) ranged->getParameterIndex()]; target >= 0.0f)
                ParameterWrite::normalised (*ranged, target);

    apvts.state.setProperty (StateIDs::chain, preset.chain.joinIntoString (" "), nullptr);
    apvts.state.setProperty (StateIDs::preset, preset.name, nullptr);
    apvts.state.setProperty (StateIDs::presetSource, visibleIds != nullptr ? "user" : "factory", nullptr);
    markClean();

    // Preset utilisateur : il porte ses effets affichés (v12 §7.3).
    if (visibleIds != nullptr)
    {
        apvts.state.setProperty (StateIDs::visible, ModuleSets::format (*visibleIds), nullptr);
        return;
    }

    // Un preset qui allume un effet masqué le réaffiche (brief v9 §8). Les effets affichés restent sinon ceux
    // de l'instance : ils ne font pas partie du preset.
    {
        // Nouvelle instance sans liste enregistrée : on part des effets « visibles par défaut » (sinon les effets
        // du preset, ex. Bitcrusher et Granular de Crushed Dahlia, restaient cachés).
        juce::StringArray visible;

        if (apvts.state.hasProperty (StateIDs::visible))
            visible = ModuleSets::parse (apvts.state.getProperty (StateIDs::visible));
        else if (auto* chrysalis = dynamic_cast<ChrysalisProcessor*> (&apvts.processor))
        {
            const auto shown = chrysalis->getVisibleModules();
            const auto& modules = chrysalis->getRack().getModules();

            for (size_t i = 0; i < modules.size(); ++i)
                if (shown[i])
                    visible.add (modules[i]->getInfo().id);
        }

        juce::StringArray revealed;

        for (const auto& id : preset.chain)
        {
            const auto on = std::find_if (preset.values.begin(), preset.values.end(),
                                          [&id] (const auto& v) { return v.first == id + "_on"; });

            if (on != preset.values.end() && on->second >= 0.5f && ! visible.contains (id))
            {
                visible.add (id);
                revealed.add (id);
            }
        }

        if (! revealed.isEmpty())
        {
            apvts.state.setProperty (StateIDs::visible, ModuleSets::format (visible), nullptr);

            if (onModulesRevealed != nullptr)
                onModulesRevealed (revealed);
        }
    }
}

bool PresetManager::isGlobal (const juce::String& parameterId)
{
    return parameterId == ParamIDs::outputGain || parameterId == ParamIDs::bypass || parameterId.startsWith ("opt_");
}
