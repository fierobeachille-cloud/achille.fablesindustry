#pragma once

#include "CompressorChain.h"

#include <array>

// COMPRESS (0..1) -> réglages des trois étages (fiche § 05). Une table de points de contrôle par grandeur, aux positions
// 0, 30, 50, 70, 85 et 100 %, reliés par une interpolation cubique monotone (Fritsch-Carlson) : chaque grandeur a sa
// propre courbe, jamais une droite commune. Les seuils sont placés pour une voix calibrée vers -18 dBFS RMS (le niveau
// où AUTO INPUT amène la voix) ; ils ont été trouvés par la calibration automatique (Tests.exe "[.calibrate]") qui vise
// le milieu des fourchettes de la fiche sur les voix de référence, puis vérifiés par Tests.exe "[macro]".
// À 0 % le chemin traité est contourné (voir le processeur) ; les points à 0 % assurent seulement une entrée en douceur.
namespace MacroCurves
{
    inline constexpr std::array<float, 6> positions { 0.0f, 0.30f, 0.50f, 0.70f, 0.85f, 1.0f };

    struct Table
    {
        std::array<float, 6> values;

        // Interpolation monotone de Fritsch-Carlson (pas de dépassement entre deux points).
        float at (float x) const noexcept
        {
            x = juce::jlimit (0.0f, 1.0f, x);
            size_t k = 0;

            while (k < 4 && x > positions[k + 1])
                ++k;

            const auto tangent = [this] (size_t i)
            {
                auto secant = [this] (size_t j) { return (values[j + 1] - values[j]) / (positions[j + 1] - positions[j]); };

                if (i == 0)
                    return secant (0);

                if (i == 5)
                    return secant (4);

                const auto a = secant (i - 1), b = secant (i);

                if (a * b <= 0.0f)
                    return 0.0f;

                // Moyenne harmonique pondérée (garantit la monotonie).
                const auto h0 = positions[i] - positions[i - 1], h1 = positions[i + 1] - positions[i];
                const auto w1 = 2.0f * h1 + h0, w2 = h1 + 2.0f * h0;
                return (w1 + w2) / (w1 / a + w2 / b);
            };

            const auto h = positions[k + 1] - positions[k];
            const auto t = (x - positions[k]) / h;
            const auto t2 = t * t, t3 = t2 * t;
            return (2.0f * t3 - 3.0f * t2 + 1.0f) * values[k] + (t3 - 2.0f * t2 + t) * h * tangent (k)
                 + (-2.0f * t3 + 3.0f * t2) * values[k + 1] + (t3 - t2) * h * tangent (k + 1);
        }
    };

