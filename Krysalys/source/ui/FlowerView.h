#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "../PluginProcessor.h"

// La fleur, version « digitale » : rendue en basse résolution puis traitée pixel par pixel
// (postérisation tramée, décalage RVB, tranches glitch, pixel sorting), affichée en gros pixels
// façon matrice de LED, avec par-dessus un suivi de blobs qui analyse vraiment l'image de la fleur.
// Au cœur, une lumière néon floue et granuleuse (dans la couche en pixels) qui pulse avec le son
// et flashe sur les transitoires fortes (3 flashs par seconde au plus).
// Bypass global : la fleur se fige et passe en noir et blanc (200 ms), plus aucun rendu ensuite.
// Animation à 30 fps sur le thread GUI ; lit les paramètres (atomics) et la crête de sortie :
// l'audio n'attend jamais le dessin.
//
// Correspondances :
//   - niveau de sortie : la fleur respire, les transitoires déclenchent des glitchs
//   - Hyper Chorus : pétales qui ondulent, contour dédoublé (4 ou 8 copies), décalage RVB (Spread)
//   - Vintage Phaser : bandes irisées qui balaient les pétales (une par paire d'étages), au rythme du Rate
//   - Tone EQ : graves = pétales lourds, larges, chauds ; aigus = fins, froids, scintillants ;
//     médiums creusés = pétales vidés ; passe-bas = image floutée ; passe-haut = cœur évidé
//   - Distortion : bords anguleux, rouge / orange, gros pixels, tranches glitch et pixel sorting
class FlowerView : public juce::Component, private juce::Timer
{
public:
    explicit FlowerView (ChrysalisProcessor&);
    ~FlowerView() override { setCounted (false); }

    void paint (juce::Graphics&) override;

    // Masquée : plus de minuteur, donc plus aucun calcul ni rendu.
    void visibilityChanged() override;

    // Avance l'animation de dt secondes. Appelé par le timer, et par le banc d'essai pour rendre des images.
    void advance (float dt);

    // Une image de l'horloge : bypass (figer, désaturer), mode figé, animation. Vrai s'il faut redessiner.
    bool step (float dt);

    float getLastRenderMs() const noexcept { return renderMs; }

    // Budget partagé entre instances (Q4) : chaque fleur garde exactement le même dessin, mais quand plusieurs fenêtres
    // de Chrysalis montrent leur fleur en même temps, chacune se redessine moins souvent (30 images/s pour 1 ou 2,
    // 15 pour 3 ou 4, 10 au-delà). L'animation avance toujours au même rythme : seule la fluidité baisse.
    static float frameIntervalFor (int visibleFlowers) noexcept
    {
        return visibleFlowers <= 2 ? 1.0f / 30.0f : (visibleFlowers <= 4 ? 1.0f / 15.0f : 1.0f / 10.0f);
    }

    static int getVisibleFlowerCount() noexcept { return visibleFlowerCount(); }

    // Figée : plus d'animation ; l'image n'est redessinée que si un réglage change (CPU minimal).
    void setStill (bool shouldBeStill);

    // Effets affichés (les jauges ne montrent que ceux-là). Index des modules du rack.
    void setVisibleModules (std::vector<bool> visible) { visibleModules = std::move (visible); }

    // Temps moyen (ms) de chaque étape du dessin.
    enum Stage { stagePixels, stagePost, stageBlobs, stageBlit, stageConstruction, stageTracking, stageHeart, stageHud, numStages };
    const std::array<float, numStages>& getStageMs() const noexcept { return stageMs; }

private:
    struct ModuleLink
    {
        juce::String id, name;
        juce::Colour colour;
        std::atomic<float>* on = nullptr;
        std::atomic<float>* mix = nullptr;
        float intensity = 0.0f;  // lissé, 0..1
    };

    struct Particle
    {
        float angle, offset, speed, size;
    };

    struct Blob
    {
        juce::Rectangle<float> box;
        juce::Point<float> centre;
        int area = 0;
    };

    struct TrackedBlob
    {
        int id = 0;
        juce::Rectangle<float> box;
        juce::Point<float> centre;
        int area = 0;
        int missed = 0;
        int age = 0;
        int tag = 0;
    };

    void timerCallback() override;

    float readParam (std::atomic<float>* p, float fallback = 0.0f) const noexcept { return p != nullptr ? p->load() : fallback; }

    // Couche en pixels.
    void renderPixelLayer (juce::Point<float> centre, float radius);
    void drawHaloAndBubbles (juce::Graphics&, juce::Point<float> centre, float radius) const;
    void drawPetalLayer (juce::Graphics&, juce::Point<float> centre, float radius, int count, float rotation,
                         float lengthScale, float widthScale, juce::Colour from, juce::Colour to, float alpha);
    void drawChorusGhosts (juce::Graphics&, juce::Point<float> centre, float radius, int count, float rotation) const;
    void drawPhaserSweep (juce::Graphics&, juce::Point<float> centre, float radius) const;
    void drawStamens (juce::Graphics&, juce::Point<float> centre, float radius) const;
    void drawSparkles (juce::Graphics&, juce::Point<float> centre, float radius) const;
    juce::Path makePetal (float length, float width, int seed) const;
    juce::Colour tint (juce::Colour c) const;

    // Dry / Wet global (brief v11 §3) : toutes les couleurs de la fleur passent par ici. 1 = couleurs pleines,
    // 0 = gris (la fleur continue de bouger, contrairement au bypass). Pas de second rendu : on désature à la source.
    juce::Colour desat (juce::Colour c) const;
    void postProcessPixels();

