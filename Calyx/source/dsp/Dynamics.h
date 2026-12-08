#pragma once

#include <juce_core/juce_core.h>

#include <cmath>
#include <cstdint>
#include <cstring>

// Briques communes aux trois étages, écrites à partir de la théorie publiée :
// D. Giannoulis, M. Massberg, J. D. Reiss, « Digital Dynamic Range Compressor Design — A Tutorial and Analysis »,
// JAES 60 (6), 2012 : courbe statique à genou doux (éq. 4) et détecteur « lissé découplé » dans le domaine log (éq. 17).
// Aucun code tiers. Tout est en dB ; une réduction de gain (GR) est positive.
namespace Dynamics
{
    // log2 et exp2 rapides (C11, budget CPU) : précision relative ~1e-6, largement sous ce qui s'entend (-120 dB).
    // log2 : exposant lu dans les bits du float, mantisse ramenée autour de 1, puis polynôme de degré 7 en (m - 1)
    // (moindres carrés sur [0,707, 1,414], erreur 8e-7 ; pas de division).
    inline float fastLog2 (float x) noexcept
    {
        std::uint32_t bits;
        std::memcpy (&bits, &x, sizeof (bits));
        auto exponent = (int) ((bits >> 23) & 0xff) - 127;
        bits = (bits & 0x007fffffu) | 0x3f800000u;  // mantisse dans [1, 2)
        float m;
        std::memcpy (&m, &bits, sizeof (m));

        if (m > 1.41421356f)
            m *= 0.5f, ++exponent;  // mantisse dans [0,707, 1,414)

        const auto d = m - 1.0f;
        return (float) exponent
             + d * (1.4426995477f + d * (-0.7213615910f + d * (0.4804813071f + d * (-0.3595010345f
                 + d * (0.2975414032f + d * (-0.2680103197f + d * 0.1637200103f))))));
    }

    // exp2 : partie entière dans l'exposant, partie fractionnaire par un polynôme de degré 5 (erreur ~2e-7).
    inline float fastExp2 (float x) noexcept
    {
        x = juce::jlimit (-126.0f, 126.0f, x);
        const auto whole = std::floor (x);
        const auto f = x - whole;
        const auto p = 1.0f + f * (0.6931471806f + f * (0.2402265070f + f * (0.0555041087f + f * (0.0096181291f + f * 0.0013333558f))));
        const auto bits = (std::uint32_t) ((int) whole + 127) << 23;
        float scale;
        std::memcpy (&scale, &bits, sizeof (scale));
        return p * scale;
    }

    inline float gainToDb (float gain) noexcept { return 6.0205999133f * fastLog2 (juce::jmax (gain, 1.0e-12f)); }
    inline float powerToDb (float power) noexcept { return 3.0102999566f * fastLog2 (juce::jmax (power, 1.0e-24f)); }
    inline float dbToGain (float db) noexcept { return fastExp2 (db * 0.1660964047f); }

    // Coefficient d'un lissage du 1er ordre de constante de temps « ms » (63 % atteint en ms millisecondes).
    inline float coefficient (float ms, double sampleRate) noexcept
    {
        return ms <= 0.0f ? 0.0f : (float) std::exp (-1.0 / (0.001 * (double) ms * sampleRate));
    }

    // Courbe statique précalculée (pente et 1 / 2W calculés une fois par réglage, pas à chaque échantillon).
    struct Curve
    {
        float threshold = 0.0f, slope = 0.0f, knee = 0.0f, halfKnee = 0.0f, inverseTwoKnee = 0.0f;

        void set (float newThreshold, float ratio, float newKnee) noexcept
        {
            threshold = newThreshold;
            slope = 1.0f - 1.0f / juce::jmax (1.0f, ratio);
            knee = juce::jmax (0.0f, newKnee);
            halfKnee = 0.5f * knee;
            inverseTwoKnee = knee > 0.0f ? 1.0f / (2.0f * knee) : 0.0f;
        }

        float reduction (float x) const noexcept
        {
            const auto over = x - threshold;

            if (over < -halfKnee)
                return 0.0f;

            if (over <= halfKnee && knee > 0.0f)
            {
                const auto t = over + halfKnee;
                return slope * t * t * inverseTwoKnee;
            }

            return slope * over;
        }
    };

    // Courbe statique : réduction de gain (dB, >= 0) pour un niveau x (dB), seuil T, rapport R, genou W (dB).
    inline float reduction (float x, float threshold, float ratio, float knee) noexcept
    {
        const auto over = x - threshold;
        const auto slope = 1.0f - 1.0f / juce::jmax (1.0f, ratio);

        if (2.0f * over < -knee)
            return 0.0f;

        if (knee > 0.0f && 2.0f * std::abs (over) <= knee)
        {
            const auto t = over + 0.5f * knee;
            return slope * t * t / (2.0f * knee);
        }

        return slope * over;
    }

