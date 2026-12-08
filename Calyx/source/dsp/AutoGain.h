#pragma once

#include "MacroCurves.h"

// AUTO GAIN (brief « Auto Gain & Listen » § 1) : compensation prédictive, calculée uniquement à partir des réglages,
// jamais du signal. À réglages constants, elle est constante : elle ne suit ni les crêtes, ni le RMS, ni les
// alternances couplet / refrain. Elle s'ajoute au knob OUTPUT (gain final = AUTO GAIN + OUTPUT, en dB) et n'y est
// jamais écrite.
// - COMPRESS : table de la perte de volume pondéré K de la chaîne (MacroCurves::makeupEstimate), mesurée sur les voix
//   de référence calibrées à -18 dBFS RMS (le niveau où LISTEN amène la voix), Tests.exe "[.calibrate-makeup]".
// - BRIGHTNESS : la cloche à 380 Hz retire plus de volume pondéré K que le plateau à 6 kHz n'en ajoute (3,1 à 3,7 dB
//   mesurés à 100 %, proportionnel).
// - RELEASE (moins de 0,25 dB d'écart sur toute sa course) et INPUT (la table suppose la voix calibrée) ne sont pas
//   pris en compte : aucune mesure du programme pour le faire de façon fiable.
// - Plage : 0 à +30 dB.
class AutoGain
{
public:
    static constexpr float minDb = 0.0f, maxDb = 30.0f;
    static constexpr float brightnessMakeupDb = 3.35f;

    // Valeur de COMPRESS (0..1) lissée, à chaque intervalle de contrôle.
    void setCompress (float compress) noexcept { compressDb = MacroCurves::makeupEstimate.at (compress); }

    // BRIGHTNESS (0..1).
    void setBrightness (float amount) noexcept { brightnessDb = brightnessMakeupDb * juce::jlimit (0.0f, 1.0f, amount); }

    float getBrightnessDb() const noexcept { return brightnessDb; }
    float getGainDb() const noexcept { return juce::jlimit (minDb, maxDb, compressDb + brightnessDb); }

private:
    float compressDb = 0.0f, brightnessDb = 0.0f;
};
