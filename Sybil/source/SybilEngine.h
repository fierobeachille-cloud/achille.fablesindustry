#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

// Moteur de Sybil (sans JUCE). Dé-esseur par événements, pas un compresseur :
//   1. analyse toutes les 2 ms (FFT courte) : énergie du corps de la voix (100 à 1500 Hz) et des aigus (2,5 à 16 kHz) ;
//   2. une suite de trames où les aigus dominent le corps est un événement : un S (30 ms ou plus) ou un transitoire
//      (T, K, clic de bouche). La frontière entre voyelle et S est apprise pendant l'écoute. Des aigus périodiques sont
//      ceux d'une note, jamais un S : une voyelle brillante est donc laissée (un Z, lui, a des aigus bruités) ;
//      L'attaque d'un K, d'un P ou d'un T a souvent son énergie sous 2,5 kHz : elle est repérée à part, sur une enveloppe
//      de 2 ms, et l'événement part du début exact du saut ;
//   3. grâce à l'avance de 120 ms, l'événement est mesuré AVANT de sortir. S'il dépasse le niveau visé par rapport à la
//      voix, il reçoit UN filtre fixe à phase linéaire, du début à la fin, avec des fondus courts (comme un clip gain) ;
//   4. hors événement, la sortie est l'entrée retardée, au bit près.
// Le temps réel ne fait aucune allocation : tout est réservé dans prepare().
namespace sybil
{
constexpr int kBands = 13;   // bande 0 = tout ce qui est sous 2 kHz
constexpr std::array<double, kBands> kEdges { 0, 2000, 2800, 3600, 4500, 5600, 7000, 8500, 10000, 11500, 13000, 15000, 17000 };

// Ce que l'écoute a retenu de la voix.
struct Profile
{
    bool ready = false;
    float voiceDb = -22.0f;      // niveau du corps de la voix
    float splitDb = 0.0f;        // frontière voyelle / S (aigus moins corps)
    float essDb = -8.0f;         // niveau habituel des S par rapport à la voix
    float essHz = 7000.0f;       // centre habituel des S (affichage)
    bool heardEss = false;       // assez de S entendus ; sinon essDb et essHz sont des valeurs moyennes
};

struct Settings
{
    float amount = 0.5f;         // 0..1
    float transients = 0.5f;     // 0..1 (0 = les transitoires sont laissés)
    float sensitivity = 0.0f;    // -6..+6 dB sur la frontière
    float rangeDb = 12.0f;       // baisse maximale
    float focus = 0.3f;          // 0 = tout le son baisse ; 1 = seulement les pics du S
    float fadeMs = 5.0f;
    bool delta = false;          // écouter ce qui est retiré
};

enum class Kind { ess, transient };

struct LoggedEvent
{
    int64_t start = 0, end = 0;  // en échantillons d'entrée
    Kind kind = Kind::ess;
    float cutDb = 0.0f, levelDb = 0.0f;
};

// File à un écrivain (audio) et un lecteur (interface).
template <typename T, int Size>
class Fifo
{
public:
    void push (const T& v) noexcept
    {
        const auto w = writePos.load (std::memory_order_relaxed);
        if (w - readPos.load (std::memory_order_acquire) >= (uint32_t) Size)
            return;
        data[w % Size] = v;
        writePos.store (w + 1, std::memory_order_release);
    }
    bool pop (T& v) noexcept
    {
        const auto r = readPos.load (std::memory_order_relaxed);
        if (r == writePos.load (std::memory_order_acquire))
            return false;
        v = data[r % Size];
        readPos.store (r + 1, std::memory_order_release);
        return true;
    }

private:
    std::array<T, Size> data {};
    std::atomic<uint32_t> writePos { 0 }, readPos { 0 };
};

struct Peak { int64_t pos = 0; float value = 0.0f; };

class Engine
{
public:
    static constexpr double kLookaheadSeconds = 0.120;
    static constexpr int kFrames = 512;          // mémoire d'analyse (environ 1 s)
    static constexpr int kContext = 12;          // trames futures vues avant de classer une trame (24 ms)
    static constexpr int kMinEssFrames = 15;     // 30 ms
    static constexpr float kFloor = -68.0f;      // sous ce niveau, c'est du silence
    static constexpr float kToneStart = 0.62f;   // périodicité au-delà de laquelle une trame est une note
    static constexpr float kToneStay = 0.72f;
    static constexpr double kSureLow = 0.42, kSureHigh = 0.58;   // périodicité moyenne admise pour baisser un événement
    static constexpr int kAttackHops = 10;       // durée maximale de l'attaque seule (20 ms)
    static constexpr float kHold = 3.0f;         // la fin d'un S se cherche 3 dB plus bas que son début

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        hop = std::max (1, (int) std::lround (sr * 0.002));
        fftSize = 256;
        while (fftSize < sr * 0.0095)
            fftSize *= 2;
        latency = (int) std::lround (sr * kLookaheadSeconds);
        firHalf = (int) std::lround (sr * 0.0026);