    // Détecteur lissé découplé : la réduction monte avec l'attaque, retombe avec le release, sans « marche » au passage.
    //
    // Option « hold » (maintien) : après un nouveau pic, la réduction reste à son maximum pendant holdSamples échantillons
    // avant de redescendre. Deux effets : la réduction reste engagée juste après un transitoire (le transitoire suivant ne
    // fuit pas), et l'enveloppe de détection ne suit plus chaque alternance d'une basse fréquence (moins de distorsion de
    // modulation sur les graves). holdSamples = 0 : comportement d'origine, à l'identique.
    //
    // Option « deux phases de retour » (slowRelease / slowWeight) : la réduction revient par deux chemins en parallèle,
    // un rapide et un lent, mélangés selon la profondeur atteinte. Une seule exponentielle donne du pompage ;
    // deux donnent une respiration. Le poids du chemin lent monte avec la réduction tenue (dépendance au programme),
    // comme la capacité d'un circuit qui se décharge d'autant plus longtemps qu'elle a été chargée.
    // slowWeight = 0 : comportement d'origine, à l'identique.
    struct SmoothDecoupled
    {
        float attack = 0.0f, release = 0.0f;  // coefficients (voir coefficient())
        float slowRelease = 0.0f, slowWeight = 0.0f, slowDepthDb = 10.0f;
        int holdSamples = 0;
        float held = 0.0f, value = 0.0f, slowHeld = 0.0f, slowValue = 0.0f;
        int heldCountdown = 0;

        float process (float target) noexcept
        {
            if (target >= held)
            {
                held = target;
                heldCountdown = holdSamples;  // nouveau pic : on réarme le maintien
            }
            else if (heldCountdown > 0)
            {
                --heldCountdown;              // maintien : held reste plat
            }
            else
            {
                held = release * held + (1.0f - release) * target;  // release
            }

            value = attack * value + (1.0f - attack) * held;

            if (slowWeight <= 0.0f)
                return value;

            // Chemin lent : même attaque (il ne retarde jamais la prise), retour beaucoup plus long.
            slowHeld = target >= slowHeld ? target : slowRelease * slowHeld + (1.0f - slowRelease) * target;
            slowValue = attack * slowValue + (1.0f - attack) * slowHeld;

            // Poids du chemin lent : nul sur une petite réduction, maximal au-delà de slowDepthDb.
            const auto depth = juce::jlimit (0.0f, 1.0f, slowValue / juce::jmax (1.0f, slowDepthDb));
            const auto w = slowWeight * depth;
            return (1.0f - w) * value + w * slowValue;
        }

        void reset() noexcept { held = value = slowHeld = slowValue = 0.0f; heldCountdown = 0; }
    };

    // Plafond instantané doux, qui suit le niveau de sortie de l'étage.
    //
    // Sans anticipation, une enveloppe lissée ne peut pas attraper le premier front d'un transitoire : il lui faut
    // trois constantes de temps pour sortir la réduction demandée (mesuré : 7 à 10 dB passaient pendant 0,3 à 1 ms,
    // docs/reports/analyse-dsp.md). Un gain calculé sur l'échantillon lui-même est, par nature, un façonnage de forme
    // d'onde : avec un genou large c'est une saturation douce, qui arrondit la crête au lieu de la laisser passer.
    //
    // Le plafond ne peut donc pas être fixe : il est placé au-dessus de ce que l'étage sort DÉJÀ. En régime installé,
    // pour un seuil T, un rapport R et une réduction GR, la sortie de l'étage vaut T + GR / (R - 1) ; le plafond se
    // met margeDb au-dessus de cette valeur. Conséquences :
    //   - en régime installé, rien ne dépasse le plafond : aucun façonnage, aucune harmonique ajoutée (vérifié par la
    //     mesure d'harmoniques) ;
    //   - pendant un transitoire, l'enveloppe est encore basse, donc le plafond est bas : le dépassement est arrondi
    //     tout de suite ;
    //   - à mesure que l'enveloppe monte, le plafond monte avec elle et le façonnage s'efface de lui-même. Le passage
    //     de relais entre le plafond et l'enveloppe est continu.
    struct InstantCeiling
    {
        float slope = 0.0f, knee = 0.0f, halfKnee = 0.0f, inverseTwoKnee = 0.0f;
        float perReduction = 0.0f;
        bool active = false;

        // ratio : fermeté du plafond. kneeDb : largeur du genou, le seul réglage musical (étroit = attrape tôt et
        // ferme, large = arrondit à peine). stageRatio : le rapport de l'étage, qui donne la pente de sa sortie.
        //
        // Le plafond est posé un DEMI-GENOU au-dessus de la sortie installée : le bas du genou tombe donc exactement
        // sur la crête installée, où la réduction ajoutée vaut zéro. Conséquence : en régime installé le façonnage est
        // nul (aucune harmonique, aucun repliement ajoutés, vérifié par docs/audit/ecoute/mesures.md) et il ne monte
        // que pour ce qui dépasse vraiment la crête que l'étage tient déjà.
        void set (float ratio, float kneeDb, float stageRatio) noexcept
        {
            slope = 1.0f - 1.0f / juce::jmax (1.0f, ratio);
            knee = juce::jmax (0.0f, kneeDb);
            halfKnee = 0.5f * knee;
            inverseTwoKnee = knee > 0.0f ? 1.0f / (2.0f * knee) : 0.0f;
            perReduction = 1.0f / juce::jmax (1.0e-3f, stageRatio - 1.0f);
            active = true;
        }

        void disable() noexcept { active = false; }

        // postDb : niveau de crête de l'échantillon APRÈS la réduction lissée de l'étage.
        // thresholdDb, smoothedGr : le seuil de l'étage et la réduction que son enveloppe demande en ce moment.
        float extraDb (float postDb, float thresholdDb, float smoothedGr) const noexcept
        {
            if (! active)
                return 0.0f;

            const auto over = postDb - (thresholdDb + smoothedGr * perReduction + halfKnee);

            if (over < -halfKnee)
                return 0.0f;

            if (over <= halfKnee && knee > 0.0f)
            {
                const auto t = over + halfKnee;
                return slope * t * t * inverseTwoKnee;
            }

            return slope * over;
        }
    };
}
