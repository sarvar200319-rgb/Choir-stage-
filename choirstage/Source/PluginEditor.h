#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

// Сцена: четыре группы хора, которые можно двигать мышью / пальцем.
//   влево-вправо  -> панорама
//   вперёд-назад  -> дальность (громкость, "воздух", предзадержка, доля реверберации)
//   колесо мыши   -> громкость группы;  двойной клик -> вернуть группу на место
class StageComponent : public juce::Component, private juce::Timer
{
public:
    explicit StageComponent (ChoirStageProcessor&);
    ~StageComponent() override { stopTimer(); }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    static juce::Colour groupColour (int g);

private:
    struct Geo { juce::Point<float> base; float scale; juce::Rectangle<float> hit; };
    Geo geometry (int g) const;
    int hitTest (juce::Point<float> p) const;
    void setPosition (int g, float x, float y);
    void timerCallback() override { repaint(); }
    void drawFigure (juce::Graphics&, float cx, float baseY, float w, float h, juce::Colour, float alpha) const;

    ChoirStageProcessor& proc;
    juce::Rectangle<float> floorRect() const;
    int dragging = -1, hover = -1;
    juce::Rectangle<float> leadRect() const;
    void toggleLead();
};

class ChoirLookAndFeel : public juce::LookAndFeel_V4
{
public:
    ChoirLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
};

class ChoirStageEditor : public juce::AudioProcessorEditor
{
public:
    explicit ChoirStageEditor (ChoirStageProcessor&);
    ~ChoirStageEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };
    void addKnob (Knob&, const juce::String& text, const juce::String& paramId);
    void applyLayout (int index);

    ChoirStageProcessor& proc;
    ChoirLookAndFeel laf;
    StageComponent stage;
    Knob kVoices, kSpread, kVibrato, kRev, kSize, kMix, kOut;

    juce::ToggleButton leadBtn { "LEAD" }, choirBtn { "CHOIR" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> leadAtt, choirAtt;
    juce::ComboBox harmonyBox, layoutBox;
    juce::Label harmonyLabel, layoutLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> harmonyAtt;

    juce::Slider levelSlider[choir::kGroups];
    juce::Label levelLabel[choir::kGroups];
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> levelAtt[choir::kGroups];

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChoirStageEditor)
};