    // Suivi de blobs.
    void detectBlobs (juce::Point<float> centre, float radius);
    void updateTracking (const std::vector<Blob>& found);

    // Couche nette par-dessus.
    void drawPixelGrid (juce::Graphics&, juce::Rectangle<float> bounds) const;
    void drawConstruction (juce::Graphics&, juce::Rectangle<float> bounds, juce::Point<float> centre, float radius) const;
    void drawTracking (juce::Graphics&) const;
    void drawHud (juce::Graphics&, juce::Rectangle<float> bounds) const;

    // Cœur néon (dans la couche en pixels, donc flou et granuleux comme les pétales).
    void drawNeonHeart (juce::Graphics&, juce::Point<float> centre, float radius) const;
    juce::Colour presetColour() const;   // mélange des couleurs des effets allumés, pondéré par leur dose

    // Tout le dessin ; paint() l'appelle directement, ou dans une image désaturée pendant le bypass.
    void paintContent (juce::Graphics&);
    bool isBypassed() const noexcept { return bypassParam != nullptr && bypassParam->load() >= 0.5f; }
    float stillSignature() const noexcept;

    // Texte avec mise en page gardée en cache : composer un texte coûte cher, le redessiner presque rien.
    void drawText (juce::Graphics&, const juce::String& text, juce::Rectangle<float> area, float fontSize,
                   bool centred = false) const;
    mutable std::map<juce::String, juce::GlyphArrangement> textCache;

    static int& visibleFlowerCount() noexcept
    {
        static int count = 0;  // thread de l'interface seulement
        return count;
    }

    bool counted = false;
    float sinceRepaint = 0.0f;
    void setCounted (bool shouldCount) noexcept;

    ChrysalisProcessor& audioProcessor;
    std::vector<ModuleLink> modules;
    std::vector<Particle> particles;

    std::atomic<float>* distortionDrive = nullptr;
    std::atomic<float>* chorusVoicesParam = nullptr;
    std::atomic<float>* chorusDepthParam = nullptr;
    std::atomic<float>* chorusRateParam = nullptr;
    std::atomic<float>* chorusSpreadParam = nullptr;
    std::atomic<float>* phaserStagesParam = nullptr;
    std::atomic<float>* phaserRateParam = nullptr;
    std::atomic<float>* phaserDepthParam = nullptr;
    std::atomic<float>* phaserFeedbackParam = nullptr;
    std::atomic<float>* eqLowParam = nullptr;
    std::atomic<float>* eqMidParam = nullptr;
    std::atomic<float>* eqHighParam = nullptr;
    std::atomic<float>* eqTiltParam = nullptr;
    std::atomic<float>* eqFilterParam = nullptr;

    // État de l'animation (lissé).
    double lastTime = 0.0;
    float time = 0.0f;
    float levelDb = -100.0f;
    float level = 0.0f;       // niveau de sortie, 0..1
    float transient = 0.0f;   // pic quand le niveau monte d'un coup, retombe vite
    float distortion = 0.0f;
    float chorus = 0.0f, chorusDepth = 0.0f, chorusSpread = 0.0f, chorusPhase = 0.0f;
    int chorusVoices = 8;
    float phaser = 0.0f, phaserDepth = 0.0f, phaserFeedback = 0.0f, phaserPhase = 0.0f;
    int phaserBands = 2;
    float eq = 0.0f, eqWarmth = 0.0f, eqMid = 0.0f, eqLowPass = 0.0f, eqHighPass = 0.0f;

    // Cœur néon : pulsation (niveau lissé) et flash sur transitoire, avec un délai mini entre deux flashs.
    float pulse = 0.0f, flash = 0.0f, flashCooldown = 0.0f;

    // Bypass : 0 = couleurs, 1 = noir et blanc figé. Image figée gardée pour ne plus rien calculer.
    std::atomic<float>* bypassParam = nullptr;
    float mono = 0.0f;

    // Saturation suivant le Dry / Wet global (lissée), et celle du calque de texte en cache.
    std::atomic<float>* amountParam = nullptr;
    float saturation = 1.0f, staticSaturation = 1.0f;
    juce::Image frozenFrame;
    bool frozenFrameValid = false;

    bool still = false;
    float lastStillSignature = -1.0f;
    std::vector<bool> visibleModules;

    // Éléments fixes dessinés une fois dans des images (grille, cercles, textes, graduations),
    // à la résolution réelle de l'écran ; redessinés seulement quand la taille ou leur contenu change.
    void updateCaches (juce::Rectangle<float> bounds, juce::Point<float> centre, float radius, float scale);
    juce::Image gridLayer, staticLayer, ticksLayer;
    int gridPixelSize = 0, staticCodeIndex = -1;
    float cacheScale = 0.0f;
    juce::Rectangle<float> cacheBounds;

    // Couche en pixels et tampons réutilisés d'une image à l'autre.
    juce::Image pixels;
    int pixelSize = 4;
    std::vector<uint8_t> rgb, scratch;
    std::vector<int> labels, stack;
    juce::Path petalUnion;

    std::vector<TrackedBlob> tracked;
    int nextBlobId = 1;

    float renderMs = 0.0f;
    std::array<float, numStages> stageMs {};
    juce::int64 stageStart = 0;
    void markStage (Stage stage) noexcept;
};
