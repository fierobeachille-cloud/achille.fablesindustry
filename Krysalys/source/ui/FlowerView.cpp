#include "FlowerView.h"

#include "Branding.h"
#include "Theme.h"

namespace
{
    constexpr float pi = juce::MathConstants<float>::pi;
    constexpr float twoPi = juce::MathConstants<float>::twoPi;
    constexpr int maxTrackedBlobs = 14;

    // Bruit déterministe dans [-1, 1].
    float hashNoise (int a, int b, int c) noexcept
    {
        auto h = (uint32_t) a * 374761393u + (uint32_t) b * 668265263u + (uint32_t) c * 2246822519u;
        h = (h ^ (h >> 13)) * 1274126177u;
        h ^= h >> 16;
        return (float) (h & 0xffffu) / 32767.5f - 1.0f;
    }

    float hash01 (int a, int b, int c) noexcept
    {
        return 0.5f + 0.5f * hashNoise (a, b, c);
    }

    juce::Point<float> direction (float angle) noexcept
    {
        return { std::sin (angle), -std::cos (angle) };
    }

    juce::Rectangle<float> circle (juce::Point<float> centre, float radius)
    {
        return juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre);
    }

    juce::Rectangle<float> lerp (juce::Rectangle<float> a, juce::Rectangle<float> b, float t)
    {
        return { a.getX() + t * (b.getX() - a.getX()), a.getY() + t * (b.getY() - a.getY()),
                 a.getWidth() + t * (b.getWidth() - a.getWidth()), a.getHeight() + t * (b.getHeight() - a.getHeight()) };
    }

    // Trame ordonnée 4 x 4 (Bayer) pour la postérisation.
    constexpr int bayer4[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };

    inline int luminance8 (const uint8_t* p) noexcept
    {
        return (54 * p[0] + 183 * p[1] + 19 * p[2]) >> 8;
    }

    const char* const codeLines[] = {
        "bloom.init(seed=0x2F)",
        "petal[5|6].ior = 1.46",
        "core.flash(transient)",
        "px.dither(bayer4, q=6)",
        "for p in petals:",
        "  p.edge = shard(drv)",
        "  p.tint = mix(c, hot)",
        "rgb.split(chorus.spr)",
        "sweep.phase += phsr.rt",
        "sync(fps=30) // no lock",
        "fx.chain.route(order)",
        "px.sort(col, lum>0.2)",
    };

    const char* const blobTags[] = { "PETAL", "SPORE", "POLLEN", "GLITCH", "ORB", "??", "SEED", "NODE", "BUG", "STAR" };
}

FlowerView::FlowerView (ChrysalisProcessor& p) : audioProcessor (p)
{
    for (const auto& module : p.getRack().getModules())
    {
        const auto& info = module->getInfo();
        modules.push_back ({ info.id, info.name, info.colour,
                             p.apvts.getRawParameterValue (info.onParamId),
                             p.apvts.getRawParameterValue (info.mixParamId) });
    }

    auto raw = [&p] (const char* id) { return p.apvts.getRawParameterValue (id); };
    distortionDrive = raw ("dist_drive");
    chorusVoicesParam = raw ("chorus_voices");
    chorusDepthParam = raw ("chorus_depth");
    chorusRateParam = raw ("chorus_rate");
    chorusSpreadParam = raw ("chorus_width");  // v13 P2 : Spread devenu Width (même rôle)
    phaserStagesParam = raw ("phaser_stages");
    phaserRateParam = raw ("phaser_rate");
    phaserDepthParam = raw ("phaser_depth");
    phaserFeedbackParam = raw ("phaser_feedback");
    eqLowParam = raw ("eq_low");
    eqMidParam = raw ("eq_mid");
    eqHighParam = raw ("eq_high");
    eqTiltParam = raw ("eq_tilt");
    eqFilterParam = raw ("eq_filter");
    bypassParam = raw (ParamIDs::bypass);
    amountParam = raw (ParamIDs::amount);

    juce::Random random (0x5eed);

    for (int i = 0; i < 40; ++i)
        particles.push_back ({ random.nextFloat() * twoPi, random.nextFloat(),
                               0.02f + random.nextFloat() * 0.05f, 1.5f + random.nextFloat() * 3.0f });

    setInterceptsMouseClicks (false, false);
    setOpaque (true);
    lastTime = juce::Time::getMillisecondCounterHiRes();
    startTimerHz (30);
}

void FlowerView::visibilityChanged()
{
    if (isVisible())
    {
        lastTime = juce::Time::getMillisecondCounterHiRes();
        startTimerHz (30);
    }
    else
    {
        stopTimer();
    }

    setCounted (isVisible());
}

void FlowerView::setCounted (bool shouldCount) noexcept
{
    if (shouldCount != counted)
    {
        counted = shouldCount;
        visibleFlowerCount() += counted ? 1 : -1;
    }
}

void FlowerView::setStill (bool shouldBeStill)
{
    still = shouldBeStill;
    lastStillSignature = -1.0f;
    repaint();
}

float FlowerView::stillSignature() const noexcept
{
    auto signature = distortion + 2.0f * chorus + 3.0f * phaser + 5.0f * eq + 7.0f * eqWarmth + 11.0f * eqLowPass
                   + 13.0f * eqHighPass + 0.1f * (float) pixelSize + 17.0f * saturation;

    for (size_t i = 0; i < modules.size(); ++i)
        signature += (float) (i + 1) * 0.37f * modules[i].intensity;

    return signature;
}

void FlowerView::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounterHiRes();
    const auto dt = (float) juce::jlimit (0.0, 0.1, (now - lastTime) * 0.001);
    lastTime = now;

    // Fenêtre cachée ou réduite : on ne dessine rien.
    auto* peer = getPeer();

    // Plusieurs fleurs visibles (plusieurs instances) : chacune se redessine moins souvent (budget partagé, Q4).
    sinceRepaint += dt;

    if (step (dt) && isShowing() && peer != nullptr && ! peer->isMinimised()
        && sinceRepaint >= frameIntervalFor (visibleFlowerCount()) - 0.002f)
    {
        sinceRepaint = 0.0f;
        repaint();
    }
}

bool FlowerView::step (float dt)
{
    // Bypass : la fleur s'arrête et passe en noir et blanc en 200 ms, puis plus aucun calcul.
    if (isBypassed())
    {
        if (mono >= 1.0f && frozenFrameValid)
            return false;

        mono = juce::jmin (1.0f, mono + dt / 0.2f);
        frozenFrameValid = false;
        return true;
    }

    // Retour du bypass : les couleurs reviennent en 200 ms et l'animation repart.
    if (mono > 0.0f)
    {
        mono = juce::jmax (0.0f, mono - dt / 0.2f);
        frozenFrameValid = false;
    }

    advance (dt);

    // Figée : on ne redessine que si un réglage a changé.
    if (still && mono <= 0.0f)
    {
        const auto signature = stillSignature();

        if (std::abs (signature - lastStillSignature) < 0.002f)
            return false;

        lastStillSignature = signature;
    }

    return true;
}

