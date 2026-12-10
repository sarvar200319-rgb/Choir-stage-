#include "PluginEditor.h"

namespace
{
const juce::Colour kGold (0xffe8b84a);
const juce::Colour kBg (0xff0b0907);

struct LayoutPreset
{
    const char* name;
    float x[4], y[4]; // порядок: Sopranos, Altos, Tenors, Basses
};

const LayoutPreset kLayouts[] = {
    { "Concert",              { -0.60f, -0.20f, 0.20f, 0.60f }, { 0.45f, 0.50f, 0.50f, 0.45f } },
    { "Wide",                 { -0.90f, -0.30f, 0.30f, 0.90f }, { 0.35f, 0.35f, 0.35f, 0.35f } },
    { "Antiphonal",           { -0.85f,  0.85f, -0.45f, 0.45f }, { 0.35f, 0.35f, 0.75f, 0.75f } },
    { "Cathedral (far)",      { -0.60f, -0.20f, 0.20f, 0.60f }, { 0.90f, 0.92f, 0.92f, 0.90f } },
    { "Close (intimate)",     { -0.40f, -0.13f, 0.13f, 0.40f }, { 0.08f, 0.10f, 0.10f, 0.08f } },
    { "Tight block",          { -0.15f, -0.05f, 0.05f, 0.15f }, { 0.50f, 0.50f, 0.50f, 0.50f } },
    { "Tiered (bass at back)", { -0.35f, 0.35f, -0.35f, 0.35f }, { 0.15f, 0.15f, 0.55f, 0.55f } },
};
constexpr int kNumLayouts = (int) (sizeof (kLayouts) / sizeof (kLayouts[0]));
} // namespace

// ============================================================================ Stage
juce::Colour StageComponent::groupColour (int g)
{
    static const juce::Colour c[4] = { juce::Colour (0xffe0607f), juce::Colour (0xffe3a93a),
                                       juce::Colour (0xff46a873), juce::Colour (0xff5688d6) };
    return c[g];
}

StageComponent::StageComponent (ChoirStageProcessor& p) : proc (p)
{
    startTimerHz (30);
}

juce::Rectangle<float> StageComponent::floorRect() const
{
    return getLocalBounds().toFloat().reduced (30.0f, 0.0f).withTrimmedTop (150.0f).withTrimmedBottom (28.0f);
}

StageComponent::Geo StageComponent::geometry (int g) const
{
    const auto f = floorRect();
    const float x = *proc.apvts.getRawParameterValue (ids::gx (g));
    const float y = *proc.apvts.getRawParameterValue (ids::gy (g));
    const float scale = 1.0f - 0.5f * y;
    const float px = f.getX() + (x * 0.5f + 0.5f) * f.getWidth();
    const float py = f.getBottom() - y * f.getHeight();
    const int n = (int) std::lround (proc.apvts.getRawParameterValue ("voices")->load());
    const float w = 15.0f * scale, h = 46.0f * scale;
    const int cols = (n + 1) / 2;
    const float gw = (float) cols * w * 0.8f + w * 0.5f;
    return { { px, py }, scale, juce::Rectangle<float> (gw, h + w * 1.0f).withCentre ({ px, py - h * 0.45f }) };
}

int StageComponent::hitTest (juce::Point<float> p) const
{
    int best = -1;
    float bestY = -1.0f;
    for (int g = 0; g < choir::kGroups; ++g)
    {
        const auto geo = geometry (g);
        if (geo.hit.expanded (6.0f).contains (p) && geo.base.y > bestY) // ближние группы сверху
        {
            best = g;
            bestY = geo.base.y;
        }
    }
    return best;
}

juce::Rectangle<float> StageComponent::leadRect() const
{
    const auto f = floorRect();
    return juce::Rectangle<float> (46.0f, 120.0f).withCentre ({ f.getCentreX(), f.getBottom() - 54.0f });
}

void StageComponent::toggleLead()
{
    if (auto* p = proc.apvts.getParameter ("lead"))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f);
        p->endChangeGesture();
    }
}

void StageComponent::setPosition (int g, float x, float y)
{
    if (auto* px = proc.apvts.getParameter (ids::gx (g)))
        px->setValueNotifyingHost (px->convertTo0to1 (juce::jlimit (-1.0f, 1.0f, x)));
    if (auto* py = proc.apvts.getParameter (ids::gy (g)))
        py->setValueNotifyingHost (py->convertTo0to1 (juce::jlimit (0.0f, 1.0f, y)));
}

