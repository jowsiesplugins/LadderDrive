#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

// LadderDrive v1.0 panel: the Figma "FullUI" V1.1 (3210 x 1848 design units) drawn scaled, 1000 x 576 px by default (resizable,
// fixed aspect). Sliders: drag or click the track, double-click resets, hover shows the value; arrow keys when focused.
class PanelLookAndFeel : public juce::LookAndFeel_V4
{
public:
    PanelLookAndFeel();
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float sliderPos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    int getSliderThumbRadius (juce::Slider&) override;
    float scale = 800.0f / 3210.0f;   // px per design unit
    juce::Image knob;
};

// Slider with the usual DAW gestures: Option-click or double-click = default, Cmd or Shift held = fine (10x) for drag and wheel,
// right-click (or Ctrl-click) = menu. Fine drags are incremental, so pressing or releasing the key mid-drag never jumps.
class FineSlider : public juce::Slider
{
public:
    FineSlider();
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    std::function<void()> onRightClick;
private:
    static bool fine (const juce::ModifierKeys& m) { return m.isCommandDown() || m.isShiftDown(); }
    float vx = 0, lastX = 0;
};

class PadButton : public juce::Button   // the square pad, lit yellow or blue when on
{
public:
    PadButton (const juce::String& name, bool blue);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    bool hitTest (int x, int y) override;
    void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu() && onRightClick) onRightClick(); else juce::Button::mouseDown (e); }
    std::function<void()> onRightClick;   // host menu (automation etc.)
    static constexpr float glowMargin = 110.0f;   // design units of room around the pad for the LED glow
    float scale = 1000.0f / 3210.0f;
private:
    juce::Image off, on; bool blue;
};

// v1.0: the About and Support LadderDrive buttons, top right (Figma "Buttons", website colours). Drawn in design units like the panel;
// the component has room around the button for the hover glow and the keyboard focus ring.
class HeaderButton : public juce::Button
{
public:
    HeaderButton (const juce::String& name, const juce::String& text, bool support, juce::Typeface::Ptr face);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    bool hitTest (int x, int y) override;
    float designWidth() const;   // width of the button itself, in design units
    static constexpr float margin = 20.0f, height = 89.0f;
    float scale = 1000.0f / 3210.0f;
private:
    juce::String text; bool support; juce::Typeface::Ptr face; juce::Path heart;
    juce::Font font() const;
};

// A text link (underlined, website colours) for the About window
class TextLink : public juce::Button
{
public:
    TextLink (const juce::String& text, const juce::String& url, juce::Typeface::Ptr face);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    void clicked() override;
    float designWidth() const;
    static constexpr float pad = 20.0f, lineH = 58.0f;   // room around the text for the focus ring; line height
    float scale = 1000.0f / 3210.0f;
    juce::URL url;
    std::function<void()> onOpened;
private:
    juce::Typeface::Ptr face;
};

// The About window: a card over the dimmed panel. Esc, the X or a click outside the card closes it.
class AboutPanel : public juce::Component
{
public:
    AboutPanel (juce::Typeface::Ptr bold, juce::Typeface::Ptr extraBold, juce::Typeface::Ptr text);
    void open (bool fromKeyboard);
    void close();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    std::function<void (bool fromKeyboard)> onClosed;
private:
    struct Line { juce::String text; float y, size; juce::Colour colour; };
    juce::Rectangle<float> card() const;   // design units
    void layout();
    std::vector<juce::String> wrap (const juce::String&, const juce::Font&, float width) const;
    class CloseButton : public juce::Button
    {
    public:
        CloseButton() : juce::Button ("Close") {}
        void paintButton (juce::Graphics&, bool highlighted, bool down) override;
        static constexpr float size = 80.0f, margin = 20.0f;
        float scale = 1000.0f / 3210.0f;
    };
    juce::Typeface::Ptr extraBold, textFace;
    CloseButton closeButton;
    TextLink website, github, support;
    std::vector<Line> lines; float cardH = 0, linksY = 0, sepW = 0;
    bool keyboard = false;
};

class LadderDriveEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit LadderDriveEditor (LadderDriveProcessor&);
    ~LadderDriveEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct HSlider
    {
        juce::String id; float x, y;   // track left, track bottom line (design units)
        FineSlider slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };
    struct Pad
    {
        std::unique_ptr<PadButton> button; float x, y;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
    };
    class Bubble : public juce::Component
    {
    public:
        void paint (juce::Graphics&) override;
        juce::String text; juce::Font font { juce::FontOptions() };
    };

    void timerCallback() override;
    void addSlider (const juce::String& id, float x, float y);
    Pad& addPad (const juce::String& name, float x, float y, bool blue, const juce::String& paramId = {});
    void setParam (const juce::String& id, float plainValue);
    void showParamMenu (const juce::String& id, juce::Component& target, HSlider* slider);   // right-click: default, type a value, host items
    void typeValue (HSlider&);
    juce::TextEditor valueEditor; HSlider* editing = nullptr;
    void showBubble (HSlider&);
    void label (juce::Graphics&, const juce::String&, float x, float yc, bool plain = false) const;
    float centreSpan = 0.0f;   // > 0: centre the next label over [x, x + centreSpan]

    LadderDriveProcessor& processor;
    PanelLookAndFeel lnf;
    juce::Image track, dot, wedge, gClean, gDist, lp, hp, wSine, wTri, wRand, wSq, plate, wear;
    juce::Typeface::Ptr bold, extraBold, numbers;
    std::vector<std::unique_ptr<HSlider>> sliders;
    std::vector<std::unique_ptr<Pad>> pads;
    PadButton* onPad = nullptr; PadButton* wavePads[4] {};
    Bubble bubble; HSlider* bubbleFor = nullptr; bool dragging = false;
    bool lastSync = false;
    juce::ComponentBoundsConstrainer constrainer;
    std::unique_ptr<HeaderButton> aboutButton, supportButton;
    std::unique_ptr<AboutPanel> about;

    struct HoverListener : public juce::MouseListener
    {
        LadderDriveEditor& ed; HSlider& s;
        HoverListener (LadderDriveEditor& e, HSlider& sl) : ed (e), s (sl) {}
        void mouseEnter (const juce::MouseEvent&) override { ed.showBubble (s); }
        void mouseExit (const juce::MouseEvent&) override { if (! ed.dragging) { ed.bubble.setVisible (false); ed.bubbleFor = nullptr; } }
        void mouseDown (const juce::MouseEvent&) override { ed.dragging = true; ed.showBubble (s); }
        void mouseUp (const juce::MouseEvent& e) override { ed.dragging = false; if (! s.slider.getLocalBounds().contains (e.getPosition())) { ed.bubble.setVisible (false); ed.bubbleFor = nullptr; } }
    };
    std::vector<std::unique_ptr<HoverListener>> hovers;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LadderDriveEditor)
};