void FlowerView::advance (float dt)
{
    // Figée : les réglages suivent, mais le temps de l'animation ne bouge plus.
    const auto animationDt = still ? 0.0f : dt;
    time += animationDt;

    // Niveau de sortie : attaque immédiate, retombée de 30 dB/s. Une montée brusque = transitoire.
    const auto peak = audioProcessor.outputPeak.exchange (0.0f, std::memory_order_relaxed);
    const auto previousLevel = level;
    levelDb = juce::jmax (juce::Decibels::gainToDecibels (peak, -100.0f), levelDb - 30.0f * dt);
    level = juce::jlimit (0.0f, 1.0f, (levelDb + 48.0f) / 48.0f);
    transient = juce::jlimit (0.0f, 1.0f, juce::jmax (transient * std::exp (-dt * 6.0f), (level - previousLevel) * 4.0f));

    // Les changements de réglages se fondent en douceur dans l'animation.
    const auto follow = 1.0f - std::exp (-dt * 8.0f);
    auto smooth = [follow] (float& value, float target) { value += follow * (target - value); };

    float distortionTarget = 0.0f, chorusTarget = 0.0f, phaserTarget = 0.0f, eqTarget = 0.0f;

    for (auto& m : modules)
    {
        const auto target = m.on->load() >= 0.5f ? m.mix->load() * 0.01f : 0.0f;
        smooth (m.intensity, target);

        if (m.id == "dist")
            distortionTarget = target * (0.15f + 0.85f * readParam (distortionDrive) * 0.01f);
        else if (m.id == "chorus")
            chorusTarget = juce::jmin (1.0f, target * 1.6f);  // même à Mix 50 %, le chorus se voit bien
        else if (m.id == "phaser")
            phaserTarget = juce::jmin (1.0f, target * 1.6f) * (0.3f + 0.7f * readParam (phaserDepthParam) * 0.01f);
        else if (m.id == "eq")
            eqTarget = target;
    }

    smooth (distortion, distortionTarget);
    smooth (chorus, chorusTarget);

    // Dry / Wet global : la fleur se désature en douceur (100 % = couleurs pleines, 0 % = gris).
    smooth (saturation, juce::jlimit (0.0f, 1.0f, readParam (amountParam, 100.0f) * 0.01f));
    smooth (phaser, phaserTarget);
    smooth (eq, eqTarget);

    chorusVoices = readParam (chorusVoicesParam, 1.0f) >= 0.5f ? 8 : 4;
    smooth (chorusDepth, readParam (chorusDepthParam) * 0.01f);
    smooth (chorusSpread, readParam (chorusSpreadParam) * 0.01f);
    chorusPhase = std::fmod (chorusPhase + animationDt * (0.15f + 0.6f * std::sqrt (readParam (chorusRateParam, 0.45f))), 1.0f);

    phaserBands = 2 + juce::jlimit (0, 2, (int) readParam (phaserStagesParam));  // 4 / 6 / 8 étages -> 2 / 3 / 4 bandes
    smooth (phaserDepth, readParam (phaserDepthParam) * 0.01f);
    smooth (phaserFeedback, readParam (phaserFeedbackParam) * 0.01f);
    phaserPhase = std::fmod (phaserPhase + animationDt * (0.05f + 0.5f * std::sqrt (readParam (phaserRateParam, 0.3f))), 1.0f);

    const auto filterValue = readParam (eqFilterParam);
    smooth (eqWarmth, juce::jlimit (-1.0f, 1.0f, (readParam (eqLowParam) - readParam (eqHighParam) - readParam (eqTiltParam)) / 14.0f));
    smooth (eqMid, juce::jlimit (-1.0f, 1.0f, readParam (eqMidParam) / 12.0f));
    smooth (eqLowPass, filterValue < 0.0f ? -filterValue * 0.01f : 0.0f);
    smooth (eqHighPass, filterValue > 0.0f ? filterValue * 0.01f : 0.0f);

    // Cœur néon : il pulse avec le niveau de sortie, et flashe sur une transitoire forte,
    // au plus 3 fois par seconde (pas de clignotement agressif).
    pulse += (level - pulse) * (1.0f - std::exp (-dt * 10.0f));
    flash *= std::exp (-dt * 9.0f);
    flashCooldown = juce::jmax (0.0f, flashCooldown - dt);

    if (transient > 0.45f && flashCooldown <= 0.0f)
    {
        flash = 1.0f;
        flashCooldown = 1.0f / 3.0f;
    }

    const auto bounds = getLocalBounds().toFloat();
    const auto centre = bounds.getCentre().translated (0.0f, -6.0f);
    const auto radius = juce::jmax (1.0f, juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.34f);

    // La distorsion grossit les pixels.
    pixelSize = 4 + juce::roundToInt (distortion * 2.0f);

    // Les éléments fixes sont (re)dessinés ici, jamais pendant paint() : le moteur Direct2D
    // n'aime pas qu'on dessine dans une image pendant qu'il dessine la fenêtre.
    if (! bounds.isEmpty())
        updateCaches (bounds, centre, radius, juce::jmax (1.0f, (float) juce::Component::getApproximateScaleFactorForComponent (this)));
}

//==============================================================================
void FlowerView::markStage (Stage stage) noexcept
{
    const auto now = juce::Time::getHighResolutionTicks();
    const auto ms = (float) (juce::Time::highResolutionTicksToSeconds (now - stageStart) * 1000.0);
    stageMs[(size_t) stage] += 0.1f * (ms - stageMs[(size_t) stage]);
    stageStart = now;
}

void FlowerView::paint (juce::Graphics& g)
{
    if (mono <= 0.0f)
    {
        paintContent (g);
        return;
    }

    // Bypass : toute l'image, désaturée. Une fois en noir et blanc complet, l'image est gardée telle quelle.
    if (! frozenFrameValid)
    {
        const auto scale = juce::jmax (1.0f, (float) juce::Component::getApproximateScaleFactorForComponent (this));
        const auto w = juce::jmax (1, juce::roundToInt ((float) getWidth() * scale));
        const auto h = juce::jmax (1, juce::roundToInt ((float) getHeight() * scale));

        if (! frozenFrame.isValid() || frozenFrame.getWidth() != w || frozenFrame.getHeight() != h)
            frozenFrame = juce::Image (juce::Image::RGB, w, h, false, juce::SoftwareImageType());

        {
            juce::Graphics frameGraphics (frozenFrame);
            frameGraphics.addTransform (juce::AffineTransform::scale (scale));
            paintContent (frameGraphics);
        }

        juce::Image::BitmapData data (frozenFrame, juce::Image::BitmapData::readWrite);

        for (int y = 0; y < data.height; ++y)
        {
            for (int x = 0; x < data.width; ++x)
            {
                const auto c = data.getPixelColour (x, y);
                const auto grey = 0.2126f * c.getFloatRed() + 0.7152f * c.getFloatGreen() + 0.0722f * c.getFloatBlue();
                data.setPixelColour (x, y, juce::Colour::fromFloatRGBA (c.getFloatRed() + mono * (grey - c.getFloatRed()),
                                                                        c.getFloatGreen() + mono * (grey - c.getFloatGreen()),
                                                                        c.getFloatBlue() + mono * (grey - c.getFloatBlue()), 1.0f));
            }
        }

        frozenFrameValid = mono >= 1.0f;
    }

    g.setOpacity (1.0f);
    g.drawImage (frozenFrame, getLocalBounds().toFloat());
}

void FlowerView::paintContent (juce::Graphics& g)
{
    const auto startTicks = juce::Time::getHighResolutionTicks();
    stageStart = startTicks;
    const auto bounds = getLocalBounds().toFloat();

    g.fillAll (Theme::background);

    if (bounds.isEmpty())
        return;

    const auto centre = bounds.getCentre().translated (0.0f, -6.0f);
    const auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.34f;
    const auto breathe = 1.0f + 0.03f * std::sin (time * 0.9f) + 0.07f * level;

    renderPixelLayer (centre, radius * breathe);
    detectBlobs (centre, radius);
    markStage (stageBlobs);

    // Gros pixels nets (plus proche voisin), puis la grille qui les sépare : effet matrice de LED.
    {
        juce::Graphics::ScopedSaveState state (g);
        g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
        g.drawImage (pixels, juce::Rectangle<float> (0.0f, 0.0f, (float) (pixels.getWidth() * pixelSize),
                                                      (float) (pixels.getHeight() * pixelSize)));
    }

    drawPixelGrid (g, bounds);
    markStage (stageBlit);

    drawConstruction (g, bounds, centre, radius);
    markStage (stageConstruction);
    drawTracking (g);
    markStage (stageTracking);
    drawHud (g, bounds);
    markStage (stageHud);

    const auto ms = (float) (juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - startTicks) * 1000.0);
    renderMs += 0.1f * (ms - renderMs);
}