void StageComponent::mouseDown (const juce::MouseEvent& e)
{
    if (leadRect().expanded (6.0f).contains (e.position))
    {
        toggleLead();
        return;
    }
    dragging = hitTest (e.position);
    if (dragging >= 0)
    {
        proc.apvts.getParameter (ids::gx (dragging))->beginChangeGesture();
        proc.apvts.getParameter (ids::gy (dragging))->beginChangeGesture();
        mouseDrag (e);
    }
}

void StageComponent::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0) return;
    const auto f = floorRect();
    // под пальцем держим середину группы, а не её "ноги"
    const float h = geometry (dragging).scale * 46.0f * 0.4f;
    const float x = ((e.position.x - f.getX()) / f.getWidth()) * 2.0f - 1.0f;
    const float y = (f.getBottom() - (e.position.y + h)) / f.getHeight();
    setPosition (dragging, x, y);
}

void StageComponent::mouseUp (const juce::MouseEvent&)
{
    if (dragging >= 0)
    {
        proc.apvts.getParameter (ids::gx (dragging))->endChangeGesture();
        proc.apvts.getParameter (ids::gy (dragging))->endChangeGesture();
        dragging = -1;
    }
}

void StageComponent::mouseMove (const juce::MouseEvent& e)
{
    const int h = hitTest (e.position);
    if (h != hover)
    {
        hover = h;
        setMouseCursor (h >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
    }
}

void StageComponent::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int g = hitTest (e.position);
    if (g < 0) return;
    for (const auto& id : { ids::gx (g), ids::gy (g) })
    {
        auto* p = proc.apvts.getParameter (id);
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->getDefaultValue());
        p->endChangeGesture();
    }
}

void StageComponent::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int g = hitTest (e.position);
    if (g < 0) return;
    auto* p = proc.apvts.getParameter (ids::gl (g));
    p->beginChangeGesture();
    p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, p->getValue() + w.deltaY * 0.25f));
    p->endChangeGesture();
}

void StageComponent::drawFigure (juce::Graphics& g, float cx, float baseY, float w, float h, juce::Colour c, float alpha) const
{
    juce::Path body;
    body.startNewSubPath (cx - w * 0.5f, baseY);
    body.lineTo (cx - w * 0.30f, baseY - h * 0.62f);
    body.quadraticTo (cx, baseY - h * 0.80f, cx + w * 0.30f, baseY - h * 0.62f);
    body.lineTo (cx + w * 0.5f, baseY);
    body.closeSubPath();
    g.setGradientFill (juce::ColourGradient (c.brighter (0.25f).withAlpha (alpha), cx, baseY - h * 0.8f,
                                             c.darker (0.55f).withAlpha (alpha), cx, baseY, false));
    g.fillPath (body);
    g.setColour (c.brighter (0.5f).withAlpha (alpha));
    g.fillEllipse (cx - w * 0.19f, baseY - h * 0.98f, w * 0.38f, w * 0.38f);
}

