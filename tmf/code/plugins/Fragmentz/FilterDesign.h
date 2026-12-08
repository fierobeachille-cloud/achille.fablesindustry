#pragma once

#include <cmath>
#include <complex>
#include <array>
#include <algorithm>

// Calcul des filtres de Fragmentz (double précision).
// - Cloche, passe-haut, passe-bas, passe-bande : filtres « matched » de Martin Vicanek (« Matched Second Order
//   Digital Filters », 2016) : pôles par invariance impulsionnelle, zéros calculés pour coller à la courbe analogique.
//   Pas de resserrement près de Nyquist, contrairement aux filtres classiques (transformée bilinéaire).
// - Tilt : plateau Butterworth « matched » de Vicanek (« Matched Two-Pole Digital Shelving Filters », 2024/2025).
// - Plateaux avec Q et coupe-bande : formules RBJ (Audio EQ Cookbook, W3C).
// Formules réécrites d'après les articles (aucun code copié).
namespace frz
{
    constexpr double pi = 3.14159265358979323846;

    struct Biquad
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;

        // Réponse complexe à la pulsation w (radians par échantillon).
        std::complex<double> response (double w) const noexcept
        {
            const std::complex<double> z1 = std::polar (1.0, -w);
            const std::complex<double> z2 = z1 * z1;
            return (b0 + b1 * z1 + b2 * z2) / (1.0 + a1 * z1 + a2 * z2);
        }
    };

    enum class BandType { bell = 0, lowShelf, highShelf, lowCut, highCut, notch, bandPass, tilt };
    constexpr int numBandTypes = 8;

    // Pentes des coupe-bas / coupe-haut (dB par octave), index du paramètre « slope ».
    constexpr std::array<int, 6> slopeDb { 6, 12, 18, 24, 36, 48 };
    constexpr int maxSections = 4;

    inline bool hasGain (BandType t) noexcept
    {
        return t == BandType::bell || t == BandType::lowShelf || t == BandType::highShelf || t == BandType::tilt;
    }

    inline bool isCut (BandType t) noexcept { return t == BandType::lowCut || t == BandType::highCut; }

    namespace detail
    {
        struct Poles { double a1, a2; };

        // Pôles d'un passe-bas analogique de pulsation w0 et de qualité Q, par invariance impulsionnelle (éq. 12).
        inline Poles impulseInvariantPoles (double w0, double Q) noexcept
        {
            const double q = 0.5 / Q;
            const double e = std::exp (-q * w0);
            double a1;
            if (q <= 1.0)
                a1 = -2.0 * e * std::cos (std::sqrt (1.0 - q * q) * w0);
            else
                a1 = -2.0 * e * std::cosh (std::sqrt (q * q - 1.0) * w0);
            return { a1, std::exp (-2.0 * q * w0) };
        }

        struct Phis { double p0, p1, p2; };
        inline Phis phis (double w0) noexcept
        {
            const double s = std::sin (0.5 * w0);
            const double p1 = s * s;
            const double p0 = 1.0 - p1;
            return { p0, p1, 4.0 * p0 * p1 };
        }
    }

    // Passe-bas « matched » (section 4.1).
    inline Biquad matchedLowpass (double w0, double Q) noexcept
    {
        const auto [a1, a2] = detail::impulseInvariantPoles (w0, Q);
        const auto [p0, p1, p2] = detail::phis (w0);
        const double A0 = (1.0 + a1 + a2) * (1.0 + a1 + a2);
        const double A1 = (1.0 - a1 + a2) * (1.0 - a1 + a2);
        const double A2 = -4.0 * a2;
        const double R1 = (A0 * p0 + A1 * p1 + A2 * p2) * Q * Q;
        const double B0 = A0;
        const double B1 = std::max (0.0, (R1 - B0 * p0) / p1);
        Biquad c;
        c.b0 = 0.5 * (std::sqrt (B0) + std::sqrt (B1));
        c.b1 = std::sqrt (B0) - c.b0;
        c.b2 = 0.0;
        c.a1 = a1;
        c.a2 = a2;
        return c;
    }

    // Passe-haut « matched » (section 4.2).
    inline Biquad matchedHighpass (double w0, double Q) noexcept
    {
        const auto [a1, a2] = detail::impulseInvariantPoles (w0, Q);
        const auto [p0, p1, p2] = detail::phis (w0);
        const double A0 = (1.0 + a1 + a2) * (1.0 + a1 + a2);
        const double A1 = (1.0 - a1 + a2) * (1.0 - a1 + a2);
        const double A2 = -4.0 * a2;
        Biquad c;
        c.b0 = std::sqrt (std::max (0.0, A0 * p0 + A1 * p1 + A2 * p2)) / (4.0 * p1) * Q;
        c.b1 = -2.0 * c.b0;
        c.b2 = c.b0;
        c.a1 = a1;
        c.a2 = a2;
        return c;
    }

    // Passe-bande « matched », gain 1 au centre (section 4.3).
    inline Biquad matchedBandpass (double w0, double Q) noexcept
    {
        const auto [a1, a2] = detail::impulseInvariantPoles (w0, Q);
        const auto [p0, p1, p2] = detail::phis (w0);
        const double A0 = (1.0 + a1 + a2) * (1.0 + a1 + a2);
        const double A1 = (1.0 - a1 + a2) * (1.0 - a1 + a2);
        const double A2 = -4.0 * a2;
        const double R1 = A0 * p0 + A1 * p1 + A2 * p2;
        const double R2 = -A0 + A1 + 4.0 * (p0 - p1) * A2;
        const double B2 = (R1 - R2 * p1) / (4.0 * p1 * p1);
        const double B1 = std::max (0.0, R2 + 4.0 * (p1 - p0) * B2);
        Biquad c;
        c.b1 = -0.5 * std::sqrt (B1);
        c.b0 = 0.5 * (std::sqrt (std::max (0.0, B2 + c.b1 * c.b1)) - c.b1);
        c.b2 = -c.b0 - c.b1;
        c.a1 = a1;
        c.a2 = a2;
        return c;
    }

    // Cloche « matched » (section 4.4) : gain linéaire G au centre, 1 en continu.
    inline Biquad matchedPeak (double w0, double Q, double G) noexcept
    {
        if (std::abs (G - 1.0) < 1.0e-9)
            return {};

        // Le dénominateur du prototype a une qualité Q·√G (éq. 42).
        const auto [a1, a2] = detail::impulseInvariantPoles (w0, Q * std::sqrt (G));
        const auto [p0, p1, p2] = detail::phis (w0);
        const double A0 = (1.0 + a1 + a2) * (1.0 + a1 + a2);
        const double A1 = (1.0 - a1 + a2) * (1.0 - a1 + a2);
        const double A2 = -4.0 * a2;
        const double G2 = G * G;
        const double B0 = A0;
        const double R1 = (A0 * p0 + A1 * p1 + A2 * p2) * G2;
        const double R2 = (-A0 + A1 + 4.0 * (p0 - p1) * A2) * G2;
        const double B2 = (R1 - R2 * p1 - B0) / (4.0 * p1 * p1);
        const double B1 = std::max (0.0, R2 + B0 + 4.0 * (p1 - p0) * B2);

        // Éq. 29 (zéros dans le cercle unité : phase minimale).
        const double sB0 = std::sqrt (B0), sB1 = std::sqrt (B1);
        const double W = 0.5 * (sB0 + sB1);
        Biquad c;
        c.b0 = 0.5 * (W + std::sqrt (std::max (0.0, W * W + B2)));
        c.b1 = 0.5 * (sB0 - sB1);
        c.b2 = -B2 / (4.0 * c.b0);
        c.a1 = a1;
        c.a2 = a2;
        return c;
    }

    // Plateau aigu Butterworth « matched » (Vicanek 2024, annexe A.1). fc en fraction de Nyquist, G gain linéaire.
    inline Biquad matchedHighShelf (double fc, double gain) noexcept
    {
        const double g = std::abs (1.0 - gain) < 1.0e-6 ? 1.00001 : gain;
        const double invg = 1.0 / g;
        const double halfPi = 0.5 * pi;
        const double fc4 = fc * fc * fc * fc;
        const double hny = (fc4 + g) / (fc4 + invg);
        const double f1 = fc / std::sqrt (0.160 + 1.543 * fc * fc);
        const double f14 = f1 * f1 * f1 * f1;
        const double h1 = (fc4 + f14 * g) / (fc4 + f14 * invg);
        const double phi1 = std::pow (std::sin (halfPi * f1), 2.0);
        const double f2 = fc / std::sqrt (0.947 + 3.806 * fc * fc);
        const double f24 = f2 * f2 * f2 * f2;
        const double h2 = (fc4 + f24 * g) / (fc4 + f24 * invg);
        const double phi2 = std::pow (std::sin (halfPi * f2), 2.0);
        const double d1 = (h1 - 1.0) * (1.0 - phi1);
        const double c11 = -phi1 * d1;
        const double c12 = phi1 * phi1 * (hny - h1);
        const double d2 = (h2 - 1.0) * (1.0 - phi2);
        const double c21 = -phi2 * d2;
        const double c22 = phi2 * phi2 * (hny - h2);
        const double alfa1 = (c22 * d1 - c12 * d2) / (c11 * c22 - c12 * c21);
        const double aa1 = (d1 - c11 * alfa1) / c12;
        const double bb1 = hny * aa1;
        const double aa2 = 0.25 * (alfa1 - aa1);
        const double bb2 = 0.25 * (alfa1 - bb1);
        const double v = 0.5 * (1.0 + std::sqrt (std::max (0.0, aa1)));
        const double w = 0.5 * (1.0 + std::sqrt (std::max (0.0, bb1)));
        const double a0 = 0.5 * (v + std::sqrt (std::max (0.0, v * v + aa2)));
        const double inva0 = 1.0 / a0;
        Biquad c;
        c.a1 = (1.0 - v) * inva0;
        c.a2 = -0.25 * aa2 * inva0 * inva0;
        c.b0 = 0.5 * (w + std::sqrt (std::max (0.0, w * w + bb2))) * inva0;
        c.b1 = (1.0 - w) * inva0;
        c.b2 = (-0.25 * bb2 / (c.b0 * a0)) * inva0;
        return c;
    }

    // Plateaux RBJ (avec Q) et coupe-bande RBJ.
    inline Biquad rbjShelf (double w0, double Q, double dB, bool high) noexcept
    {
        const double A = std::pow (10.0, dB / 40.0);
        const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * Q);
        const double sA = 2.0 * std::sqrt (A) * alpha;
        double b0, b1, b2, a0, a1, a2;
        if (high)
        {
            b0 = A * ((A + 1) + (A - 1) * cw + sA);
            b1 = -2 * A * ((A - 1) + (A + 1) * cw);
            b2 = A * ((A + 1) + (A - 1) * cw - sA);
            a0 = (A + 1) - (A - 1) * cw + sA;
            a1 = 2 * ((A - 1) - (A + 1) * cw);
            a2 = (A + 1) - (A - 1) * cw - sA;
        }
        else
        {
            b0 = A * ((A + 1) - (A - 1) * cw + sA);
            b1 = 2 * A * ((A - 1) - (A + 1) * cw);
            b2 = A * ((A + 1) - (A - 1) * cw - sA);
            a0 = (A + 1) + (A - 1) * cw + sA;
            a1 = -2 * ((A - 1) + (A + 1) * cw);
            a2 = (A + 1) + (A - 1) * cw - sA;
        }
        return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
    }

    inline Biquad rbjNotch (double w0, double Q) noexcept
    {
        const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * Q);
        const double a0 = 1.0 + alpha;
        return { 1.0 / a0, -2.0 * cw / a0, 1.0 / a0, -2.0 * cw / a0, (1.0 - alpha) / a0 };
    }

    inline Biquad rbjBandpass (double w0, double Q) noexcept
    {
        const double alpha = std::sin (w0) / (2.0 * Q);
        const double a0 = 1.0 + alpha;
        return { alpha / a0, 0.0, -alpha / a0, -2.0 * std::cos (w0) / a0, (1.0 - alpha) / a0 };
    }

    // Premier ordre « matched » : pôle par invariance impulsionnelle, gain analogique respecté à Nyquist.
    inline Biquad matchedOnePole (double w0, bool highpass) noexcept
    {
        const double p = std::exp (-w0);
        const double r = pi / w0;
        Biquad c;
        c.a1 = -p;
        if (highpass)
        {
            const double hN = r / std::sqrt (1.0 + r * r);
            c.b0 = 0.5 * hN * (1.0 + p);
            c.b1 = -c.b0;
        }
        else
        {
            const double hN = 1.0 / std::sqrt (1.0 + r * r);
            c.b0 = 0.5 * ((1.0 - p) + hN * (1.0 + p));
            c.b1 = 0.5 * ((1.0 - p) - hN * (1.0 + p));
        }
        return c;
    }

    // Réglages d'une bande, prêts pour le calcul (fréquence en Hz, gain en dB).
    struct BandSettings
    {
        BandType type = BandType::bell;
        double freq = 1000.0, gainDb = 0.0, q = 0.707;
        int slope = 1;   // index dans slopeDb
    };

    // Sections d'une bande (jusqu'à 4 biquads). Renvoie le nombre de sections utilisées.
    inline int designBand (const BandSettings& s, double sampleRate, std::array<Biquad, maxSections>& out) noexcept
    {
        const double nyq = 0.5 * sampleRate;
        const double f = std::clamp (s.freq, 5.0, nyq * 0.995);
        const double w0 = 2.0 * pi * f / sampleRate;
        const double Q = std::clamp (s.q, 0.025, 40.0);
        const double G = std::pow (10.0, s.gainDb / 20.0);

        switch (s.type)
        {
            case BandType::bell:      out[0] = matchedPeak (w0, Q, G); return 1;
            case BandType::lowShelf:  out[0] = rbjShelf (std::min (w0, 0.98 * pi), Q, s.gainDb, false); return 1;
            case BandType::highShelf: out[0] = rbjShelf (std::min (w0, 0.98 * pi), Q, s.gainDb, true); return 1;
            case BandType::notch:     out[0] = rbjNotch (std::min (w0, 0.98 * pi), Q); return 1;
            case BandType::bandPass:  out[0] = matchedBandpass (w0, Q); return 1;
            case BandType::tilt:
            {
                // Tilt : plateau Butterworth de gain total G, recentré (−G/2 dans le grave, +G/2 dans l'aigu).
                if (std::abs (s.gainDb) < 1.0e-6) { out[0] = {}; return 1; }
                auto c = matchedHighShelf (f / nyq, G);
                const double k = 1.0 / std::sqrt (G);
                c.b0 *= k; c.b1 *= k; c.b2 *= k;
                out[0] = c;
                return 1;
            }
            case BandType::lowCut:
            case BandType::highCut:
            {
                const bool hp = s.type == BandType::lowCut;
                const int order = slopeDb[(size_t) std::clamp (s.slope, 0, (int) slopeDb.size() - 1)] / 6;
                int n = 0;
                if (order % 2 == 1)
                    out[(size_t) n++] = matchedOnePole (w0, hp);
                // Qualités Butterworth ; la plus résonante suit le Q de la bande (0,707 = neutre).
                const int pairs = order / 2;
                const double qScale = Q / 0.70710678118654752;
                for (int k = 0; k < pairs; ++k)
                {
                    const double bq = 1.0 / (2.0 * std::cos ((2.0 * (k + 1) - 1.0) * pi / (2.0 * order)));
                    const bool lastPair = k == pairs - 1;
                    const double qk = order == 2 ? Q : (lastPair ? bq * qScale : bq);
                    out[(size_t) n++] = hp ? matchedHighpass (w0, qk) : matchedLowpass (w0, qk);
                }
                return n;
            }
        }
        out[0] = {};
        return 1;
    }

    // Gain (dB) d'une bande à la fréquence fHz.
    inline double bandMagnitudeDb (const std::array<Biquad, maxSections>& sections, int numSections, double fHz, double sampleRate) noexcept
    {
        const double w = 2.0 * pi * fHz / sampleRate;
        double mag = 1.0;
        for (int i = 0; i < numSections; ++i)
            mag *= std::abs (sections[(size_t) i].response (w));
        return 20.0 * std::log10 (std::max (mag, 1.0e-12));
    }
}