//==============================================================================
// Couche en pixels
//==============================================================================
juce::Colour FlowerView::desat (juce::Colour c) const
{
    if (saturation >= 0.999f)
        return c;

    const auto grey = 0.2126f * c.getFloatRed() + 0.7152f * c.getFloatGreen() + 0.0722f * c.getFloatBlue();
    const auto keep = juce::jlimit (0.0f, 1.0f, saturation);
    return juce::Colour::fromFloatRGBA (grey + keep * (c.getFloatRed() - grey), grey + keep * (c.getFloatGreen() - grey),
                                        grey + keep * (c.getFloatBlue() - grey), c.getFloatAlpha());
}

juce::Colour FlowerView::tint (juce::Colour c) const
{
    const auto warm = juce::jmax (0.0f, eqWarmth) * eq;
    const auto cold = juce::jmax (0.0f, -eqWarmth) * eq;

    c = c.interpolatedWith (juce::Colour (0xffff7a3c), warm * 0.6f).darker (warm * 0.35f);
    c = c.interpolatedWith (juce::Colour (0xffcff8ff), cold * 0.5f).brighter (cold * 0.25f);
    return desat (c.interpolatedWith (Theme::orange.interpolatedWith (Theme::red, 0.5f), distortion * 0.85f));
}

void FlowerView::renderPixelLayer (juce::Point<float> centre, float radius)
{
    const auto cols = (int) std::ceil ((float) getWidth() / (float) pixelSize);
    const auto rows = (int) std::ceil ((float) getHeight() / (float) pixelSize);

    if (! pixels.isValid() || pixels.getWidth() != cols || pixels.getHeight() != rows)
        pixels = juce::Image (juce::Image::RGB, cols, rows, true, juce::SoftwareImageType());

    {
        juce::Graphics lg (pixels);
        lg.addTransform (juce::AffineTransform::scale (1.0f / (float) pixelSize));
        lg.fillAll (desat (Theme::background));

        drawHaloAndBubbles (lg, centre, radius);

        petalUnion.clear();
        const auto warm = eqWarmth * eq;
        const auto weight = 1.0f + 0.35f * warm;  // graves : pétales plus larges, aigus : plus fins

        // Derrière : 6 grands pétales. Devant : 5 pétales, pour une symétrie qui ne tombe jamais juste.
        drawPetalLayer (lg, centre, radius, 6, pi / 6.0f + time * 0.02f, 1.0f - 0.08f * warm, 0.42f * weight,
                        tint (Theme::violet), tint (Theme::pink), 0.75f);
        drawChorusGhosts (lg, centre, radius, 5, -time * 0.03f);
        drawPetalLayer (lg, centre, radius, 5, -time * 0.03f, 0.72f, 0.3f * weight,
                        tint (Theme::cyan), tint (Theme::violet), 1.0f);

        drawPhaserSweep (lg, centre, radius);
        drawStamens (lg, centre, radius);
        drawSparkles (lg, centre, radius);

        // Passe-haut : le cœur se creuse.
        const auto hollow = eqHighPass * eq;

        if (hollow > 0.01f)
        {
            lg.setColour (desat (Theme::background).withAlpha (juce::jmin (1.0f, hollow * 1.5f)));
            lg.fillEllipse (circle (centre, radius * (0.14f + 0.3f * hollow)));
        }

        // Cœur néon, dans la couche en pixels : il passe par la même trame et le même grain que les pétales.
        drawNeonHeart (lg, centre, radius);
    }

    markStage (stagePixels);
    postProcessPixels();
    markStage (stagePost);
}

void FlowerView::drawHaloAndBubbles (juce::Graphics& g, juce::Point<float> centre, float radius) const
{
    const auto haloColour = tint (Theme::violet);
    const auto haloRadius = radius * (1.5f + 0.3f * level);
    juce::ColourGradient halo (haloColour.withAlpha (0.3f), centre, haloColour.withAlpha (0.0f),
                               centre.translated (haloRadius, 0.0f), true);
    halo.addColour (0.45, desat (Theme::cyan).withAlpha (0.07f));
    g.setGradientFill (halo);
    g.fillEllipse (circle (centre, haloRadius));

    // Bulles : de simples points pleins, qui deviennent des grappes de pixels.
    for (const auto& p : particles)
    {
        const auto travel = std::fmod (p.offset + time * p.speed, 1.0f);
        const auto r = radius * (0.25f + travel * 1.35f);
        const auto angle = p.angle + 0.3f * std::sin (time * 0.3f + p.offset * 10.0f);
        const auto size = p.size * (1.0f + travel);

        g.setColour (desat (Theme::cyan.interpolatedWith (Theme::violet, p.offset)).withAlpha (std::sin (travel * pi) * 0.6f));
        g.fillEllipse (circle (centre + direction (angle) * r, size));
    }
}

juce::Path FlowerView::makePetal (float length, float width, int seed) const
{
    // Plus la distorsion monte, moins il y a de points et plus ils sautent : pétales en éclats.
    const auto steps = juce::jmax (4, juce::roundToInt (juce::jmap (distortion, 18.0f, 5.0f)));
    const auto glitchFrame = (int) (time * 7.0f);

    // Chorus : le bord ondule et le pétale se courbe comme une algue dans le courant.
    const auto waveAmount = chorus * (0.05f + 0.2f * chorusDepth);
    const auto wavePhase = twoPi * chorusPhase * 2.0f + (float) seed;

    auto side = [&] (int k, float sign)
    {
        const auto u = (float) k / (float) steps;
        const auto profile = std::pow (juce::jmax (0.0f, std::sin (pi * std::pow (u, 0.85f))), 0.7f) * (1.0f - 0.2f * u);
        const auto jitter = 1.0f + distortion * 0.45f * hashNoise (seed, k * 2 + (sign > 0.0f ? 1 : 0), glitchFrame);
        const auto ripple = 1.0f + waveAmount * std::sin (u * 3.0f * pi + wavePhase);
        const auto bend = waveAmount * width * 1.5f * u * std::sin (u * twoPi - wavePhase);
        return juce::Point<float> (sign * width * profile * jitter * ripple + bend, -u * length);
    };

    juce::Path p;
    p.startNewSubPath (0.0f, 0.0f);

    for (int k = 1; k < steps; ++k)
        p.lineTo (side (k, -1.0f));

    p.lineTo (waveAmount * width * 1.5f * std::sin (-wavePhase), -length);

    for (int k = steps - 1; k >= 1; --k)
        p.lineTo (side (k, 1.0f));

    p.closeSubPath();

    // Pas d'arrondi : à cette résolution il ne se voit pas, et les tracés restent légers à calculer.
    return p;
}