void StageComponent::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const auto f = floorRect();

    // стены собора
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff17100a), b.getCentreX(), 0.0f, kBg, b.getCentreX(), b.getBottom(), false));
    g.fillRect (b);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0x55e8a03a), b.getCentreX(), f.getY() + 10.0f,
                                             juce::Colour (0x00e8a03a), b.getCentreX(), f.getY() + 10.0f, true));
    g.fillEllipse (b.getCentreX() - 330.0f, f.getY() - 150.0f, 660.0f, 300.0f);

    // стрельчатые арки
    g.setColour (juce::Colour (0x40c88a3a));
    for (int i = -3; i <= 3; ++i)
    {
        const float cx = b.getCentreX() + (float) i * b.getWidth() / 6.2f;
        const float hw = b.getWidth() / 17.0f;
        juce::Path arch;
        arch.startNewSubPath (cx - hw, f.getY() + 40.0f);
        arch.lineTo (cx - hw, f.getY() - 40.0f);
        arch.quadraticTo (cx - hw, f.getY() - 85.0f, cx, f.getY() - 125.0f);
        arch.quadraticTo (cx + hw, f.getY() - 85.0f, cx + hw, f.getY() - 40.0f);
        arch.lineTo (cx + hw, f.getY() + 40.0f);
        g.strokePath (arch, juce::PathStrokeType (1.4f));
    }

    // пол в перспективе
    g.setColour (juce::Colour (0x30f0c070));
    for (int i = -6; i <= 6; ++i)
    {
        const float xb = b.getCentreX() + (float) i * f.getWidth() / 9.0f;
        const float xt = b.getCentreX() + (float) i * f.getWidth() / 24.0f;
        g.drawLine (xt, f.getY(), xb, f.getBottom() + 18.0f, 1.0f);
    }
    for (int i = 0; i < 5; ++i)
    {
        const float t = (float) i / 4.0f;
        const float yy = f.getY() + (1.0f - (1.0f - t) * (1.0f - t)) * f.getHeight();
        g.drawHorizontalLine ((int) yy, f.getX(), f.getRight());
    }

    // заголовок и подсказка
    g.setColour (kGold);
    g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
    g.drawText ("CHOIR STAGE", getLocalBounds().removeFromTop (60).reduced (0, 6), juce::Justification::centred);
    g.setColour (juce::Colour (0xff9c8a6a));
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("drag the groups: left/right = pan, forward/back = distance   |   wheel = group level   |   double-click = reset",
                getLocalBounds().removeFromTop (84).removeFromBottom (22), juce::Justification::centred);

    const bool choirOn = proc.apvts.getRawParameterValue ("choir")->load() > 0.5f;
    const bool leadOn = proc.apvts.getRawParameterValue ("lead")->load() > 0.5f;

    // группы: дальние рисуем первыми
    const int n = (int) std::lround (proc.apvts.getRawParameterValue ("voices")->load());
    int order[4] = { 0, 1, 2, 3 };
    std::sort (order, order + 4, [&] (int a, int c) { return geometry (a).base.y < geometry (c).base.y; });

    for (int gi : order)
    {
        const auto geo = geometry (gi);
        const auto col = groupColour (gi);
        const float lvl = proc.apvts.getRawParameterValue (ids::gl (gi))->load();
        const float alpha = juce::jlimit (0.25f, 1.0f, 0.35f + 0.65f * std::min (1.0f, lvl)) * (1.0f - 0.25f * (1.0f - geo.scale) * 2.0f) * (choirOn ? 1.0f : 0.25f);

        const bool active = (gi == dragging || gi == hover);
        g.setColour (col.withAlpha (active ? 0.30f : 0.12f));
        g.fillEllipse (geo.hit.expanded (10.0f, 4.0f).withY (geo.base.y - 10.0f * geo.scale).withHeight (20.0f * geo.scale));

        const float w = 15.0f * geo.scale, h = 46.0f * geo.scale;
        const int cols = (n + 1) / 2;
        for (int row = 1; row >= 0; --row)
            for (int c = 0; c < cols; ++c)
            {
                const int idx = row * cols + c;
                if (idx >= n) continue;
                const float cx = geo.base.x + ((float) c - (float) (cols - 1) * 0.5f) * w * 0.8f + (row ? w * 0.4f : 0.0f);
                drawFigure (g, cx, geo.base.y - (row ? 7.0f * geo.scale : 0.0f), w, h, col, alpha);
            }

        if (active)
        {
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
            const juce::String text = juce::String (ids::groupName[gi]).toUpperCase() + "   "
                                      + (lvl < 0.001f ? juce::String ("-inf") : juce::String (juce::Decibels::gainToDecibels (lvl), 1)) + " dB";
            g.drawText (text, geo.hit.expanded (60.0f, 0.0f).translated (0.0f, -16.0f).withHeight (14.0f), juce::Justification::centred);
        }
    }

    // главный певец: одна светлая фигура впереди по центру (клик - вкл/выкл)
    {
        const auto lr = leadRect();
        const float lcx = lr.getCentreX(), lby = lr.getBottom() - 6.0f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (leadOn ? 0x66ffe6a0 : 0x10ffe6a0), lcx, lby - 60.0f,
                                                 juce::Colour (0x00ffe6a0), lcx, lby - 60.0f + 80.0f, true));
        g.fillEllipse (lcx - 70.0f, lby - 130.0f, 140.0f, 140.0f);
        drawFigure (g, lcx, lby, 26.0f, 80.0f, juce::Colour (0xfff1e3bd), leadOn ? 1.0f : 0.3f);
        g.setColour (leadOn ? juce::Colour (0xffffe9a8) : juce::Colour (0xff6f6248));
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (leadOn ? "LEAD ON" : "LEAD OFF", (int) lcx - 40, (int) lby + 4, 80, 14, juce::Justification::centred);
    }

    // слушатель
    const float lx = b.getCentreX() + 120.0f, ly = f.getBottom() + 14.0f;
    g.setColour (kGold.withAlpha (0.8f));
    g.fillEllipse (lx - 5.0f, ly - 5.0f, 10.0f, 10.0f);
    g.setColour (kGold.withAlpha (0.35f));
    g.drawEllipse (lx - 11.0f, ly - 11.0f, 22.0f, 22.0f, 1.0f);
    g.setFont (juce::FontOptions (10.0f));
    g.drawText ("LISTENER", (int) lx + 16, (int) ly - 7, 70, 14, juce::Justification::left);
}