        int size = 1;
        while (size < latency + firHalf + fftSize + hop + 64)
            size *= 2;
        mask = size - 1;
        for (auto& d : delay)
            d.assign ((size_t) size, 0.0f);

        window.resize ((size_t) fftSize);
        double sum = 0.0;
        for (int i = 0; i < fftSize; ++i)
        {
            window[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * pi * (i + 0.5) / fftSize));
            sum += window[(size_t) i] * window[(size_t) i];
        }
        powerScale = (float) (2.0 / (sum * fftSize));

        // Périodicité : fenêtre d'environ 21 ms, complétée par autant de zéros pour une autocorrélation sans repliement.
        longSize = 2 * fftSize;
        tableSize = 2 * longSize;
        re.assign ((size_t) tableSize, 0.0f);
        im.assign ((size_t) tableSize, 0.0f);
        cosTable.resize ((size_t) tableSize / 2);
        sinTable.resize ((size_t) tableSize / 2);
        for (int i = 0; i < tableSize / 2; ++i)
        {
            cosTable[(size_t) i] = (float) std::cos (2.0 * pi * i / tableSize);
            sinTable[(size_t) i] = (float) -std::sin (2.0 * pi * i / tableSize);
        }
        longWindow.resize ((size_t) longSize);
        for (int i = 0; i < longSize; ++i)
            longWindow[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * pi * (i + 0.5) / longSize));
        minLag = (int) (0.001 * sr);
        lagGain.resize ((size_t) ((int) (0.010 * sr) - minLag));
        double energy = 0.0;
        for (const float w : longWindow)
            energy += (double) w * w;
        for (size_t k = 0; k < lagGain.size(); ++k)
        {
            double overlap = 0.0;
            for (int i = 0; i + minLag + (int) k < longSize; ++i)
                overlap += (double) longWindow[(size_t) i] * longWindow[(size_t) i + (size_t) minLag + k];
            lagGain[k] = (float) (energy / overlap);
        }

        // Noyaux des bandes : sinus cardinaux fenêtrés. Leur somme est une impulsion exacte.
        for (int b = 0; b < kBands; ++b)
        {
            const double lo = std::min (kEdges[(size_t) b] / sr, 0.5);
            const double hi = b + 1 < kBands ? std::min (kEdges[(size_t) b + 1] / sr, 0.5) : 0.5;
            kernels[(size_t) b].assign ((size_t) firHalf + 1, 0.0f);
            for (int k = 0; k <= firHalf; ++k)
            {
                const double w = 0.5 + 0.5 * std::cos (pi * k / (firHalf + 1));
                const double v = k == 0 ? 2.0 * (hi - lo) : (std::sin (2.0 * pi * hi * k) - std::sin (2.0 * pi * lo * k)) / (pi * k);
                kernels[(size_t) b][(size_t) k] = (float) (v * w);
            }
        }
        setBiquad (lowCut, 450.0, false);
        setBiquad (midCut, 700.0, true);
        for (auto& e : events)
            e.fir.assign ((size_t) firHalf + 1, 0.0f);
        deltaStep = (float) (1.0 / (0.010 * sr));
        reset();
    }

    void reset() noexcept
    {
        for (auto& d : delay)
            std::fill (d.begin(), d.end(), 0.0f);
        for (auto& f : frames)
            f = {};
        for (auto& c : filters)
            c = {};
        lowSum = midSum = 0.0f;
        attackEnd = lastAttack = -1000;
        for (auto& e : events)
            e.used = false;
        now = 0;
        hopCount = 0;
        frameCount = 0;
        current = nullptr;
        gap = 0;
        lastEnd = 0;
        peak = 0.0f;
        deltaMix = settings.delta ? 1.0f : 0.0f;
        resetReference();
    }

    // Retour au niveau appris : à appeler quand la lecture saute ailleurs, pour un résultat identique à chaque passage.
    void resetReference() noexcept
    {
        refPower = fromDb (profile.voiceDb);
        refSeeded = profile.ready;
    }

    int getLatency() const noexcept { return latency; }
    int64_t getPosition() const noexcept { return now; }
    void setSettings (const Settings& s) noexcept { settings = s; }
    void setProfile (const Profile& p) noexcept { profile = p; resetReference(); }
    const Profile& getProfile() const noexcept { return profile; }

    //==============================================================================
    void startListening() noexcept
    {
        ratioHist.fill (0);
        bodyHist.fill (0);
        relHist.fill (0);
        essCount = voicedCount = levelCount = 0;
        essHzSum = 0.0;
        listening = true;
        refSeeded = false;
        refPower = fromDb (-22.0f);
    }
    void cancelListening() noexcept { listening = false; resetReference(); }
    bool isListening() const noexcept { return listening; }
    int getEssCount() const noexcept { return essCount; }

    // 0..1 : assez de voix (10 s) et de S (10), ou 30 s de voix s'il y a peu de S.
    float getListenProgress() const noexcept
    {
        const float seconds = (float) voicedCount * 0.002f;
        return std::min (1.0f, std::max (std::min (seconds / 10.0f, (float) essCount / 10.0f), seconds / 30.0f));
    }

    // Construit le profil. Faux (rien ne change) s'il n'y a pas eu au moins 1 s de voix.
    bool finishListening() noexcept
    {
        listening = false;
        if (voicedCount < 500)
        {
            resetReference();
            return false;
        }
        Profile p;
        p.ready = true;

        // Niveau de la voix : moyenne de puissance des trames voisées à moins de 20 dB des plus fortes.
        const int top = percentile (bodyHist, 0, kHist, 0.9f);
        double power = 0.0, count = 0.0;
        for (int i = std::max (0, top - 20); i < kHist; ++i)
        {
            power += bodyHist[(size_t) i] * std::pow (10.0, (i - kBodyOffset) / 10.0);
            count += bodyHist[(size_t) i];
        }
        p.voiceDb = (float) (10.0 * std::log10 (power / std::max (1.0, count) + 1.0e-12));

        // Frontière : à mi-chemin entre les voyelles les plus brillantes et le S médian.
        const int cut = kRatioOffset + 3;
        const float bright = (float) (percentile (ratioHist, 0, cut, 0.97f) - kRatioOffset);
        int above = 0;
        for (int i = cut; i < kHist; ++i)
            above += ratioHist[(size_t) i];
        p.splitDb = 0.0f;
        if (above > 50)
            p.splitDb = std::clamp (0.5f * (bright + (float) (percentile (ratioHist, cut, kHist, 0.5f) - kRatioOffset)), -3.0f, 6.0f);
        if (essCount >= 3)
        {
            if (levelCount >= 3)
                p.essDb = (float) (percentile (relHist, 0, kHist, 0.5f) - kRelOffset);
            p.essHz = (float) (essHzSum / essCount);
            p.heardEss = levelCount >= 3;
        }
        profile = p;
        resetReference();
        return true;
    }

    // Niveau visé pour un S par rapport à la voix. Une voix aux S déjà doux n'est presque pas touchée.
    float targetDb (Kind kind) const noexcept
    {
        const float base = std::clamp (profile.essDb - 3.0f, -14.0f, -8.0f);
        const float a = settings.amount;
        float t = base + (a < 0.5f ? (0.5f - a) * 16.0f : (0.5f - a) * 26.0f);
        if (kind == Kind::transient)
            t += 3.0f + (0.5f - settings.transients) * 18.0f;
        return t;
    }

    //==============================================================================
    void process (float* left, float* right, int numSamples) noexcept
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float l = sane (left[i]), r = right != nullptr ? sane (right[i]) : l;
            delay[0][(size_t) (now & mask)] = l;
            delay[1][(size_t) (now & mask)] = r;
            ++now;
            peak = std::max (peak, std::max (std::abs (l), std::abs (r)));
            for (int c = 0; c < 2; ++c)
            {
                const float x = c == 0 ? l : r, low = filters[(size_t) c].run (lowCut, x), mid = filters[(size_t) c + 2].run (midCut, x);
                lowSum += low * low;
                midSum += mid * mid;
            }
            if (++hopCount >= hop)
            {
                hopCount = 0;
                peaks.push ({ now, peak });
                peak = 0.0f;
                analyse();
            }

            const int64_t d = now - 1 - latency;
            float outL = delay[0][(size_t) (d & mask)], outR = delay[1][(size_t) (d & mask)];
            float diffL = 0.0f, diffR = 0.0f;
            render (d, diffL, diffR, right != nullptr);

            deltaMix = settings.delta ? std::min (1.0f, deltaMix + deltaStep) : std::max (0.0f, deltaMix - deltaStep);
            if (deltaMix > 0.0f)
            {
                outL = outL * (1.0f - deltaMix) + diffL * (1.0f - 2.0f * deltaMix);
                outR = outR * (1.0f - deltaMix) + diffR * (1.0f - 2.0f * deltaMix);
            }
            else if (diffL != 0.0f || diffR != 0.0f)
            {
                outL += diffL;
                outR += diffR;
            }
            left[i] = outL;
            if (right != nullptr)
                right[i] = outR;
        }
    }

    Fifo<Peak, 4096> peaks;
    Fifo<LoggedEvent, 256> log;