void FlowerView::drawPetalLayer (juce::Graphics& g, juce::Point<float> centre, float radius, int count, float rotation,
                                 float lengthScale, float widthScale, juce::Colour from, juce::Colour to, float alpha)
{
    const auto px = (float) pixelSize;
    const juce::PathStrokeType edgeStroke (px * 0.9f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt);
    const juce::PathStrokeType contourStroke (px * 0.55f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt);

    // Médiums creusés : les pétales se vident, il ne reste que les contours.
    const auto fillAmount = juce::jlimit (0.1f, 1.6f, 1.0f + 0.85f * eqMid * eq);

    for (int i = 0; i < count; ++i)
    {
        const auto phase = (float) i / (float) count;
        const auto angle = rotation + phase * twoPi + 0.05f * std::sin (time * 0.7f + (float) i * 1.3f);
        const auto length = radius * lengthScale * (1.0f + 0.05f * std::sin (time * 1.1f + (float) i * 2.1f));
        const auto width = radius * widthScale;
        const auto tip = centre + direction (angle) * length;
        const auto transform = juce::AffineTransform::rotation (angle).translated (centre);

        const auto shape = makePetal (length, width, i + count * 17);
        auto petal = shape;
        petal.applyTransform (transform);
        petalUnion.addPath (petal);

        // Couleur irisée qui glisse d'un pétale à l'autre.
        const auto colour = from.interpolatedWith (to, 0.5f + 0.5f * std::sin (phase * twoPi + time * 0.4f));

        // Remplissage « verre » : dense au centre, presque transparent au bord.
        juce::ColourGradient fill (colour.withAlpha (juce::jmin (1.0f, 0.36f * alpha * fillAmount)), centre,
                                   colour.withAlpha (0.05f * alpha), tip, false);
        fill.addColour (0.65, Theme::text.withAlpha (0.1f * alpha * fillAmount));
        g.setGradientFill (fill);
        g.fillPath (petal);

        // Courbe de niveau à l'intérieur : la fleur en fil de fer.
        g.setColour (colour.withAlpha (0.45f * alpha));
        g.strokePath (shape, contourStroke, juce::AffineTransform::scale (0.55f).followedBy (transform));

        // Contour lumineux.
        g.setColour (colour.withAlpha (alpha));
        g.strokePath (petal, edgeStroke);
    }
}

void FlowerView::drawChorusGhosts (juce::Graphics& g, juce::Point<float> centre, float radius, int count, float rotation) const
{
    if (chorus < 0.02f)
        return;

    const juce::PathStrokeType stroke ((float) pixelSize * 0.7f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt);

    // Les formes sont calculées une fois, puis chaque voix les tourne et les grossit à sa façon.
    juce::Path shapes[8];
    count = juce::jmin (count, 8);

    for (int i = 0; i < count; ++i)
        shapes[i] = makePetal (radius * 0.72f, radius * 0.3f, i + count * 17);

    for (int voice = 0; voice < chorusVoices; ++voice)
    {
        // Chaque copie oscille avec son propre décalage de phase, comme les voix du chorus.
        const auto voicePhase = (float) voice / (float) chorusVoices;
        const auto angleOffset = (0.03f + 0.16f * chorusSpread) * std::sin (twoPi * (chorusPhase + voicePhase));
        const auto scale = 1.0f + (0.02f + 0.06f * chorusDepth) * std::cos (twoPi * (chorusPhase * 1.3f + voicePhase));
        const auto colour = tint (Theme::cyan.interpolatedWith (Theme::violet, voicePhase));

        juce::Path ghost;

        for (int i = 0; i < count; ++i)
        {
            const auto angle = rotation + (float) i * twoPi / (float) count + angleOffset;
            ghost.addPath (shapes[i], juce::AffineTransform::scale (scale).rotated (angle).translated (centre));
        }

        g.setColour (colour.withAlpha (chorus * 0.5f));
        g.strokePath (ghost, stroke);
    }
}

void FlowerView::drawPhaserSweep (juce::Graphics& g, juce::Point<float> centre, float radius) const
{
    if (phaser < 0.02f)
        return;

    // Une bande irisée par paire d'étages ; plus de feedback = bandes plus larges et plus vives.
    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (petalUnion);

    const auto halfWidth = 0.16f + 0.22f * std::abs (phaserFeedback);

    for (int band = 0; band < phaserBands; ++band)
    {
        const auto angle = twoPi * (phaserPhase + (float) band / (float) phaserBands);
        const auto hue = std::fmod ((float) band / (float) phaserBands * 0.5f + time * 0.05f + phaserPhase * 0.3f, 1.0f);

        for (int layer = 0; layer < 3; ++layer)
        {
            const auto w = halfWidth * (1.0f - 0.3f * (float) layer);
            juce::Path wedge;
            wedge.addPieSegment (circle (centre, radius * 1.3f), angle - w, angle + w, 0.0f);
            g.setColour (desat (juce::Colour::fromHSV (std::fmod (hue + 0.12f * (float) layer, 1.0f), 0.8f, 1.0f, 0.32f * phaser)));
            g.fillPath (wedge);
        }
    }
}

void FlowerView::drawStamens (juce::Graphics& g, juce::Point<float> centre, float radius) const
{
    // Étamines : antennes qui se balancent, avec une perle brillante au bout (le suivi de blobs adore).
    const auto px = (float) pixelSize;
    const juce::PathStrokeType stroke (px * 0.6f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt);

    for (int i = 0; i < 9; ++i)
    {
        const auto angle = (float) i / 9.0f * twoPi + time * 0.05f + 0.3f * std::sin (time * 0.8f + (float) i * 1.7f);
        const auto length = radius * (0.42f + 0.32f * hash01 (i, 3, 0)) * (1.0f + 0.1f * std::sin (time * 1.3f + (float) i));
        const auto bendAngle = angle + 0.45f * std::sin (time * 0.9f + (float) i);
        const auto control = centre + direction (bendAngle) * length * 0.55f;
        const auto tip = centre + direction (angle) * length;

        juce::Path stem;
        stem.startNewSubPath (centre);
        stem.quadraticTo (control, tip);

        const auto colour = tint (Theme::green.interpolatedWith (Theme::cyan, hash01 (i, 5, 1)));
        g.setColour (colour.withAlpha (0.7f));
        g.strokePath (stem, stroke);

        const auto bead = px * (0.7f + 0.5f * level) * (0.8f + 0.6f * hash01 (i, 7, 2));
        g.setColour (colour.brighter (0.6f));
        g.fillEllipse (circle (tip, bead));
    }
}

void FlowerView::drawSparkles (juce::Graphics& g, juce::Point<float> centre, float radius) const
{
    // Aigus : la fleur scintille. Quelques étincelles restent toujours, pour que ça vive.
    const auto cold = juce::jmax (0.0f, -eqWarmth) * eq;
    const auto count = 6 + (int) (60.0f * cold);
    const auto frame = (int) (time * 6.0f);
    const auto px = (float) pixelSize;

    for (int i = 0; i < count; ++i)
    {
        const auto angle = hash01 (i, frame, 11) * twoPi;
        const auto r = radius * (0.25f + 1.0f * hash01 (i, frame, 12));
        const auto pos = centre + direction (angle) * r;
        const auto bright = hash01 (i, frame, 13);

        g.setColour (juce::Colour (0xffeafcff).withAlpha (0.5f + 0.5f * bright));
        g.fillRect (juce::Rectangle<float> (px, px).withCentre (pos));
    }
}