// ============================================================================ Look & feel
ChoirLookAndFeel::ChoirLookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId, juce::Colour (0xffd8c9a8));
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, juce::Colour (0xffb9a888));
    setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff1c1610));
    setColour (juce::ComboBox::textColourId, juce::Colour (0xffe8d9b8));
    setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff5b4a2a));
    setColour (juce::ComboBox::arrowColourId, kGold);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff1c1610));
    setColour (juce::PopupMenu::textColourId, juce::Colour (0xffe8d9b8));
    setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff5b4a2a));
}

void ChoirLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&)
{
    const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.0f);
    const float d = std::min (r.getWidth(), r.getHeight());
    const auto c = r.getCentre();
    const float rad = d * 0.5f;
    const float ang = start + pos * (end - start);

    juce::Path track;
    track.addCentredArc (c.x, c.y, rad, rad, 0.0f, start, end, true);
    g.setColour (juce::Colour (0xff2a2116));
    g.strokePath (track, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    juce::Path val;
    val.addCentredArc (c.x, c.y, rad, rad, 0.0f, start, ang, true);
    g.setColour (kGold);
    g.strokePath (val, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setColour (juce::Colour (0xff191410));
    g.fillEllipse (c.x - rad * 0.68f, c.y - rad * 0.68f, rad * 1.36f, rad * 1.36f);
    juce::Path tick;
    tick.addRoundedRectangle (-1.5f, -rad * 0.62f, 3.0f, rad * 0.32f, 1.5f);
    g.setColour (juce::Colour (0xfff2e2b8));
    g.fillPath (tick, juce::AffineTransform::rotation (ang).translated (c.x, c.y));
}

void ChoirLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    const auto r = b.getLocalBounds().toFloat().reduced (1.5f);
    const bool on = b.getToggleState();
    g.setColour (on ? juce::Colour (0xff2a2012) : juce::Colour (0xff17120c));
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    g.setColour (on ? kGold : juce::Colour (0xff5b4a2a));
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, highlighted ? 2.0f : 1.4f);
    // значок питания
    const auto c = juce::Point<float> (r.getX() + r.getHeight() * 0.62f, r.getCentreY());
    juce::Path arc;
    arc.addCentredArc (c.x, c.y, 6.0f, 6.0f, 0.0f, 0.55f, juce::MathConstants<float>::twoPi - 0.55f, true);
    arc.startNewSubPath (c.x, c.y - 8.0f);
    arc.lineTo (c.x, c.y - 1.5f);
    g.strokePath (arc, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (on ? kGold : juce::Colour (0xff9c8a6a));
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawText (b.getButtonText(), r.withTrimmedLeft (r.getHeight() * 1.0f), juce::Justification::centredLeft);
}

void ChoirLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                         juce::Slider::SliderStyle, juce::Slider& s)
{
    const float cy = (float) y + (float) h * 0.5f;
    g.setColour (juce::Colour (0xff2a2116));
    g.fillRoundedRectangle ((float) x, cy - 2.0f, (float) w, 4.0f, 2.0f);
    const auto col = s.findColour (juce::Slider::thumbColourId);
    g.setColour (col);
    g.fillRoundedRectangle ((float) x, cy - 2.0f, pos - (float) x, 4.0f, 2.0f);
    g.fillEllipse (pos - 6.0f, cy - 6.0f, 12.0f, 12.0f);
}

// ============================================================================ Editor
void ChoirStageEditor::addKnob (Knob& k, const juce::String& text, const juce::String& paramId)
{
    k.slider.setLookAndFeel (&laf);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16);
    addAndMakeVisible (k.slider);
    k.label.setText (text.toUpperCase(), juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    addAndMakeVisible (k.label);
    k.att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, paramId, k.slider);
}