    //                                 0 %     30 %    50 %    70 %    85 %    100 %
    inline constexpr Table fetThreshold     { {  -5.0f, -13.3f, -17.6f, -21.2f, -25.0f, -27.7f } };  // dBFS, recalibré (hold)
    inline constexpr Table fetRatio         { {  4.0f,   4.5f,   5.5f,   6.5f,   7.2f,   8.0f } };
    // Attaque bien plus rapide qu'avant (0,8-0,2 ms -> 0,3-0,1 ms) + un maintien (hold) qui monte avec COMPRESS : le front
    // du transitoire est attrapé tout de suite et la réduction reste engagée ensuite (moins de transitoires qui fuient,
    // son plus stable et plus rond). Le hold reste <= 6 ms (une période d'environ 170 Hz) pour ne pas ternir les graves.
    // Brief V3 § 6 : attaque encore un peu plus rapide au-dessus de 30 % (0,25-0,1 ms -> 0,2-0,07 ms) et plafond
    // instantané un peu plus serré, pour que les pics restent tenus quand AUTO GAIN remonte le niveau moyen.
    inline constexpr Table fetAttack        { {  0.3f,   0.2f,   0.15f,  0.11f,  0.09f,  0.07f } };  // ms
    inline constexpr Table fetHold          { {  0.0f,   2.0f,   3.0f,   4.0f,   5.0f,   6.0f } };  // ms
    inline constexpr Table fetRelease       { { 160.0f, 150.0f, 130.0f, 110.0f, 95.0f,  80.0f } };  // ms
    // Seconde phase de retour du FET (lente) et son poids : une seule exponentielle sur 15 à 20 dB de réduction donne
    // du pompage à la cadence des syllabes. Le poids monte avec COMPRESS, et à l'intérieur de l'étage avec la
    // profondeur tenue : une petite réduction revient vite, une grosse respire.
    inline constexpr Table fetSlowRelease   { { 300.0f, 320.0f, 380.0f, 450.0f, 520.0f, 600.0f } };  // ms
    inline constexpr Table fetSlowWeight    { {   0.0f,  0.10f,  0.15f,  0.20f,  0.22f,  0.25f } };
    // Genou du plafond instantané du FET (Dynamics::InstantCeiling) : large = arrondit à peine, étroit = attrape tôt
    // et ferme. Il se resserre avec COMPRESS, comme la promesse du knob. À 0 % le plafond est éteint (le chemin est
    // contourné de toute façon). Le plafond lui-même se pose tout seul sur la crête que le FET tient déjà : il ne
    // touche rien en régime installé. Brief V3 : genoux resserrés d'environ 0,6 dB (6 / 5 / 4 / 3,5 / 3 avant).
    inline constexpr Table fetCeiling       { {   0.0f,   5.0f,   4.0f,   3.2f,   2.7f,   2.4f } };  // dB de genou
    inline constexpr Table optoThreshold    { { -14.0f, -21.2f, -29.4f, -35.6f, -41.2f, -46.1f } };  // dBFS RMS
    inline constexpr Table optoRatio        { {  3.0f,   3.0f,   3.2f,   3.5f,   3.8f,   4.0f } };
    // Attaque OPTO plus rapide (demande d'Achille, 28/10/2026 : 30-10 ms -> 16-5 ms, détecteur RMS 15 -> 8 ms) : après un
    // son fort, le nivellement se pose en ~30 ms au lieu de ~80 ms (Tests.exe "[.attack-report]"). La branche PARALLEL
    // n'était pas en cause : elle reste sous le niveau installé dès le début du son.
    inline constexpr Table optoAttack       { { 16.0f,  14.0f,  12.0f,   9.0f,   7.0f,   5.0f } };  // ms
    inline constexpr Table optoSaturation   { {  0.0f,   0.15f,  0.3f,   0.5f,   0.75f,  1.0f } };
    inline constexpr Table parallelThreshold{ { -10.0f, -20.2f, -26.6f, -33.9f, -40.3f, -46.1f } };  // dBFS
    inline constexpr Table parallelMakeup   { {   3.6f,   3.6f,   3.6f,   5.0f,   6.0f,   7.0f } };  // dB
    inline constexpr Table limiterThreshold { { -12.0f, -16.9f, -22.5f, -27.6f, -32.6f, -37.0f } };  // dBFS
    inline constexpr Table parallelRatio    { {  8.0f,   8.0f,   9.0f,  10.0f,  11.0f,  12.0f } };
    inline constexpr Table parallelAttack   { {  5.0f,   4.5f,   3.5f,   2.5f,   1.8f,   1.0f } };  // ms
    inline constexpr Table parallelRelease  { { 160.0f, 150.0f, 130.0f, 100.0f, 80.0f,  60.0f } };  // ms
    // Maintien court et seconde phase de retour de la branche parallèle : la densité cesse de repartir à zéro à
    // chaque syllabe (c'est ce qui remontait l'agressivité quand le mélange atteint 42 %).
    inline constexpr Table parallelHold     { {   0.0f,   1.0f,   1.5f,   2.0f,   2.5f,   3.0f } };  // ms
    inline constexpr Table parallelSlowRel  { { 300.0f, 300.0f, 320.0f, 350.0f, 380.0f, 400.0f } };  // ms
    inline constexpr Table parallelSlowW    { {   0.0f,  0.12f,  0.18f,  0.22f,  0.25f,  0.28f } };
    inline constexpr Table blend            { {  0.0f,   0.075f, 0.16f,  0.26f,  0.34f,  0.42f } };
    // Compensation de volume (dB) d'AUTO GAIN : perte de volume pondéré K de la chaîne à RELEASE x 1,00, moyenne des
    // voix de référence à -18 dBFS RMS (Tests.exe "[.calibrate-makeup]").
    inline constexpr Table makeupEstimate   { {   0.0f,   5.3f,  11.15f, 16.5f,  21.7f,  26.25f } };

    // RELEASE (brief V2 § 5) : multiplicateur relatif des retours du FET, de l'OPTO (ses deux phases et toute sa
    // plage dépendante du programme) et du compresseur PARALLEL. Les attaques, les rapports et le limiteur de pics ne
    // bougent pas. Le centre du knob (x 1,00) est la référence, un peu plus lente que les tables ci-dessus (x 1,15) ;
    // la course va de x 0,65 à x 1,30 de cette référence, soit x 0,75 à x 1,5 des tables.
    inline constexpr float referenceRelease = 1.15f;
    inline constexpr float releaseMin = 0.65f, releaseMax = 1.30f;

    inline CompressorChain::Settings settingsFor (float compress, float release = 1.0f) noexcept
    {
        const auto r = referenceRelease * juce::jlimit (releaseMin, releaseMax, release);
        CompressorChain::Settings s;
        s.fet = { fetThreshold.at (compress), fetRatio.at (compress), 6.0f, fetAttack.at (compress), r * fetRelease.at (compress),
                  fetHold.at (compress), r * fetSlowRelease.at (compress), fetSlowWeight.at (compress),
                  fetCeiling.at (compress) };
        s.opto.thresholdDb = optoThreshold.at (compress);
        s.opto.ratio = optoRatio.at (compress);
        s.opto.kneeDb = 12.0f;
        s.opto.attackMs = optoAttack.at (compress);
        s.opto.saturation = optoSaturation.at (compress);
        s.opto.fastReleaseMs *= r;
        s.opto.slowReleaseMinMs *= r;
        s.opto.slowReleaseMaxMs *= r;
        s.parallel.thresholdDb = parallelThreshold.at (compress);
        s.parallel.ratio = parallelRatio.at (compress);
        s.parallel.kneeDb = 4.0f;
        s.parallel.attackMs = parallelAttack.at (compress);
        s.parallel.releaseMs = r * parallelRelease.at (compress);
        s.parallel.holdMs = parallelHold.at (compress);
        s.parallel.slowReleaseMs = r * parallelSlowRel.at (compress);
        s.parallel.slowWeight = parallelSlowW.at (compress);
        s.parallel.makeupDb = parallelMakeup.at (compress);
        s.parallel.limiterThresholdDb = limiterThreshold.at (compress);
        s.blend = blend.at (compress);
        return s;
    }
}