void FlowerView::postProcessPixels()
{
    const auto w = pixels.getWidth();
    const auto h = pixels.getHeight();
    const auto numBytes = (size_t) (w * h * 3);
    rgb.resize (numBytes);
    scratch.resize (numBytes);

    {
        const juce::Image::BitmapData data (pixels, juce::Image::BitmapData::readOnly);

        for (int y = 0; y < h; ++y)
        {
            auto* out = rgb.data() + (size_t) (y * w * 3);

            for (int x = 0; x < w; ++x, out += 3)
            {
                const auto* p = reinterpret_cast<const juce::PixelRGB*> (data.getPixelPointer (x, y));
                out[0] = p->getRed();
                out[1] = p->getGreen();
                out[2] = p->getBlue();
            }
        }
    }

    auto at = [w] (int x, int y) { return (size_t) ((y * w + x) * 3); };

    // 1. Passe-bas de l'EQ : l'image se floute.
    const auto blur = juce::jmin (1.0f, eqLowPass * eq * 1.4f);

    if (blur > 0.02f)
    {
        scratch = rgb;
        const auto mixAmount = (int) (blur * 256.0f);

        for (int y = 1; y < h - 1; ++y)
        {
            for (int x = 1; x < w - 1; ++x)
            {
                for (int c = 0; c < 3; ++c)
                {
                    int sum = 0;

                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx)
                            sum += scratch[at (x + dx, y + dy) + (size_t) c];

                    auto& v = rgb[at (x, y) + (size_t) c];
                    v = (uint8_t) (v + (((sum / 9) - v) * mixAmount >> 8));
                }
            }
        }
    }

    // 2. Décalage RVB : le rouge part d'un côté, le bleu de l'autre (chorus, transitoires). Il suit la saturation du
    //    Dry / Wet global : à 0 %, plus de franges colorées (v11 §3).
    const auto split = juce::roundToInt ((0.6f + chorus * (1.0f + 3.0f * chorusSpread) + transient * 2.0f) * saturation);

    if (split > 0)
    {
        scratch = rgb;

        for (int y = 0; y < h; ++y)
        {
            for (int x = 0; x < w; ++x)
            {
                rgb[at (x, y)] = scratch[at (juce::jmin (w - 1, x + split), y)];
                rgb[at (x, y) + 2] = scratch[at (juce::jmax (0, x - split), y) + 2];
            }
        }
    }

    // 3. Tranches glitch : des bandes horizontales glissent (distorsion, transitoires).
    {
        juce::Random random ((juce::int64) (time * 8.0f) * 7919 + 13);
        const auto numSlices = 1 + (int) (distortion * 6.0f + transient * 5.0f);
        const auto range = 4 + (int) (distortion * 20.0f + transient * 10.0f);
        std::vector<uint8_t>& row = scratch;

        for (int s = 0; s < numSlices; ++s)
        {
            const auto show = random.nextFloat() < 0.3f + 0.5f * distortion + transient;
            const auto y0 = random.nextInt (h);
            const auto sliceHeight = 1 + random.nextInt (2 + (int) (4.0f * distortion));
            const auto shift = random.nextInt (range) - range / 2;

            if (! show || shift == 0)
                continue;

            for (int y = y0; y < juce::jmin (h, y0 + sliceHeight); ++y)
            {
                std::copy (rgb.begin() + (std::ptrdiff_t) at (0, y), rgb.begin() + (std::ptrdiff_t) at (0, y + 1), row.begin());

                for (int x = 0; x < w; ++x)
                {
                    const auto from = ((x - shift) % w + w) % w;
                    std::copy_n (row.begin() + from * 3, 3, rgb.begin() + (std::ptrdiff_t) at (x, y));
                }
            }
        }
    }

    // 4. Pixel sorting : dans quelques colonnes, les zones claires sont triées par luminosité et coulent.
    {
        juce::Random random ((juce::int64) (time * 2.0f) * 104729 + 7);
        const auto amount = 0.08f + 0.4f * distortion + 0.3f * transient;
        const auto numBands = (int) (amount * 14.0f);
        std::vector<uint32_t> run;
        run.reserve ((size_t) h);

        for (int band = 0; band < numBands; ++band)
        {
            const auto x0 = random.nextInt (w);
            const auto bandWidth = 1 + random.nextInt (4);

            for (int x = x0; x < juce::jmin (w, x0 + bandWidth); ++x)
            {
                int y = 0;

                while (y < h)
                {
                    while (y < h && luminance8 (&rgb[at (x, y)]) < 50)
                        ++y;

                    const auto start = y;
                    run.clear();

                    while (y < h && luminance8 (&rgb[at (x, y)]) >= 50)
                    {
                        const auto* p = &rgb[at (x, y)];
                        run.push_back ((uint32_t) luminance8 (p) << 24 | (uint32_t) p[0] << 16 | (uint32_t) p[1] << 8 | p[2]);
                        ++y;
                    }

                    std::sort (run.begin(), run.end(), std::greater<uint32_t>());

                    for (size_t i = 0; i < run.size(); ++i)
                    {
                        auto* p = &rgb[at (x, start + (int) i)];
                        p[0] = (uint8_t) (run[i] >> 16);
                        p[1] = (uint8_t) (run[i] >> 8);
                        p[2] = (uint8_t) run[i];
                    }
                }
            }
        }
    }

    // 5. Postérisation tramée : peu de niveaux par couleur, trame de Bayer. La distorsion en enlève encore.
    {
        const auto levels = 6 - juce::roundToInt (distortion * 2.0f);
        const auto step = 255.0f / (float) (levels - 1);

        for (int y = 0; y < h; ++y)
        {
            for (int x = 0; x < w; ++x)
            {
                const auto threshold = ((float) bayer4[y & 3][x & 3] + 0.5f) / 16.0f;
                auto* p = &rgb[at (x, y)];

                for (int c = 0; c < 3; ++c)
                    p[c] = (uint8_t) juce::jmin (255.0f, std::floor ((float) p[c] / step + threshold) * step);
            }
        }
    }

    const juce::Image::BitmapData data (pixels, juce::Image::BitmapData::writeOnly);

    for (int y = 0; y < h; ++y)
    {
        const auto* in = rgb.data() + (size_t) (y * w * 3);

        for (int x = 0; x < w; ++x, in += 3)
            reinterpret_cast<juce::PixelRGB*> (data.getPixelPointer (x, y))->setARGB (255, in[0], in[1], in[2]);
    }
}

//==============================================================================
// Suivi de blobs : on cherche pour de vrai les zones les plus claires de l'image de la fleur.
//==============================================================================
void FlowerView::detectBlobs (juce::Point<float> centre, float radius)
{
    // On cherche sur une grille deux fois plus grossière (max de 2 x 2 pixels) :
    // des blobs plus gros, moins nombreux, et qui gardent mieux leur numéro d'une image à l'autre.
    const auto fullW = pixels.getWidth();
    const auto fullH = pixels.getHeight();
    const auto w = fullW / 2;
    const auto h = fullH / 2;
    const auto count = w * h;

    if (count == 0 || rgb.size() < (size_t) (fullW * fullH * 3))
        return;

    // Seuil : les 3 % de cases les plus claires, sans descendre trop bas.
    std::array<int, 256> histogram {};
    scratch.resize ((size_t) count);

    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            int lum = 0;

            for (int dy = 0; dy < 2; ++dy)
                for (int dx = 0; dx < 2; ++dx)
                    lum = juce::jmax (lum, luminance8 (&rgb[(size_t) (((y * 2 + dy) * fullW + x * 2 + dx) * 3)]));

            scratch[(size_t) (y * w + x)] = (uint8_t) lum;
            ++histogram[(size_t) lum];
        }
    }

    int threshold = 255, above = 0;

    while (threshold > 0 && above + histogram[(size_t) threshold] < count * 3 / 100)
        above += histogram[(size_t) threshold--];

    threshold = juce::jlimit (115, 230, threshold);

    labels.assign ((size_t) count, 0);
    std::vector<Blob> found;
    const auto px = (float) pixelSize * 2.0f;  // taille d'une case de la grille grossière
    int current = 0;

    for (int start = 0; start < count; ++start)
    {
        if (labels[(size_t) start] != 0 || scratch[(size_t) start] <= threshold)
            continue;

        // Remplissage par propagation (4 voisins).
        ++current;
        stack.clear();
        stack.push_back (start);
        labels[(size_t) start] = current;

        int area = 0, minX = w, minY = h, maxX = 0, maxY = 0;
        float sumX = 0.0f, sumY = 0.0f;

        while (! stack.empty())
        {
            const auto index = stack.back();
            stack.pop_back();

            const auto x = index % w, y = index / w;
            ++area;
            sumX += (float) x;
            sumY += (float) y;
            minX = juce::jmin (minX, x);
            minY = juce::jmin (minY, y);
            maxX = juce::jmax (maxX, x);
            maxY = juce::jmax (maxY, y);

            const int neighbours[4] = { x > 0 ? index - 1 : -1, x < w - 1 ? index + 1 : -1,
                                        y > 0 ? index - w : -1, y < h - 1 ? index + w : -1 };

            for (auto n : neighbours)
            {
                if (n >= 0 && labels[(size_t) n] == 0 && scratch[(size_t) n] > threshold)
                {
                    labels[(size_t) n] = current;
                    stack.push_back (n);
                }
            }
        }

        if (area < 2)
            continue;

        Blob blob;
        blob.area = area;
        blob.centre = { (sumX / (float) area + 0.5f) * px, (sumY / (float) area + 0.5f) * px };
        blob.box = { (float) minX * px, (float) minY * px, (float) (maxX - minX + 1) * px, (float) (maxY - minY + 1) * px };

        // Le cœur est déjà l'œil : on ne le suit pas.
        if (blob.centre.getDistanceFrom (centre) > radius * 0.3f)
            found.push_back (blob);
    }

    std::sort (found.begin(), found.end(), [] (const Blob& a, const Blob& b) { return a.area > b.area; });

    if (found.size() > (size_t) maxTrackedBlobs)
        found.resize ((size_t) maxTrackedBlobs);

    updateTracking (found);
}