private:
    static constexpr double pi = 3.14159265358979323846;
    static constexpr int kHist = 200, kRatioOffset = 80, kBodyOffset = 150, kRelOffset = 100;
    static constexpr int64_t kOpen = INT64_MAX;

    struct Frame
    {
        float body = -120.0f, hf = -120.0f, total = -120.0f, ratio = -80.0f, centre = 0.0f;
        float low = -120.0f, mid = -120.0f;   // enveloppe des 2 ms de la trame, sans fenêtre : sous 450 Hz et au-dessus de 700 Hz
        float tone = 0.0f;       // périodicité des aigus, mesurée seulement si la trame peut être un S
        std::array<float, kBands> power {};
    };
    struct Event
    {
        bool used = false, decided = false, filtered = false, sure = false, attack = false;
        Kind kind = Kind::ess;
        int64_t firstFrame = 0, lastFrame = 0, start = 0, end = kOpen;
        int fade = 1;
        float cutDb = 0.0f, levelDb = -120.0f, hfDb = -120.0f, attackDb = -120.0f;
        std::vector<float> fir;
    };

    struct Biquad { double b0 = 0, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
    struct Memory
    {
        double z1 = 0, z2 = 0;
        float run (const Biquad& q, float x) noexcept
        {
            const double y = q.b0 * x + z1;
            z1 = q.b1 * x - q.a1 * y + z2;
            z2 = q.b2 * x - q.a2 * y;
            return (float) y;
        }
    };
    // Butterworth d'ordre 2.
    void setBiquad (Biquad& q, double hz, bool high) const noexcept
    {
        const double k = std::tan (pi * hz / sr), n = 1.0 / (1.0 + std::sqrt (2.0) * k + k * k);
        q.b0 = high ? n : k * k * n;
        q.b1 = high ? -2.0 * n : 2.0 * q.b0;
        q.b2 = q.b0;
        q.a1 = 2.0 * (k * k - 1.0) * n;
        q.a2 = (1.0 - std::sqrt (2.0) * k + k * k) * n;
    }

    static float sane (float x) noexcept { return std::isfinite (x) ? x : 0.0f; }
    static float toDb (float p) noexcept { return 10.0f * std::log10 (p + 1.0e-12f); }
    static float fromDb (float d) noexcept { return std::pow (10.0f, d * 0.1f); }
    static void count (std::array<int, kHist>& h, float v, int offset) noexcept
    {
        ++h[(size_t) std::clamp ((int) std::lround (v) + offset, 0, kHist - 1)];
    }
    static int percentile (const std::array<int, kHist>& h, int from, int to, float q) noexcept
    {
        int64_t total = 0, sum = 0;
        for (int i = from; i < to; ++i)
            total += h[(size_t) i];
        for (int i = from; i < to; ++i)
            if ((sum += h[(size_t) i]) > 0 && (double) sum >= q * (double) total)
                return i;
        return from;
    }
    Frame& frame (int64_t n) noexcept { return frames[(size_t) (n & (kFrames - 1))]; }
    // Échantillon au centre de la fenêtre de la trame n.
    int64_t centreOf (int64_t n) const noexcept { return (n + 1) * hop - fftSize / 2; }

    // Transformée sur place des `size` premières valeurs de re (im est remis à zéro).
    void fft (int size) noexcept
    {
        for (int i = 1, j = 0; i < size; ++i)
        {
            int bit = size >> 1;
            for (; j & bit; bit >>= 1)
                j ^= bit;
            j ^= bit;
            if (i < j)
                std::swap (re[(size_t) i], re[(size_t) j]);
        }
        std::fill (im.begin(), im.begin() + size, 0.0f);
        for (int len = 2; len <= size; len *= 2)
            for (int i = 0; i < size; i += len)
                for (int k = 0; k < len / 2; ++k)
                {
                    const auto t = (size_t) (k * (tableSize / len)), a = (size_t) (i + k), b = a + (size_t) len / 2;
                    const float xr = re[b] * cosTable[t] - im[b] * sinTable[t], xi = re[b] * sinTable[t] + im[b] * cosTable[t];
                    re[b] = re[a] - xr;
                    im[b] = im[a] - xi;
                    re[a] += xr;
                    im[a] += xi;
                }
    }

    // Charge dans re les échantillons fenêtrés : la somme des canaux, ou leur différence s'ils sont en opposition de phase.
    void load (int64_t first, const std::vector<float>& w) noexcept
    {
        float sum = 0.0f, difference = 0.0f;
        for (size_t i = 0; i < w.size(); ++i)
        {
            const auto p = (size_t) ((first + (int64_t) i) & mask);
            const float l = delay[0][p], r = delay[1][p];
            sum += (l + r) * (l + r);
            difference += (l - r) * (l - r);
        }
        const float sign = difference > sum ? -1.0f : 1.0f;
        for (size_t i = 0; i < w.size(); ++i)
        {
            const auto p = (size_t) ((first + (int64_t) i) & mask);
            re[i] = 0.5f * (delay[0][p] + sign * delay[1][p]) * w[i];
        }
    }

    // Périodicité au-dessus de lowHz, autour de l'échantillon `centre` : près de 1 pour une note tenue, moins de 0,5 pour un
    // souffle ou un S. Pour les S, seule la bande 2,5 à 16 kHz compte : un Z a un grave périodique mais des aigus bruités.
    float harmonicity (int64_t centre, double lowHz) noexcept
    {
        load (centre - longSize / 2, longWindow);
        std::fill (re.begin() + longSize, re.end(), 0.0f);
        fft (tableSize);
        const double binHz = sr / tableSize;
        for (int k = 0; k <= tableSize / 2; ++k)
        {
            const bool inside = k * binHz >= lowHz && k * binHz < 16000.0;
            const float p = inside ? re[(size_t) k] * re[(size_t) k] + im[(size_t) k] * im[(size_t) k] : 0.0f;
            re[(size_t) k] = p;
            if (k > 0)
                re[(size_t) (tableSize - k)] = p;
        }
        fft (tableSize);
        float best = 0.0f;
        for (size_t k = 0; k < lagGain.size(); ++k)
            best = std::max (best, re[(size_t) minLag + k] * lagGain[k]);
        return re[0] > 0.0f ? best / re[0] : 0.0f;
    }

    void analyse() noexcept
    {
        load (now - fftSize, window);
        fft (fftSize);

        const int64_t n = frameCount++;
        auto& f = frame (n);
        f = {};
        f.low = toDb (0.5f * lowSum / (float) hop);
        f.mid = toDb (0.5f * midSum / (float) hop);
        lowSum = midSum = 0.0f;
        float body = 0.0f, hf = 0.0f, total = 0.0f, weighted = 0.0f;
        const double binHz = sr / fftSize;
        int band = 0;
        for (int k = 1; k < fftSize / 2; ++k)
        {
            const double hz = k * binHz;
            const float p = (re[(size_t) k] * re[(size_t) k] + im[(size_t) k] * im[(size_t) k]) * powerScale;
            while (band + 1 < kBands && hz >= kEdges[(size_t) band + 1])
                ++band;
            f.power[(size_t) band] += p;
            if (hz >= 100.0) total += p;
            if (hz >= 100.0 && hz < 1500.0) body += p;
            if (hz >= 2500.0 && hz < 16000.0) { hf += p; weighted += p * (float) hz; }
        }
        f.body = toDb (body);
        f.hf = toDb (hf);
        f.total = toDb (total);
        f.ratio = f.hf - f.body;
        f.centre = hf > 0.0f ? weighted / hf : 0.0f;

        if (n >= kContext + 16)
            classify (n - kContext);

        // Un événement encore ouvert doit être décidé avant que son début ne sorte.
        if (current != nullptr && ! current->decided && now - latency + 2 * hop >= current->start - current->fade)
            decide (*current);
    }

    // Un S sifflant est presque une note, mais sans corps : au-delà d'un certain excès d'aigus, la périodicité ne compte plus.
    // L'excès demandé est de 12 dB pour des aigus centrés haut, et de 20 dB vers 3,5 kHz, où les voyelles ont leurs formants.
    static float whistle (float ratio, float centre) noexcept
    {
        const float high = std::clamp ((centre - 3500.0f) / 1300.0f, 0.0f, 1.0f);
        return std::clamp ((ratio - 20.0f + 8.0f * high) / 8.0f, 0.0f, 1.0f);
    }

    // La trame m est-elle dans un S ou un transitoire ?
    bool isActive (int64_t m) noexcept
    {
        auto& f = frame (m);
        const float split = (listening ? 0.0f : profile.splitDb) - settings.sensitivity;
        const float ref = toDb (refPower);
        if (f.total < (refSeeded ? ref - 34.0f : kFloor))
            return false;
        if (f.ratio <= split - 9.0f)
            return false;

        // Une note, même très brillante, n'est pas un S. Seuil plus large dans un événement ouvert, pour ne pas le couper en deux.
        f.tone = harmonicity (centreOf (m), 2500.0);
        if (f.tone > (current != nullptr ? kToneStay : kToneStart) + 0.015f * settings.sensitivity + whistle (f.ratio, f.centre))
            return false;
        if (f.ratio > split - (current != nullptr ? kHold : 0.0f))
            return true;

        // Clic : les aigus montent d'au moins 14 dB puis retombent d'au moins 10 dB, en moins de 25 ms.
        float before = f.hf, after = f.hf;
        for (int k = 4; k <= 12; ++k)
        {
            before = std::min (before, frame (m - k).hf);
            after = std::min (after, frame (m + k).hf);
        }
        return f.hf - before > 14.0f && f.hf - after > 10.0f;
    }

    float meanOf (float Frame::* value, int64_t a, int64_t b) noexcept
    {
        float sum = 0.0f;
        for (auto i = a; i <= b; ++i)
            sum += fromDb (frame (i).*value);
        return toDb (sum / (float) (b - a + 1));
    }

    // Une attaque de consonne (K, P, T) commence-t-elle dans les 2 ms de la trame a ? Renvoie le niveau de son pic, ou -120.
    // Il faut un saut brusque après un creux, sans note dedans. Un début de voyelle saute aussi, mais le grave y domine
    // tout de suite ; après une attaque, la voix n'arrive qu'ensuite.
    float attackAt (int64_t a) noexcept
    {
        float top = -120.0f;
        int64_t at = a;
        for (auto i = a; i <= a + 3; ++i)
            if (frame (i).mid > top) { top = frame (i).mid; at = i; }
        if (top < (refSeeded ? toDb (refPower) - 16.0f : kFloor + 18.0f))
            return -120.0f;
        const float before = meanOf (&Frame::mid, a - 9, a - 2);
        if (frame (a).mid - before < 10.0f || top - before < 18.0f)
            return -120.0f;
        const float low = meanOf (&Frame::low, a, a + 4), mid = meanOf (&Frame::mid, a, a + 4);
        const bool falls = meanOf (&Frame::mid, a, a + 3) - meanOf (&Frame::mid, a + 6, a + 9) > 4.0f
                           && meanOf (&Frame::low, a + 10, a + 14) - low > 5.0f;
        if (mid - low < 0.0f && ! falls)
            return -120.0f;
        return harmonicity (at * hop + hop / 2 + (int64_t) (0.005 * sr), 1000.0) < 0.6f ? top : -120.0f;
    }

    void classify (int64_t m) noexcept
    {
        const auto& f = frame (m);
        bool active = isActive (m);

        // Trame d'enveloppe au même instant que le centre de la trame m. Il reste 30 ms connues après elle.
        const int64_t a = m - (fftSize / 2 + hop / 2) / hop;
        if (a - lastAttack > 20)
            if (const float top = attackAt (a); top > -120.0f)
            {
                lastAttack = a;
                attackEnd = m + 1;
                while (attackEnd < m + kAttackHops && frame (a + attackEnd - m).mid > top - 10.0f
                       && frame (a + attackEnd - m).low < frame (a + attackEnd - m).mid + 3.0f)
                    ++attackEnd;
                if (current == nullptr)
                    open (m);
                if (current != nullptr && ! current->decided && a * hop - current->start < (int64_t) (0.012 * sr))
                {
                    current->attack = true;
                    current->attackDb = top;
                    current->start = std::max (std::min (current->start, a * hop), lastEnd);
                }
            }
        active = active || m < attackEnd;

        // Niveau de la voix : trames voisées seulement, montée 150 ms, descente 1,5 s.
        // Plancher relatif à la voix, pour un résultat identique quel que soit le gain d'entrée.
        const float floorDb = refSeeded ? std::max (kFloor, toDb (refPower) - 30.0f) : kFloor;
        const bool sung = f.tone > kToneStart + whistle (f.ratio, f.centre);
        const bool voiced = ! active && (f.ratio < -4.0f || sung) && f.body > floorDb;
        if (voiced)
        {
            const float p = fromDb (f.body);
            if (! refSeeded) { refPower = p; refSeeded = true; }
            if (p > refPower * 0.01f)
                refPower += (p - refPower) * (p > refPower ? 0.0133f : 0.00133f);
            if (profile.ready && ! listening)
                refPower = std::clamp (refPower, fromDb (profile.voiceDb - 12.0f), fromDb (profile.voiceDb + 12.0f));
        }
        if (listening && f.body > floorDb)
        {
            if (voiced) { ++voicedCount; count (bodyHist, f.body, kBodyOffset); }
            if (! sung && f.total > toDb (refPower) - 30.0f) count (ratioHist, f.ratio, kRatioOffset);
        }

        if (active)
        {
            gap = 0;
            if (current == nullptr)
                open (m);
            else if (current->decided && m - current->firstFrame > kMinEssFrames && meanHf (m - 9, m) > current->hfDb + 3.0f)
            {
                // Le S monte nettement après la mesure : nouvel événement enchaîné, mesuré à son tour.
                close (m - 10);
                open (m - 9);
            }
            if (current != nullptr)
                current->lastFrame = m;
        }
        else if (current != nullptr && ++gap >= 5)
            close (current->lastFrame);
    }

    float meanHf (int64_t a, int64_t b) noexcept
    {
        float sum = 0.0f;
        for (auto i = a; i <= b; ++i)
            sum += fromDb (frame (i).hf);
        return toDb (sum / (float) (b - a + 1));
    }

    void open (int64_t m) noexcept
    {
        for (auto& e : events)
            if (! e.used)
            {
                e.used = true;
                e.decided = e.filtered = e.attack = false;
                e.firstFrame = e.lastFrame = m;
                e.kind = Kind::ess;
                e.start = std::max (centreOf (m) - hop, lastEnd);
                e.end = kOpen;
                e.cutDb = 0.0f;
                e.fade = std::max (1, (int) (settings.fadeMs * 0.001f * (float) sr));
                current = &e;
                return;
            }
    }

    void close (int64_t last) noexcept
    {
        auto& e = *current;
        e.lastFrame = std::max (last, e.firstFrame);
        if (! e.decided)
            decide (e);
        e.end = std::max (centreOf (e.lastFrame) + hop, e.start + hop);
        lastEnd = e.end;
        if (e.levelDb > -30.0f)
            log.push ({ e.start, e.end, e.kind, e.cutDb, e.levelDb });
        if (listening && e.sure && e.kind == Kind::ess && e.levelDb > -24.0f)
        {
            ++essCount;
            if (voicedCount > 250)   // avant 0,5 s de voix, la référence n'est pas encore fiable
            {
                ++levelCount;
                count (relHist, e.levelDb, kRelOffset);
            }
            float weighted = 0.0f, sum = 0.0f;
            for (auto i = std::max (e.firstFrame, frameCount - kFrames + 1); i <= e.lastFrame; ++i)
            {
                const float p = fromDb (frame (i).hf);
                sum += p;
                weighted += p * frame (i).centre;
            }
            essHzSum += weighted / std::max (sum, 1.0e-12f);
        }
        current = nullptr;
        gap = 0;
    }

    // Mesure l'événement (trames à moins de 6 dB de la plus forte) et calcule son filtre unique.
    void decide (Event& e) noexcept
    {
        e.decided = true;
        e.kind = e.lastFrame - e.firstFrame + 1 >= kMinEssFrames ? Kind::ess : Kind::transient;
        if (e.kind == Kind::transient)
            e.fade = std::min (e.fade, std::max (1, (int) (0.003 * sr)));

        float top = -120.0f;
        for (auto i = e.firstFrame; i <= e.lastFrame; ++i)
            top = std::max (top, frame (i).hf);
        std::array<double, kBands> bands {};
        int used = 0;
        double hf = 0.0, body = 0.0, tone = 0.0, centre = 0.0, measured = 0.0;
        for (auto i = e.firstFrame; i <= e.lastFrame; ++i)
            if (const auto& f = frame (i); f.hf > top - 6.0f)
            {
                for (int b = 0; b < kBands; ++b)
                    bands[(size_t) b] += f.power[(size_t) b];
                const double p = fromDb (f.hf);
                hf += p;
                body += fromDb (f.body);
                centre += p * f.centre;
                if (f.tone > 0.0f) { tone += p * f.tone; measured += p; }
                ++used;
            }

        // Confiance : en cas de doute, on ne touche pas. Le doute, c'est un son encore un peu périodique, surtout si ses
        // aigus sont centrés bas (formants d'une voyelle, vers 3 kHz) et non haut comme ceux d'un S.
        tone /= std::max (measured, 1.0e-12);
        centre /= std::max (hf, 1.0e-12);
        const double high = std::clamp ((centre - 3200.0) / 1000.0, 0.0, 1.0);
        e.sure = tone < kSureLow + (kSureHigh - kSureLow) * high + 0.015 * settings.sensitivity
                 + whistle (toDb ((float) hf) - toDb ((float) body), (float) centre);

        e.hfDb = toDb ((float) (hf / std::max (1, used)));
        // Référence : la voix autour, ou celle qui sonne sous l'événement si elle est plus forte (elle le masque).
        e.levelDb = e.hfDb - std::max (toDb (refPower), toDb ((float) (body / std::max (1, used))));

        // Attaque courte : son pic de 2 ms, au-dessus de 700 Hz. C'est lui qu'on entend, pas la moyenne sur 10 ms.
        e.attack = e.attack && e.kind == Kind::transient;
        if (e.attack)
        {
            e.sure = true;
            e.levelDb = e.attackDb - toDb (refPower);
        }

        const bool enabled = e.sure && profile.ready && ! listening && settings.amount > 0.0f
                             && (e.kind == Kind::ess || settings.transients > 0.0f);
        if (! enabled)
            return;
        e.cutDb = std::clamp (e.levelDb - targetDb (e.kind), 0.0f, settings.rangeDb);
        if (e.cutDb < 0.25f)
        {
            e.cutDb = 0.0f;
            return;
        }
        makeFilter (e, bands);
    }

    void makeFilter (Event& e, const std::array<double, kBands>& bands) noexcept
    {
        // Plafond commun (« water-filling ») : les bandes les plus fortes descendent d'abord, jusqu'à la même baisse totale.
        double total = 0.0, highest = 0.0;
        std::array<double, kBands> density {}, width {};
        for (int b = 1; b < kBands; ++b)
        {
            const double lo = kEdges[(size_t) b], hi = std::min (b + 1 < kBands ? kEdges[(size_t) b + 1] : 20000.0, sr * 0.5);
            width[(size_t) b] = std::max (0.0, hi - lo);
            if (width[(size_t) b] <= 0.0) continue;
            density[(size_t) b] = bands[(size_t) b] / width[(size_t) b];
            total += bands[(size_t) b];
            highest = std::max (highest, density[(size_t) b]);
        }
        const double wanted = total * std::pow (10.0, -e.cutDb / 10.0);
        double lo = 0.0, hi = highest;
        for (int k = 0; k < 40; ++k)
        {
            const double cap = 0.5 * (lo + hi);
            double sum = 0.0;
            for (int b = 1; b < kBands; ++b)
                sum += std::min (density[(size_t) b], cap) * width[(size_t) b];
            (sum > wanted ? hi : lo) = cap;
        }
        const double cap = std::max (lo, 1.0e-30);

        // Une attaque baisse en entier, comme un clip gain : son énergie est surtout dans le médium.
        const float focus = e.attack ? 0.0f : settings.focus;
        double left = 0.0;
        std::fill (e.fir.begin(), e.fir.end(), 0.0f);
        for (int b = 0; b < kBands; ++b)
        {
            float db = -e.cutDb * (1.0f - focus);
            if (b > 0 && density[(size_t) b] > cap)
                db += focus * std::max (-settings.rangeDb, (float) (10.0 * std::log10 (cap / density[(size_t) b])));
            const float g = std::pow (10.0f, db / 20.0f) - 1.0f;
            if (b > 0)
                left += bands[(size_t) b] * std::pow (10.0, db / 10.0);
            const auto& kernel = kernels[(size_t) b];
            for (int k = 0; k <= firHalf; ++k)
                e.fir[(size_t) k] += g * kernel[(size_t) k];
        }
        e.filtered = true;
        if (total > 0.0 && left > 0.0)
            e.cutDb = (float) (10.0 * std::log10 (total / left));   // baisse obtenue, celle qui s'affiche
    }

    // Ajoute la correction des événements en cours à l'échantillon d.
    void render (int64_t d, float& outL, float& outR, bool stereo) noexcept
    {
        std::array<float, kMaxEvents> weights {};
        float sum = 0.0f;
        for (int i = 0; i < kMaxEvents; ++i)
        {
            auto& e = events[(size_t) i];
            if (! e.used || d < e.start - e.fade)
                continue;
            if (e.end != kOpen && d >= e.end + e.fade)
            {
                e.used = false;
                continue;
            }
            float w = 1.0f;
            if (d < e.start)
                w = fade ((float) (d - e.start + e.fade) / (float) e.fade);
            else if (e.end != kOpen && d > e.end)
                w = fade ((float) (e.end + e.fade - d) / (float) e.fade);
            weights[(size_t) i] = w;
            sum += w;
        }
        if (sum <= 0.0f)
            return;
        const float norm = 1.0f / std::max (1.0f, sum);   // deux événements qui se touchent : fondu enchaîné
        for (int i = 0; i < kMaxEvents; ++i)
            if (const auto& e = events[(size_t) i]; weights[(size_t) i] > 0.0f && e.filtered)
            {
                const float w = weights[(size_t) i] * norm;
                outL += w * convolve (e.fir, delay[0], d);
                if (stereo)
                    outR += w * convolve (e.fir, delay[1], d);
            }
    }

    static float fade (float t) noexcept { return 0.5f - 0.5f * std::cos ((float) pi * std::clamp (t, 0.0f, 1.0f)); }

    float convolve (const std::vector<float>& h, const std::vector<float>& x, int64_t d) const noexcept
    {
        float s = h[0] * x[(size_t) (d & mask)];
        for (int k = 1; k <= firHalf; ++k)
            s += h[(size_t) k] * (x[(size_t) ((d - k) & mask)] + x[(size_t) ((d + k) & mask)]);
        return s;
    }

    static constexpr int kMaxEvents = 16;
    double sr = 48000.0;
    int hop = 96, fftSize = 512, longSize = 1024, tableSize = 2048, minLag = 48, latency = 0, firHalf = 0, hopCount = 0, gap = 0;
    int64_t now = 0, frameCount = 0, mask = 0, lastEnd = 0;
    std::array<std::vector<float>, 2> delay;
    std::vector<float> window, longWindow, lagGain, re, im, cosTable, sinTable;
    std::array<std::vector<float>, kBands> kernels;
    std::array<Frame, kFrames> frames;
    std::array<Event, kMaxEvents> events;
    Event* current = nullptr;
    float powerScale = 1.0f, refPower = 0.006f, peak = 0.0f, deltaMix = 0.0f, deltaStep = 0.002f;
    bool refSeeded = false;
    Biquad lowCut, midCut;
    std::array<Memory, 4> filters;
    float lowSum = 0.0f, midSum = 0.0f;
    int64_t attackEnd = -1000, lastAttack = -1000;
    Settings settings;
    Profile profile;

    bool listening = false;
    int essCount = 0, voicedCount = 0, levelCount = 0;
    double essHzSum = 0.0;
    std::array<int, kHist> ratioHist {}, bodyHist {}, relHist {};
};
}