ChoirStageEditor::ChoirStageEditor (ChoirStageProcessor& p) : AudioProcessorEditor (&p), proc (p), stage (p)
{
    setLookAndFeel (&laf);
    setSize (940, 660);

    addAndMakeVisible (stage);

    addKnob (kVoices, "Voices", "voices");
    addKnob (kSpread, "Spread", "spread");
    addKnob (kVibrato, "Vibrato", "vibrato");
    addKnob (kRev, "Reverb", "revmix");
    addKnob (kSize, "Hall size", "revsize");
    addKnob (kMix, "Mix", "mix");
    addKnob (kOut, "Output", "out");
    kOut.slider.setTextValueSuffix (" dB");

    harmonyBox.addItemList (proc.apvts.getParameter ("harmony")->getAllValueStrings(), 1);
    addAndMakeVisible (harmonyBox);
    harmonyAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "harmony", harmonyBox);
    harmonyLabel.setText ("HARMONY", juce::dontSendNotification);
    harmonyLabel.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    addAndMakeVisible (harmonyLabel);

    for (auto* b : { &leadBtn, &choirBtn })
    {
        b->setLookAndFeel (&laf);
        addAndMakeVisible (*b);
    }
    leadAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "lead", leadBtn);
    choirAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "choir", choirBtn);

    for (int i = 0; i < kNumLayouts; ++i) layoutBox.addItem (kLayouts[i].name, i + 1);
    layoutBox.setTextWhenNothingSelected ("Choose a stage layout...");
    layoutBox.onChange = [this] { applyLayout (layoutBox.getSelectedId() - 1); };
    addAndMakeVisible (layoutBox);
    layoutLabel.setText ("STAGE LAYOUT", juce::dontSendNotification);
    layoutLabel.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    addAndMakeVisible (layoutLabel);

    for (int g = 0; g < choir::kGroups; ++g)
    {
        auto& s = levelSlider[g];
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 18);
        s.setColour (juce::Slider::thumbColourId, StageComponent::groupColour (g));
        s.setLookAndFeel (&laf);
        s.setTextValueSuffix ("");
        addAndMakeVisible (s);
        levelAtt[g] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, ids::gl (g), s);
        levelLabel[g].setText (juce::String (ids::groupName[g]).toUpperCase(), juce::dontSendNotification);
        levelLabel[g].setColour (juce::Label::textColourId, StageComponent::groupColour (g));
        levelLabel[g].setFont (juce::FontOptions (11.0f, juce::Font::bold));
        addAndMakeVisible (levelLabel[g]);
    }
}

ChoirStageEditor::~ChoirStageEditor()
{
    for (auto* k : { &kVoices, &kSpread, &kVibrato, &kRev, &kSize, &kMix, &kOut }) k->slider.setLookAndFeel (nullptr);
    for (auto& s : levelSlider) s.setLookAndFeel (nullptr);
    leadBtn.setLookAndFeel (nullptr);
    choirBtn.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void ChoirStageEditor::applyLayout (int i)
{
    if (i < 0 || i >= kNumLayouts) return;
    for (int g = 0; g < choir::kGroups; ++g)
    {
        const std::pair<juce::String, float> v[2] = { { ids::gx (g), kLayouts[i].x[g] }, { ids::gy (g), kLayouts[i].y[g] } };
        for (auto& [id, val] : v)
        {
            auto* p = proc.apvts.getParameter (id);
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (val));
            p->endChangeGesture();
        }
    }
}

void ChoirStageEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBg);
    g.setColour (juce::Colour (0xff1a140d));
    g.fillRect (getLocalBounds().withTrimmedTop (stage.getBottom()));
}

void ChoirStageEditor::resized()
{
    auto r = getLocalBounds();
    stage.setBounds (r.removeFromTop (400));

    auto row1 = r.removeFromTop (44).reduced (24, 8);
    layoutLabel.setBounds (row1.removeFromLeft (92));
    layoutBox.setBounds (row1.removeFromLeft (230));
    row1.removeFromLeft (30);
    harmonyLabel.setBounds (row1.removeFromLeft (70));
    harmonyBox.setBounds (row1.removeFromLeft (180));
    row1.removeFromLeft (24);
    leadBtn.setBounds (row1.removeFromLeft (92));
    row1.removeFromLeft (8);
    choirBtn.setBounds (row1.removeFromLeft (100));

    auto row2 = r.removeFromTop (104).reduced (24, 0);
    const int kw = row2.getWidth() / 7;
    Knob* ks[] = { &kVoices, &kSpread, &kVibrato, &kRev, &kSize, &kMix, &kOut };
    for (auto* k : ks)
    {
        auto cell = row2.removeFromLeft (kw);
        k->label.setBounds (cell.removeFromTop (16));
        k->slider.setBounds (cell);
    }

    auto row3 = r.reduced (24, 4);
    const int half = row3.getWidth() / 2;
    for (int g = 0; g < choir::kGroups; ++g)
    {
        const int col = g % 2, rw = g / 2;
        auto cell = juce::Rectangle<int> (row3.getX() + col * half, row3.getY() + rw * 26, half - 20, 24);
        levelLabel[g].setBounds (cell.removeFromLeft (84));
        levelSlider[g].setBounds (cell);
    }
}