void FlowerView::updateTracking (const std::vector<Blob>& found)
{
    std::vector<bool> taken (found.size(), false);

    // Chaque blob suivi reprend le blob détecté le plus proche ; il garde ainsi son numéro.
    for (auto& t : tracked)
    {
        int best = -1;
        auto bestDistance = 45.0f;

        for (size_t i = 0; i < found.size(); ++i)
        {
            const auto d = t.centre.getDistanceFrom (found[i].centre);

            if (! taken[i] && d < bestDistance)
            {
                best = (int) i;
                bestDistance = d;
            }
        }

        if (best >= 0)
        {
            const auto& f = found[(size_t) best];
            taken[(size_t) best] = true;
            t.box = lerp (t.box, f.box, 0.6f);
            t.centre += (f.centre - t.centre) * 0.6f;
            t.area = f.area;
            t.missed = 0;
            ++t.age;
        }
        else
        {
            ++t.missed;
        }
    }

    tracked.erase (std::remove_if (tracked.begin(), tracked.end(), [] (const TrackedBlob& t) { return t.missed > 5; }),
                   tracked.end());

    for (size_t i = 0; i < found.size() && tracked.size() < (size_t) maxTrackedBlobs; ++i)
    {
        if (taken[i])
            continue;

        TrackedBlob t;
        t.id = nextBlobId;
        t.box = found[i].box;
        t.centre = found[i].centre;
        t.area = found[i].area;
        t.tag = (int) (hash01 (nextBlobId, 17, 3) * (float) std::size (blobTags)) % (int) std::size (blobTags);
        tracked.push_back (t);

        nextBlobId = nextBlobId % 999 + 1;
    }
}

//==============================================================================
// Couche nette par-dessus les pixels
//==============================================================================
void FlowerView::drawText (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, float fontSize,
                           bool centred) const
{
    // Police « écran digital » fixe : la fleur et ses jauges gardent leur look quelle que soit la typo de l'interface.
    const juce::Font font (Fonts::digital (juce::jmax (12.0f, fontSize)));
    const auto key = juce::String (fontSize, 1) + "|" + text;
    auto it = textCache.find (key);

    if (it == textCache.end())
    {
        if (textCache.size() > 400)
            textCache.clear();

        juce::GlyphArrangement glyphs;
        glyphs.addLineOfText (font, text, 0.0f, 0.0f);
        it = textCache.emplace (key, std::move (glyphs)).first;
    }

    const auto width = it->second.getBoundingBox (0, -1, true).getWidth();
    const auto x = centred ? area.getCentreX() - width * 0.5f : area.getX();
    const auto baseline = area.getCentreY() + (font.getAscent() - font.getDescent()) * 0.5f;
    it->second.draw (g, juce::AffineTransform::translation (x, baseline));
}

void FlowerView::updateCaches (juce::Rectangle<float> bounds, juce::Point<float> centre, float radius, float scale)
{
    const bool sizeChanged = bounds != cacheBounds || std::abs (scale - cacheScale) > 0.01f;
    const auto imageWidth = juce::jmax (1, (int) std::ceil (bounds.getWidth() * scale));
    const auto imageHeight = juce::jmax (1, (int) std::ceil (bounds.getHeight() * scale));

    // Prépare une image transparente (réutilisée si la taille n'a pas changé) et un Graphics à l'échelle de l'écran.
    auto prepare = [&] (juce::Image& image, int w, int h)
    {
        if (sizeChanged || ! image.isValid())
            image = juce::Image (juce::Image::ARGB, w, h, true);
        else
            image.clear (image.getBounds());
    };

    // Grille entre les gros pixels.
    if (sizeChanged || gridPixelSize != pixelSize)
    {
        gridPixelSize = pixelSize;
        prepare (gridLayer, imageWidth, imageHeight);
        juce::Graphics lg (gridLayer);
        lg.addTransform (juce::AffineTransform::scale (scale));
        lg.setColour (Theme::background.withAlpha (0.5f));

        const auto px = (float) pixelSize;

        for (auto x = px; x < bounds.getWidth(); x += px)
            lg.fillRect (x - 0.35f, 0.0f, 0.7f, bounds.getHeight());

        for (auto y = px; y < bounds.getHeight(); y += px)
            lg.fillRect (0.0f, y - 0.35f, bounds.getWidth(), 0.7f);
    }

    // Graduations : un anneau dessiné une fois, qu'on fait tourner à l'affichage.
    const auto outer = radius * 1.32f;
    const auto ringRadius = outer + 10.0f;

    if (sizeChanged)
    {
        const auto ringSize = (int) std::ceil (ringRadius * 2.0f * scale);
        prepare (ticksLayer, ringSize, ringSize);
        juce::Graphics lg (ticksLayer);
        lg.addTransform (juce::AffineTransform::scale (scale));

        const juce::Point<float> c (ringRadius, ringRadius);
        juce::Path ticks;

        for (int i = 0; i < 72; ++i)
        {
            const auto dir = direction ((float) i * twoPi / 72.0f);
            const auto length = (i % 6 == 0) ? 8.0f : 3.0f;
            ticks.addLineSegment ({ c + dir * outer, c + dir * (outer + length) }, 0.6f);
        }

        lg.setColour (Theme::textDim.withAlpha (0.45f));
        lg.fillPath (ticks);
    }

    // Cercles, axes, repères et code : redessinés quand la taille change ou quand le code défile.
    const auto codeIndex = (int) (time * 0.8f);

    if (sizeChanged || codeIndex != staticCodeIndex || std::abs (saturation - staticSaturation) > 0.02f)
    {
        staticCodeIndex = codeIndex;
        staticSaturation = saturation;
        prepare (staticLayer, imageWidth, imageHeight);
        juce::Graphics lg (staticLayer);
        lg.addTransform (juce::AffineTransform::scale (scale));

        lg.setColour (Theme::textDim.withAlpha (0.22f));

        for (auto f : { 0.45f, 1.0f, 1.32f })
            lg.drawEllipse (circle (centre, radius * f), 0.6f);

        lg.fillRect (centre.x - radius * 1.55f, centre.y - 0.25f, radius * 3.1f, 0.5f);
        lg.fillRect (centre.x - 0.25f, centre.y - radius * 1.55f, 0.5f, radius * 3.1f);

        // Repères angulaires.
        lg.setColour (Theme::textDim.withAlpha (0.7f));

        for (int i = 0; i < 4; ++i)
        {
            const auto pos = centre + direction ((float) i * pi * 0.5f) * (outer + 20.0f);
            drawText (lg, juce::String (i * 90).paddedLeft ('0', 3), juce::Rectangle<float> (32.0f, 12.0f).withCentre (pos), 9.0f, true);
        }

        // Code en surimpression, qui défile doucement.
        const int numLines = (int) std::size (codeLines);
        auto textPos = centre + juce::Point<float> (radius * 0.85f, radius * 0.25f);

        for (int i = 0; i < 7; ++i)
        {
            lg.setColour (desat (Theme::cyan).withAlpha (0.18f + 0.06f * (float) (i % 3)));
            drawText (lg, codeLines[(codeIndex + i) % numLines], juce::Rectangle<float> (textPos.x, textPos.y, 190.0f, 12.0f), 9.0f);
            textPos.y += 12.0f;
        }
    }

    cacheBounds = bounds;
    cacheScale = scale;
}

void FlowerView::drawPixelGrid (juce::Graphics& g, juce::Rectangle<float> bounds) const
{
    // Attention : une image se dessine avec l'opacité de la couleur courante.
    g.setOpacity (1.0f);

    if (gridLayer.isValid())
        g.drawImageTransformed (gridLayer, juce::AffineTransform::scale (1.0f / cacheScale));

    // Balayage d'un « scanner » qui descend lentement.
    const auto scanY = std::fmod (time * 45.0f, bounds.getHeight() + 80.0f) - 40.0f;
    const auto scanColour = desat (Theme::cyan);
    juce::ColourGradient scan (scanColour.withAlpha (0.0f), 0.0f, scanY - 30.0f, scanColour.withAlpha (0.0f), 0.0f, scanY + 4.0f, false);
    scan.addColour (0.85, scanColour.withAlpha (0.09f));
    g.setGradientFill (scan);
    g.fillRect (bounds.getX(), scanY - 30.0f, bounds.getWidth(), 34.0f);
    g.setColour (scanColour.withAlpha (0.25f));
    g.fillRect (bounds.getX(), scanY + 3.0f, bounds.getWidth(), 0.8f);
}

void FlowerView::drawConstruction (juce::Graphics& g, juce::Rectangle<float> bounds, juce::Point<float> centre, float radius) const
{
    juce::ignoreUnused (bounds);
    g.setOpacity (1.0f);  // une image se dessine avec l'opacité de la couleur courante

    if (staticLayer.isValid())
        g.drawImageTransformed (staticLayer, juce::AffineTransform::scale (1.0f / cacheScale));

    // L'anneau de graduations tourne lentement.
    if (ticksLayer.isValid())
    {
        const auto ringRadius = radius * 1.32f + 10.0f;
        g.drawImageTransformed (ticksLayer, juce::AffineTransform::scale (1.0f / cacheScale)
                                                .translated (-ringRadius, -ringRadius)
                                                .rotated (time * 0.05f)
                                                .translated (centre));
    }
}

void FlowerView::drawTracking (juce::Graphics& g) const
{
    if (tracked.empty())
        return;

    const TrackedBlob* lock = nullptr;

    for (const auto& t : tracked)
        if (t.age > 2 && (lock == nullptr || t.area > lock->area))
            lock = &t;

    // Liens : chaque blob vers ses deux plus proches voisins, en pointillés (un seul tracé).
    juce::Path links;

    for (size_t i = 0; i < tracked.size(); ++i)
    {
        size_t nearest[2] = { i, i };
        float distances[2] = { 1.0e9f, 1.0e9f };

        for (size_t j = 0; j < tracked.size(); ++j)
        {
            if (j == i)
                continue;

            const auto d = tracked[i].centre.getDistanceFrom (tracked[j].centre);

            if (d < distances[0])
            {
                nearest[1] = nearest[0];
                distances[1] = distances[0];
                nearest[0] = j;
                distances[0] = d;
            }
            else if (d < distances[1])
            {
                nearest[1] = j;
                distances[1] = d;
            }
        }

        for (auto j : nearest)
            if (j != i && j > i)
            {
                links.startNewSubPath (tracked[i].centre);
                links.lineTo (tracked[j].centre);
            }
    }

    {
        const float dashes[] = { 3.0f, 3.0f };
        juce::Path dashed;
        juce::PathStrokeType (0.6f).createDashedStroke (dashed, links, dashes, 2);
        g.setColour (Theme::text.withAlpha (0.3f));
        g.fillPath (dashed);
    }

    // Boîtes : coins marqués, numéro, étiquette, position. Que des rectangles : rapide à dessiner.
    int labelled = 0;

    for (const auto& t : tracked)
    {
        if (t.age < 1)
            continue;

        auto box = t.box.expanded (4.0f);
        box = box.withSizeKeepingCentre (juce::jmax (14.0f, box.getWidth()), juce::jmax (14.0f, box.getHeight()));

        const bool isLock = &t == lock;
        const auto fade = 1.0f - (float) t.missed / 6.0f;
        const auto colour = desat (isLock ? Theme::orange : (t.tag % 3 == 0 ? Theme::green : Theme::cyan)).withAlpha (0.9f * fade);

        g.setColour (colour.withAlpha (0.35f * fade));
        g.drawRect (box, 0.6f);

        // Coins en équerre (de simples rectangles : rapides à dessiner).
        g.setColour (colour);
        const auto c = juce::jmin (5.0f, box.getWidth() * 0.4f);
        constexpr float thick = 1.4f;
        g.fillRect (box.getX(), box.getY(), c, thick);
        g.fillRect (box.getX(), box.getY(), thick, c);
        g.fillRect (box.getRight() - c, box.getY(), c, thick);
        g.fillRect (box.getRight() - thick, box.getY(), thick, c);
        g.fillRect (box.getX(), box.getBottom() - thick, c, thick);
        g.fillRect (box.getX(), box.getBottom() - c, thick, c);
        g.fillRect (box.getRight() - c, box.getBottom() - thick, c, thick);
        g.fillRect (box.getRight() - thick, box.getBottom() - c, thick, c);

        if (isLock)
        {
            // Viseur sur la cible verrouillée.
            g.setColour (desat (Theme::orange).withAlpha (0.55f));
            const auto p = t.centre;
            g.fillRect (p.x - 26.0f, p.y - 0.4f, juce::jmax (0.0f, box.getX() - 2.0f - (p.x - 26.0f)), 0.8f);
            g.fillRect (box.getRight() + 2.0f, p.y - 0.4f, juce::jmax (0.0f, p.x + 24.0f - box.getRight()), 0.8f);
            g.fillRect (p.x - 0.4f, p.y - 26.0f, 0.8f, juce::jmax (0.0f, box.getY() - 2.0f - (p.y - 26.0f)));
            g.fillRect (p.x - 0.4f, box.getBottom() + 2.0f, 0.8f, juce::jmax (0.0f, p.y + 24.0f - box.getBottom()));
        }

        if (labelled < 7 || isLock)
        {
            ++labelled;
            const auto name = juce::String ("#") + juce::String (t.id).paddedLeft ('0', 3) + " "
                            + (isLock ? juce::String ("LOCK") : juce::String (blobTags[t.tag]));

            g.setColour (colour);
            drawText (g, name, juce::Rectangle<float> (box.getX(), box.getY() - 12.0f, 90.0f, 11.0f), 8.5f);

            // Coordonnées : seulement pour la cible verrouillée (elles changent à chaque image).
            if (isLock)
            {
                const auto w = (float) juce::jmax (1, getWidth());
                const auto h = (float) juce::jmax (1, getHeight());
                g.setColour (colour.withAlpha (0.6f * fade));
                drawText (g, "x" + juce::String (t.centre.x / w, 2) + " y" + juce::String (t.centre.y / h, 2) + " a" + juce::String (t.area),
                          juce::Rectangle<float> (box.getX(), box.getBottom() + 1.0f, 100.0f, 10.0f), 8.5f);
            }
        }
    }
}

juce::Colour FlowerView::presetColour() const
{
    float red = 0.0f, green = 0.0f, blue = 0.0f, weight = 0.0f;

    for (const auto& m : modules)
    {
        if (m.intensity <= 0.001f)
            continue;

        red += m.colour.getFloatRed() * m.intensity;
        green += m.colour.getFloatGreen() * m.intensity;
        blue += m.colour.getFloatBlue() * m.intensity;
        weight += m.intensity;
    }

    if (weight <= 0.001f)
        return desat (Theme::cyan.interpolatedWith (juce::Colours::white, 0.3f));

    return desat (juce::Colour::fromFloatRGBA (red / weight, green / weight, blue / weight, 1.0f));
}

void FlowerView::drawNeonHeart (juce::Graphics& g, juce::Point<float> centre, float radius) const
{
    // Lumière néon au cœur : un halo qui bave, un noyau blanc chaud, et du grain. Dessinée dans la couche en
    // pixels (basse résolution), elle reste floue et granuleuse comme le reste de la fleur, jamais nette.
    const auto colour = presetColour();
    const auto coreRadius = radius * 0.13f;
    const auto energy = juce::jmin (1.0f, 0.35f + 0.55f * pulse + 0.7f * flash);

    // Halo : à peu près la taille de l'ancienne lueur du cœur, un peu plus grand avec le son et sur un flash.
    const auto neon = desat (colour.withSaturation (juce::jmin (1.0f, colour.getSaturation() * 1.3f + 0.15f)));
    const auto haloRadius = coreRadius * (1.9f + 0.6f * pulse + 1.1f * flash);
    juce::ColourGradient halo (neon.withAlpha (juce::jmin (1.0f, 0.5f + 0.25f * pulse + 0.25f * flash)), centre,
                               neon.withAlpha (0.0f), centre.translated (haloRadius, 0.0f), true);
    halo.addColour (0.45, neon.withAlpha (0.2f + 0.15f * pulse + 0.2f * flash));
    g.setGradientFill (halo);
    g.fillEllipse (circle (centre, haloRadius));

    // Noyau : point blanc brûlant qui vire à la couleur néon.
    const auto coreSize = coreRadius * (0.55f + 0.3f * pulse + 0.45f * flash);
    juce::ColourGradient core (juce::Colours::white.withAlpha (0.8f + 0.2f * energy), centre,
                               neon.withAlpha (0.0f), centre.translated (coreSize, 0.0f), true);
    core.addColour (0.45, neon.brighter (0.5f).withAlpha (0.95f));
    g.setGradientFill (core);
    g.fillEllipse (circle (centre, coreSize));

    // Grain : une poussière de pixels lumineux autour du cœur, différente à chaque image.
    const auto frame = (int) (time * 30.0f);
    const auto dot = (float) pixelSize;

    for (int i = 0; i < 48; ++i)
    {
        const auto angle = hash01 (i, frame, 11) * twoPi;
        const auto distance = haloRadius * 0.9f * std::sqrt (hash01 (i, frame, 23));
        const auto alpha = (0.25f + 0.6f * energy) * hash01 (i, frame, 37) * (1.0f - distance / haloRadius);
        g.setColour (colour.brighter (0.5f).withAlpha (juce::jlimit (0.0f, 1.0f, alpha)));
        g.fillRect (juce::Rectangle<float> (dot, dot).withCentre (centre + direction (angle) * distance));
    }
}

void FlowerView::drawHud (juce::Graphics& g, juce::Rectangle<float> bounds) const
{
    auto area = bounds.reduced (18.0f, 16.0f);

    // Seuls les effets affichés ont une jauge (brief v9 §8), sans trou entre elles.
    auto isShown = [this] (int index)
    {
        return visibleModules.empty() || ! juce::isPositiveAndBelow (index, (int) visibleModules.size()) || visibleModules[(size_t) index];
    };

    int shown = 0;

    for (int i = 0; i < (int) modules.size(); ++i)
        shown += isShown (i) ? 1 : 0;

    // Fond sombre derrière le texte pour qu'il reste lisible sur les pixels.
    g.setColour (Theme::background.withAlpha (0.7f));
    g.fillRect (area.getX() - 6.0f, area.getY() - 4.0f, 270.0f, 58.0f + 14.0f * (float) shown);

    // Les nombres sont arrondis : moins de textes différents à composer.
    const auto shownDb = std::round (levelDb * 2.0f) * 0.5f;
    const auto shownMs = std::round (renderMs * 2.0f) * 0.5f;

    g.setColour (Theme::textDim.brighter (0.3f));
    drawText (g, Branding::creditLine, area.removeFromTop (14.0f), 10.0f);
    drawText (g, "OUT " + (levelDb <= -99.0f ? juce::String ("-inf") : juce::String (shownDb, 1)) + " dB", area.removeFromTop (14.0f), 10.0f);
    drawText (g, "BLOBS " + juce::String ((int) tracked.size()).paddedLeft ('0', 2) + "  PX " + juce::String (pixelSize)
                     + "  " + juce::String (shownMs, 1) + " ms",
              area.removeFromTop (14.0f), 10.0f);
    area.removeFromTop (8.0f);

    // Modules dans l'ordre de la chaîne.
    for (auto index : audioProcessor.getRack().getOrder())
    {
        if (! isShown (index))
            continue;

        const auto& m = modules[(size_t) index];
        auto line = area.removeFromTop (14.0f);
        const bool on = m.intensity > 0.01f;
        const auto colour = on ? desat (m.colour) : Theme::textDim.withAlpha (0.5f);

        g.setColour (colour);
        g.drawRect (juce::Rectangle<float> (line.getX(), line.getCentreY() - 3.0f, 6.0f, 6.0f), 1.0f);
        if (on)
            g.fillRect (juce::Rectangle<float> (line.getX() + 1.5f, line.getCentreY() - 1.5f, 3.0f, 3.0f));

        drawText (g, m.name.toUpperCase(), line.withTrimmedLeft (14.0f), 10.0f);

        // Jauge d'intensité en segments de LED, dans la couleur de l'effet (éteints : gris sombre).
        constexpr int segments = 12;
        const auto gauge = juce::Rectangle<float> (line.getX() + 120.0f, line.getCentreY() - 2.0f, 72.0f, 4.0f);
        const auto segmentWidth = gauge.getWidth() / (float) segments;
        const auto lit = juce::roundToInt (m.intensity * (float) segments);
        juce::RectangleList<float> litSegments, darkSegments;

        for (int s = 0; s < segments; ++s)
            (s < lit ? litSegments : darkSegments).addWithoutMerging ({ gauge.getX() + (float) s * segmentWidth, gauge.getY(), segmentWidth - 2.0f, gauge.getHeight() });

        g.setColour (Theme::grid);
        g.fillRectList (darkSegments);
        g.setColour (colour);
        g.fillRectList (litSegments);
    }
}
