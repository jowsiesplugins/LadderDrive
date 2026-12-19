#include "PluginEditor.h"
#include "BinaryData.h"

namespace
{
juce::Image img (const char* data, int size) { return juce::ImageCache::getFromMemory (data, size); }
const juce::Colour cream (0xffececd6), numInk (0xfffffff7);
constexpr float designW = 3210.0f, designH = 1848.0f;   // 1772 + 76 for the taller EQ / LFO row (FullUI V1.1 spacing)
constexpr float gap = 8.0f;
constexpr float sh = 54.8f, sa = 74.0f;
// v0.6.5: BRIGHT moved under TONE (same row as PEAK); the old BRIGHT row under PEAK is gone   // was: BRIGHT under PEAK: gap PEAK -> BRIGHT = gap BRIGHT -> EQ box border (46.2 units each)   // sh: PEAK / TEMPO SYNC labels level with TONE AMOUNT (1472 + sa = 1491.2 + sh)   // FullUI V1.1: 64 units wedge -> PEAK, TEMPO SYNC level with PEAK, FILTER/TONE AMOUNT gap doubled
// row 2 (EQ, LFO) moved down r2 units so GAIN STAGING has room under the Gain icons for MORE DRIVE: every design y >= 1000 shifts
constexpr float r2 = 30.0f;
inline float Y (float y) { return y >= 1000.0f ? y + r2 : y; }   // extra room: wedge -> PEAK/BRIGHT and FREQ scale -> TEMPO SYNC (sh); FILTER AMOUNT -> TONE AMOUNT (sa)   // extra room under the slider knobs for dots, numbers and wedges (Figma 16 units, now 24)
constexpr float labelSize = 48.0f, plainSize = 46.0f, tracking = 0.16f, titleSize = 84.0f, numberSize = 44.0f;   // bigger than the Figma's 36 / 72 / 24 for 800 px
using R = juce::Rectangle<float>;
}

// ---------------------------------------------------------------- slider gestures
FineSlider::FineSlider()
{
    setVelocityModeParameters (1.0, 1, 0.0, false);   // no velocity-mode swap: Cmd means fine here
}

void FineSlider::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { if (onRightClick) onRightClick(); return; }
    lastX = e.position.x;
    if (fine (e.mods) && ! e.mods.isAltDown())   // fine: start from where the knob is, don't jump to the mouse
    {
        vx = (float) getPositionOfValue (getValue());
        juce::Slider::mouseDown (e.withNewPosition (juce::Point<float> (vx, e.position.y)));
    }
    else { vx = e.position.x; juce::Slider::mouseDown (e); }
}

void FineSlider::mouseDrag (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    vx += (e.position.x - lastX) * (fine (e.mods) ? 0.1f : 1.0f); lastX = e.position.x;
    const float lo = (float) getPositionOfValue (getMinimum()), hi = (float) getPositionOfValue (getMaximum());
    vx = juce::jlimit (juce::jmin (lo, hi), juce::jmax (lo, hi), vx);
    juce::Slider::mouseDrag (e.withNewPosition (juce::Point<float> (vx, e.position.y)));
}

void FineSlider::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    auto d = w;
    if (fine (e.mods)) { d.deltaX *= 0.1f; d.deltaY *= 0.1f; }
    juce::Slider::mouseWheelMove (e, d);
}

// ---------------------------------------------------------------- look and feel
PanelLookAndFeel::PanelLookAndFeel() { knob = img (BinaryData::slider_png, BinaryData::slider_pngSize); }

int PanelLookAndFeel::getSliderThumbRadius (juce::Slider&) { return juce::roundToInt (30.0f * scale); }   // knob centre travels 30 .. 429 units

void PanelLookAndFeel::drawLinearSlider (juce::Graphics& g, int, int, int, int, float sliderPos, float, float,
                                         juce::Slider::SliderStyle, juce::Slider& s)
{
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    const float k = 68.0f * scale;   // 60-unit knob + its shadow
    g.drawImage (knob, R (sliderPos - 30.0f * scale, 5.0f * scale, k, k));
    if (s.hasKeyboardFocus (true))
    {
        g.setColour (juce::Colour (0xff6fa8ff));
        g.drawRoundedRectangle (s.getLocalBounds().toFloat().reduced (1.0f), 5.0f, 1.5f);
    }
}

bool PadButton::hitTest (int x, int y)   // only the pad itself is clickable, not its glow
{
    return R (glowMargin * scale, glowMargin * scale, 80.0f * scale, 80.0f * scale).contains ((float) x, (float) y);
}

PadButton::PadButton (const juce::String& name, bool b) : juce::Button (name), blue (b)
{
    off = img (BinaryData::btn_off_png, BinaryData::btn_off_pngSize);
    on = blue ? img (BinaryData::btn_b_png, BinaryData::btn_b_pngSize) : img (BinaryData::btn_y_png, BinaryData::btn_y_pngSize);
}

void PadButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    // the component is the 80-unit pad plus room for the LED glow (glowMargin units each side)
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    const float p = glowMargin * scale, u = 80.0f * scale;
    if (! isEnabled()) g.setOpacity (0.35f);
    if (getToggleState())
    {   // LED glow: two coloured shadows, a tight hot core and a wide soft spill (same as the Lab's CSS)
        const juce::Colour core = blue ? juce::Colour::fromFloatRGBA (0.31f, 0.63f, 1.0f, 0.95f) : juce::Colour::fromFloatRGBA (1.0f, 0.91f, 0.16f, 0.95f);
        const juce::Colour wide = blue ? juce::Colour::fromFloatRGBA (0.16f, 0.47f, 1.0f, 0.6f) : juce::Colour::fromFloatRGBA (1.0f, 0.82f, 0.0f, 0.55f);
        auto glow = [&] (juce::Colour c, float spread, float blur)
        {
            juce::Path path; path.addRoundedRectangle (R (p, p, u, u).reduced (3.0f * scale).expanded (spread * scale), (12.0f + spread) * scale);
            juce::DropShadow (c, juce::jmax (1, juce::roundToInt (blur * 0.8f * scale)), {}).drawForPath (g, path);
        };
        glow (wide, 22.0f, 80.0f); glow (core, 5.0f, 22.0f);
        if (blue) g.drawImage (on, R (p - 11.0f * scale, p - 11.0f * scale, 110.0f * scale, 110.0f * scale));
        else      g.drawImage (on, R (p - 9.33f * scale, p - 9.33f * scale, 106.67f * scale, 106.67f * scale));
    }
    else g.drawImage (off, R (p, p + (down ? 2.0f * scale : 0.0f), u, u));
    if (highlighted && ! getToggleState()) { g.setColour (juce::Colours::white.withAlpha (0.06f)); g.fillRoundedRectangle (R (p, p, u, u), 8.0f * scale); }
    if (hasKeyboardFocus (true)) { g.setColour (juce::Colour (0xff6fa8ff)); g.drawRoundedRectangle (R (p - 3, p - 3, u + 6, u + 6), 4.0f, 1.5f); }
}

void LadderDriveEditor::Bubble::paint (juce::Graphics& g)
{
    g.setColour (cream); g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
    g.setColour (juce::Colour (0xff222222)); g.setFont (font);
    g.drawText (text, getLocalBounds(), juce::Justification::centred, false);
}

// ---------------------------------------------------------------- v1.0: About + Support LadderDrive
namespace
{
const juce::Colour ink (0xff2c2c2c), hoverCol (0xffededa9), pressedCol (0xffdcdc8c), focusCol (0xfff6ff00), greyText (0xffa9a79a);
const char* const websiteUrl = "https://jowsiesplugins.github.io/ladderdrive/";
const char* const githubUrl  = "https://github.com/jowsiesplugins/LadderDrive";
const char* const supportUrl = "https://jowsiesplugins.github.io/ladderdrive/#support";
// lucide "heart" (ISC licence), 24 x 24 view box, numbers spaced out for JUCE's SVG path parser
const char* const heartSvg = "M2 9.5 a5.5 5.5 0 0 1 9.591 -3.676 a0.56 0.56 0 0 0 0.818 0 A5.49 5.49 0 0 1 22 9.5 c0 2.29 -1.5 4 -3 5.5 "
                             "l-5.492 5.313 a2 2 0 0 1 -3 0.019 L5 15 c-1.5 -1.5 -3 -3.2 -3 -5.5 Z";

// keyboard focus ring like the website: a 3-unit gap in the panel colour, then 3 units of #F6FF00 (never thinner than 1.5 px)
void focusRing (juce::Graphics& g, R r, float radius, float scale)
{
    const float t = juce::jmax (3.0f, 1.5f / scale);
    g.setColour (ink);      g.drawRoundedRectangle (r.expanded (t * 0.5f), radius + t * 0.5f, t);
    g.setColour (focusCol); g.drawRoundedRectangle (r.expanded (t * 1.5f), radius + t * 1.5f, t);
}
}

HeaderButton::HeaderButton (const juce::String& name, const juce::String& t, bool s, juce::Typeface::Ptr f)
    : juce::Button (name), text (t), support (s), face (f)
{
    heart = juce::Drawable::parseSVGPath (heartSvg);
    setTitle (name); setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setWantsKeyboardFocus (true); setMouseClickGrabsKeyboardFocus (false);   // the focus ring is for the keyboard only
}

juce::Font HeaderButton::font() const { return juce::Font (juce::FontOptions (face).withPointHeight (36.0f)); }

float HeaderButton::designWidth() const
{
    const float w = juce::GlyphArrangement::getStringWidth (font(), text);
    return support ? 16.0f + 36.0f + 10.0f + w + 10.0f + 36.0f + 16.0f : 8.0f + 16.0f + w + 16.0f + 8.0f;
}

bool HeaderButton::hitTest (int x, int y)
{
    return R (margin * scale, margin * scale, designWidth() * scale, height * scale).contains ((float) x, (float) y);
}

void HeaderButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    g.addTransform (juce::AffineTransform::scale (scale));
    const float w = designWidth();
    const R r (margin, margin, w, height);
    const juce::Colour c = down ? pressedCol : highlighted ? hoverCol : cream;
    if (highlighted && ! down)   // hover glow: 0 4 4 rgba(246, 255, 0, .25)
    {
        juce::Path p; p.addRoundedRectangle (r.translated (0.0f, 4.0f), 32.0f);
        juce::DropShadow (focusCol.withAlpha (0.25f), 4, {}).drawForPath (g, p);
    }
    g.setFont (font());
    if (support)
    {
        g.setColour (c); g.fillRoundedRectangle (r, 32.0f);
        g.setColour (ink);
        const float tw = w - 2.0f * (16.0f + 36.0f + 10.0f), hy = margin + (height - 36.0f) / 2.0f;
        for (float hx : { margin + 16.0f, margin + w - 16.0f - 36.0f })
        {
            const auto tr = juce::AffineTransform::scale (1.5f).translated (hx, hy);
            g.fillPath (heart, tr);
            g.strokePath (heart, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), tr);
        }
        g.drawText (text, R (margin + 16.0f + 36.0f + 10.0f, margin, tw + 2.0f, height), juce::Justification::centredLeft, false);
    }
    else
    {
        g.setColour (ink); g.fillRoundedRectangle (r, 32.0f);
        g.setColour (c);   g.drawRoundedRectangle (r.reduced (4.0f), 28.0f, 8.0f);
        g.drawText (text, r, juce::Justification::centred, false);
    }
    if (hasKeyboardFocus (false)) focusRing (g, r, 32.0f, scale);
}

TextLink::TextLink (const juce::String& t, const juce::String& u, juce::Typeface::Ptr f) : juce::Button (t), url (u), face (f)
{
    setTitle (t); setTooltip (u); setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setWantsKeyboardFocus (true); setMouseClickGrabsKeyboardFocus (false);
}

float TextLink::designWidth() const
{
    return juce::GlyphArrangement::getStringWidth (juce::Font (juce::FontOptions (face).withPointHeight (40.0f)), getButtonText());
}

void TextLink::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    g.addTransform (juce::AffineTransform::scale (scale));
    const juce::Font f (juce::FontOptions (face).withPointHeight (40.0f));
    const float w = designWidth(), base = pad + (lineH - f.getHeight()) / 2.0f + f.getAscent();
    g.setColour (highlighted ? hoverCol : cream); g.setFont (f);
    g.drawSingleLineText (getButtonText(), juce::roundToInt (pad), juce::roundToInt (base));
    g.fillRect (R (pad, base + 6.0f, w, 4.0f));   // underline
    if (hasKeyboardFocus (false)) focusRing (g, R (pad - 6.0f, pad, w + 12.0f, lineH + 4.0f), 8.0f, scale);
}

void TextLink::clicked()
{
    url.launchInDefaultBrowser();
    if (onOpened) onOpened();
}

void AboutPanel::CloseButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    g.addTransform (juce::AffineTransform::scale (scale));
    const R r (margin, margin, size, size);
    g.setColour (down ? pressedCol : highlighted ? hoverCol : cream);
    const auto x = r.reduced (24.0f);
    juce::Path p; p.startNewSubPath (x.getTopLeft()); p.lineTo (x.getBottomRight()); p.startNewSubPath (x.getTopRight()); p.lineTo (x.getBottomLeft());
    g.strokePath (p, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (hasKeyboardFocus (false)) focusRing (g, r, 16.0f, scale);
}

AboutPanel::AboutPanel (juce::Typeface::Ptr, juce::Typeface::Ptr xb, juce::Typeface::Ptr t)
    : extraBold (xb), textFace (t),
      website ("Website", websiteUrl, t), github ("Source code on GitHub", githubUrl, t), support ("Support LadderDrive", supportUrl, t)
{
    setTitle ("About LadderDrive"); setWantsKeyboardFocus (true);
    setFocusContainerType (juce::Component::FocusContainerType::keyboardFocusContainer);   // Tab stays inside the window
    closeButton.setTitle ("Close"); closeButton.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    closeButton.setWantsKeyboardFocus (true); closeButton.setMouseClickGrabsKeyboardFocus (false);
    closeButton.onClick = [this] { close(); };
    int n = 1;
    for (juce::Component* c : { (juce::Component*) &closeButton, (juce::Component*) &website, (juce::Component*) &github, (juce::Component*) &support })
    { addAndMakeVisible (c); c->setExplicitFocusOrder (n++); }
    for (auto* l : { &website, &github, &support }) l->onOpened = [this] { close(); };
    layout();
}

std::vector<juce::String> AboutPanel::wrap (const juce::String& text, const juce::Font& f, float width) const
{
    std::vector<juce::String> out; juce::String line;
    for (auto& word : juce::StringArray::fromTokens (text, " ", {}))
    {
        const auto test = line.isEmpty() ? word : line + " " + word;
        if (line.isNotEmpty() && juce::GlyphArrangement::getStringWidth (f, test) > width) { out.push_back (line); line = word; }
        else line = test;
    }
    if (line.isNotEmpty()) out.push_back (line);
    return out;
}

void AboutPanel::layout()   // the approved preview: 1500-unit card, 8-unit border, padding 70 / 80 / 64
{
    lines.clear();
    const float contentW = 1500.0f - 16.0f - 160.0f;
    float y = 78.0f + 84.0f + 10.0f;   // under the title
    lines.push_back ({ juce::String ("Version ") + JucePlugin_VersionString + juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 Jowsie's Plug-ins")), y, 40.0f, greyText });
    y += 58.0f + 40.0f;
    const juce::Font body (juce::FontOptions (textFace).withPointHeight (40.0f));
    for (auto& l : wrap ("An open-source homage to the Moog MF Drive. Free to use, and free to change and share under the GNU AGPL v3.", body, contentW))
    { lines.push_back ({ l, y, 40.0f, cream }); y += 58.0f; }
    y += 26.0f;
    linksY = y; y += 58.0f + 40.0f;
    const juce::Font small (juce::FontOptions (textFace).withPointHeight (30.0f));
    for (auto& l : wrap ("Built with JUCE. Fonts: Baloo by Ek Type (SIL OFL). VST is a registered trademark of Steinberg Media Technologies GmbH. "
                         "AAX and Pro Tools are trademarks of Avid Technology, Inc. Moog and MF Drive are trademarks of Moog Music Inc. "
                         "LadderDrive is not affiliated with or endorsed by Moog Music.", small, contentW))
    { lines.push_back ({ l, y, 30.0f, greyText }); y += 43.5f; }
    cardH = y + 26.0f + 64.0f + 8.0f;
    sepW = juce::GlyphArrangement::getStringWidth (body, juce::String (juce::CharPointer_UTF8 ("\xc2\xa0 \xc2\xb7 \xc2\xa0")));
    juce::String all = "LadderDrive. "; for (auto& l : lines) all << l.text << " ";
    setDescription (all.trim());   // screen readers read the window's text
}

R AboutPanel::card() const { return R ((designW - 1500.0f) / 2.0f, (designH - cardH) / 2.0f, 1500.0f, cardH); }

void AboutPanel::resized()
{
    const float sc = (float) getWidth() / designW;
    const auto c = card();
    closeButton.scale = sc;
    const float cm = CloseButton::margin, cs = CloseButton::size;
    closeButton.setBounds (R ((c.getRight() - 8.0f - 36.0f - cs - cm) * sc, (c.getY() + 8.0f + 30.0f - cm) * sc, (cs + 2 * cm) * sc, (cs + 2 * cm) * sc).toNearestInt());
    float x = c.getX() + 88.0f;
    for (auto* l : { &website, &github, &support })
    {
        l->scale = sc;
        const float w = l->designWidth(), p = TextLink::pad;
        l->setBounds (R ((x - p) * sc, (c.getY() + linksY - p) * sc, (w + 2 * p) * sc, (TextLink::lineH + 2 * p) * sc).toNearestInt());
        x += w + sepW;
    }
}

void AboutPanel::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour::fromFloatRGBA (20 / 255.0f, 20 / 255.0f, 19 / 255.0f, 0.72f));
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / designW));
    const auto c = card();
    g.setColour (ink);   g.fillRoundedRectangle (c, 32.0f);
    g.setColour (cream); g.drawRoundedRectangle (c.reduced (4.0f), 28.0f, 8.0f);
    const float x0 = c.getX() + 88.0f;
    {   // LADDERDRIVE, letter-spaced 0.12 em
        const juce::Font f (juce::FontOptions (extraBold).withPointHeight (84.0f)); g.setFont (f);
        float x = x0;
        for (auto ch : juce::String ("LADDERDRIVE"))
        {
            const auto s = juce::String::charToString (ch);
            g.drawText (s, R (x, c.getY() + 78.0f, 200.0f, 84.0f), juce::Justification::centredLeft, false);
            x += juce::GlyphArrangement::getStringWidth (f, s) + 0.12f * 84.0f;
        }
    }
    for (auto& l : lines)
    {
        g.setColour (l.colour); g.setFont (juce::Font (juce::FontOptions (textFace).withPointHeight (l.size)));
        g.drawText (l.text, R (x0, c.getY() + l.y, 1324.0f, l.size * 1.45f), juce::Justification::centredLeft, false);
    }
    g.setColour (cream); g.setFont (juce::Font (juce::FontOptions (textFace).withPointHeight (40.0f)));   // the dots between the links
    float x = x0;
    for (auto* l : { &website, &github })
    {
        x += l->designWidth();
        g.drawText (juce::String (juce::CharPointer_UTF8 ("\xc2\xb7")), R (x, c.getY() + linksY, sepW, TextLink::lineH), juce::Justification::centred, false);
        x += sepW;
    }
}

void AboutPanel::open (bool fromKeyboard)
{
    keyboard = fromKeyboard;
    setVisible (true); toFront (false);
    if (keyboard) closeButton.grabKeyboardFocus(); else grabKeyboardFocus();
}

void AboutPanel::close()
{
    setVisible (false);
    if (onClosed) onClosed (keyboard);
}

void AboutPanel::mouseDown (const juce::MouseEvent& e)   // a click outside the card closes the window
{
    const float sc = (float) getWidth() / designW;
    if (! card().contains (e.position / sc)) close();
}

bool AboutPanel::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { close(); return true; }
    return false;
}

// ---------------------------------------------------------------- editor
LadderDriveEditor::LadderDriveEditor (LadderDriveProcessor& p) : AudioProcessorEditor (&p), processor (p)
{
    track = img (BinaryData::track_png, BinaryData::track_pngSize);   dot = img (BinaryData::dot_png, BinaryData::dot_pngSize);
    wedge = img (BinaryData::wedge_png, BinaryData::wedge_pngSize);   gClean = img (BinaryData::g_clean_png, BinaryData::g_clean_pngSize);
    gDist = img (BinaryData::g_dist_png, BinaryData::g_dist_pngSize); lp = img (BinaryData::lp_png, BinaryData::lp_pngSize);
    hp = img (BinaryData::hp_png, BinaryData::hp_pngSize);            wSine = img (BinaryData::w_sine_png, BinaryData::w_sine_pngSize);
    wTri = img (BinaryData::w_tri_png, BinaryData::w_tri_pngSize);    wRand = img (BinaryData::w_rand_png, BinaryData::w_rand_pngSize);
    wSq = img (BinaryData::w_sq_png, BinaryData::w_sq_pngSize);
    plate = img (BinaryData::plate_jpg, BinaryData::plate_jpgSize); wear = img (BinaryData::wear_png, BinaryData::wear_pngSize);
    bold = juce::Typeface::createSystemTypefaceFor (BinaryData::BalooBhai2Bold_ttf, BinaryData::BalooBhai2Bold_ttfSize);
    extraBold = juce::Typeface::createSystemTypefaceFor (BinaryData::BalooBhai2ExtraBold_ttf, BinaryData::BalooBhai2ExtraBold_ttfSize);
    numbers = juce::Typeface::createSystemTypefaceFor (BinaryData::Baloo2Bold_ttf, BinaryData::Baloo2Bold_ttfSize);

    // v1.0: About + Support LadderDrive, top right (tops level with the title's capitals)
    aboutButton = std::make_unique<HeaderButton> ("About LadderDrive", "About", false, bold);
    supportButton = std::make_unique<HeaderButton> ("Support LadderDrive (opens the website)", "Support LadderDrive", true, bold);
    addAndMakeVisible (*aboutButton); addAndMakeVisible (*supportButton);
    supportButton->onClick = [] { juce::URL (supportUrl).launchInDefaultBrowser(); };
    about = std::make_unique<AboutPanel> (bold, extraBold, numbers);
    aboutButton->onClick = [this] { about->open (aboutButton->hasKeyboardFocus (false)); };
    about->onClosed = [this] (bool fromKeyboard) { if (fromKeyboard) aboutButton->grabKeyboardFocus(); };

    // sliders: track left x, track bottom line y (same numbers as the Lab)
    addSlider ("trim", 762.0f, 714.6f);  addSlider ("outdb", 1691.5f, 714.6f); addSlider ("gain", 2621.0f, 715.2f);   // v0.6.5: Input Type gone, spread evenly
    addSlider ("tone", 132.0f, 1350.6f);  addSlider ("filter", 877.0f, 1351.2f);
    addSlider ("lfo_rate", 1551.0f, 1351.2f); addSlider ("lfo_filter", 2623.0f, 1351.2f); addSlider ("lfo_tone", 2623.0f, 1572.8f + sa);

    onPad = addPad ("Plug-in active", 478.0f, 683.2f, false).button.get(); onPad->setToggleable (true);
    onPad->onClick = [this] { setParam ("bypass", onPad->getToggleState() ? 1.0f : 0.0f); };   // toggles: active <-> bypassed
    addPad ("More drive", 3000.0f, 855.2f, false, "drive");
    addPad ("Peak", 1272.0f, 1451.2f + sh, false, "peak");
    addPad ("Bright", 527.0f, 1451.2f + sh, false, "bright");   // v0.6.5: under TONE, level with PEAK (tone track end - 64, like PEAK under the filter)
    addPad ("LFO tempo sync", 1951.0f, 1451.2f + sh, true, "lfo_sync");   // level with PEAK
    const char* waves[] = { "LFO wave: sine", "LFO wave: triangle", "LFO wave: random", "LFO wave: square" };
    const float wx[] = { 2235.0f, 2331.0f, 2235.0f, 2331.0f }, wy[] = { 1310.6f, 1310.6f, 1406.6f, 1406.6f };
    for (int i = 0; i < 4; ++i)
    {
        wavePads[i] = addPad (waves[i], wx[i], wy[i], true).button.get(); wavePads[i]->setToggleable (true); wavePads[i]->setRadioGroupId (2);
        wavePads[i]->onClick = [this, i] { setParam ("lfo_wave", (float) i); };
    }

    // screen readers can flip a toggle directly (no click): follow such state changes to the parameters too
    auto rawv = [this] (const char* id) { return processor.state.getRawParameterValue (id)->load(); };
    onPad->onStateChange = [this, rawv] { const bool on = onPad->getToggleState(); if (on != (rawv ("bypass") < 0.5f)) setParam ("bypass", on ? 0.0f : 1.0f); };
    for (int i = 0; i < 4; ++i)
        wavePads[i]->onStateChange = [this, rawv, i] { if (wavePads[i]->getToggleState() && (int) std::lround (rawv ("lfo_wave")) != i) setParam ("lfo_wave", (float) i); };

    onPad->onRightClick = [this] { showParamMenu ("bypass", *onPad, nullptr); };
    for (int i = 0; i < 4; ++i) wavePads[i]->onRightClick = [this, i] { showParamMenu ("lfo_wave", *wavePads[i], nullptr); };

    // typed values (right-click > Type a value): a small field over the slider, Return sets, Escape cancels
    addChildComponent (valueEditor);
    valueEditor.setJustification (juce::Justification::centred);
    valueEditor.setColour (juce::TextEditor::backgroundColourId, cream); valueEditor.setColour (juce::TextEditor::textColourId, juce::Colour (0xff222222));
    valueEditor.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack); valueEditor.setColour (juce::TextEditor::focusedOutlineColourId, juce::Colour (0xff6fa8ff));
    valueEditor.onReturnKey = [this]
    {
        if (editing != nullptr)
            if (auto* prm = processor.state.getParameter (editing->id))
            {
                const float v = prm->getValueForText (valueEditor.getText());
                prm->beginChangeGesture(); prm->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, v)); prm->endChangeGesture();
            }
        valueEditor.setVisible (false); editing = nullptr;
    };
    valueEditor.onEscapeKey = [this] { valueEditor.setVisible (false); editing = nullptr; };
    valueEditor.onFocusLost = [this] { valueEditor.setVisible (false); editing = nullptr; };

    addChildComponent (bubble); bubble.setInterceptsMouseClicks (false, false); bubble.setAlwaysOnTop (true);
    addChildComponent (*about); about->setAlwaysOnTop (true);   // over everything, the value bubble included

    constrainer.setFixedAspectRatio (designW / designH);
    constrainer.setSizeLimits (800, juce::roundToInt (800 * designH / designW), 1600, juce::roundToInt (1600 * designH / designW));   // labels never below 12 px

    // keyboard (Tab) order follows the panel: section by section, left to right, top to bottom
    {
        auto sl = [this] (const char* id) -> juce::Component* { for (auto& s : sliders) if (s->id == id) return &s->slider; return nullptr; };
        auto pad = [this] (const char* name) -> juce::Component* { for (auto& p : pads) if (p->button->getName() == name) return p->button.get(); return nullptr; };
        juce::Component* order[] = { aboutButton.get(), supportButton.get(), onPad, sl ("trim"), sl ("outdb"), sl ("gain"), pad ("More drive"), sl ("tone"), pad ("Bright"), sl ("filter"),
                                     pad ("Peak"), sl ("lfo_rate"), pad ("LFO tempo sync"), wavePads[0], wavePads[1], wavePads[2], wavePads[3],
                                     sl ("lfo_filter"), sl ("lfo_tone") };
        int n = 1; for (auto* c : order) if (c != nullptr) { c->setExplicitFocusOrder (n++); c->setWantsKeyboardFocus (true); }
    }
    setConstrainer (&constrainer);
    setResizable (true, true);
    const int w0 = juce::jlimit (800, 1600, (int) processor.state.state.getProperty ("uiWidth", 1000));   // the window size is saved with the session
    setSize (w0, juce::roundToInt ((float) w0 * designH / designW));   // default 1000 x 576 (labels about 15 px); resizable 800 ... 1600
    timerCallback(); startTimerHz (30);
}

LadderDriveEditor::~LadderDriveEditor()
{
    stopTimer();
    for (auto& s : sliders) s->slider.setLookAndFeel (nullptr);
}

void LadderDriveEditor::addSlider (const juce::String& id, float x, float y)
{
    auto s = std::make_unique<HSlider>(); s->id = id; s->x = x; s->y = y;
    auto& sl = s->slider;
    sl.setSliderStyle (juce::Slider::LinearHorizontal); sl.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    sl.setLookAndFeel (&lnf); sl.setVelocityBasedMode (false); sl.setSliderSnapsToMousePosition (true);
    sl.setMouseDragSensitivity (400); sl.setWantsKeyboardFocus (true);
    if (auto* prm = processor.state.getParameter (id)) sl.setTitle (prm->getName (64));
    s->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.state, id, sl);
    if (auto* prm = processor.state.getParameter (id)) sl.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()), juce::ModifierKeys::altModifier);   // double-click or Option-click
    sl.onValueChange = [this, raw = s.get()] { if (bubbleFor == raw) showBubble (*raw); };
    sl.onRightClick = [this, raw = s.get()] { showParamMenu (raw->id, raw->slider, raw); };
    addAndMakeVisible (sl);
    hovers.push_back (std::make_unique<HoverListener> (*this, *s)); sl.addMouseListener (hovers.back().get(), false);
    sliders.push_back (std::move (s));
}

LadderDriveEditor::Pad& LadderDriveEditor::addPad (const juce::String& name, float x, float y, bool blue, const juce::String& paramId)
{
    auto p = std::make_unique<Pad>(); p->x = x; p->y = y;
    p->button = std::make_unique<PadButton> (name, blue); p->button->setTitle (name);
    if (paramId.isNotEmpty())
    {
        p->button->setClickingTogglesState (true);
        p->attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.state, paramId, *p->button);
        p->button->onRightClick = [this, paramId, b = p->button.get()] { showParamMenu (paramId, *b, nullptr); };
    }
    addAndMakeVisible (*p->button);
    pads.push_back (std::move (p));
    return *pads.back();
}

void LadderDriveEditor::setParam (const juce::String& id, float plainValue)
{
    if (auto* prm = processor.state.getParameter (id))
    {
        prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 (plainValue)); prm->endChangeGesture();
    }
    timerCallback();
}

void LadderDriveEditor::timerCallback()
{   // buttons that are not a plain on/off parameter, and the LFO scale labels (Hz or bar divisions)
    auto val = [this] (const char* id) { return processor.state.getRawParameterValue (id)->load(); };
    onPad->setToggleState (val ("bypass") < 0.5f, juce::dontSendNotification);
    const int w = juce::jlimit (0, 3, (int) std::lround (val ("lfo_wave")));
    for (int i = 0; i < 4; ++i) wavePads[i]->setToggleState (i == w, juce::dontSendNotification);
    const bool sync = val ("lfo_sync") > 0.5f;
    if (sync != lastSync) { lastSync = sync; repaint(); if (bubbleFor != nullptr) showBubble (*bubbleFor); }
}

void LadderDriveEditor::showBubble (HSlider& s)
{
    bubbleFor = &s;
    auto* prm = processor.state.getParameter (s.id); if (prm == nullptr) return;
    juce::String t = prm->getCurrentValueAsText();
    if (s.id == "lfo_rate" && processor.state.getRawParameterValue ("lfo_sync")->load() > 0.5f)
    {   // synced: the division and what it means at the host tempo
        const double bpm = processor.hostBpm.load(), hz = ldm::lfoHz (s.slider.getValue(), true, bpm);
        t << "  (" << juce::String (hz < 10 ? hz : std::round (hz), hz < 10 ? 2 : 0) << " Hz at " << juce::String (bpm, 0) << " BPM)";
    }
    if (s.id == "outdb" && std::abs (s.slider.getValue()) < 0.05) t << " (unity)";
    const float sc = (float) getWidth() / designW;
    bubble.font = juce::Font (juce::FontOptions (numbers).withPointHeight (50.0f * sc));
    bubble.text = t;
    const float tw = juce::GlyphArrangement::getStringWidth (bubble.font, t) + 40.0f * sc, th = 74.0f * sc;
    const float cx = (s.x + 30.0f + (float) s.slider.valueToProportionOfLength (s.slider.getValue()) * 399.0f) * sc;
    bubble.setBounds (R (cx - tw / 2, (Y (s.y) - 70.0f) * sc - th, tw, th).toNearestInt().constrainedWithin (getLocalBounds()));
    bubble.setVisible (true); bubble.repaint();
}

void LadderDriveEditor::resized()
{
    const float sc = (float) getWidth() / designW;
    processor.state.state.setProperty ("uiWidth", getWidth(), nullptr);
    lnf.scale = sc;
    for (auto& s : sliders) s->slider.setBounds (R (s->x * sc, (Y (s->y) - 45.0f) * sc, 459.0f * sc, 90.0f * sc).toNearestInt());
    for (auto& p : pads) { p->button->scale = sc; const float m = PadButton::glowMargin; p->button->setBounds (R ((p->x - m) * sc, (Y (p->y) - m) * sc, (80.0f + 2 * m) * sc, (80.0f + 2 * m) * sc).toNearestInt()); }
    {   // About + Support LadderDrive: right edge 82 units from the panel's edge, 24 units apart, tops at 146
        const float m = HeaderButton::margin, top = 146.0f;
        float x = designW - 82.0f;
        for (auto* b : { supportButton.get(), aboutButton.get() })
        {
            b->scale = sc; const float w = b->designWidth(); x -= w;
            b->setBounds (R ((x - m) * sc, (top - m) * sc, (w + 2 * m) * sc, (HeaderButton::height + 2 * m) * sc).toNearestInt());
            x -= 24.0f;
        }
    }
    about->setBounds (getLocalBounds());
    if (bubbleFor != nullptr) showBubble (*bubbleFor);
}

void LadderDriveEditor::label (juce::Graphics& g, const juce::String& text, float x, float yc, bool plain) const
{
    yc = Y (yc);   // the design spaces the letters out; drawn as letter-spacing (0.16 em) so the text can be bigger and still fit
    if (plain)
    {
        g.setFont (juce::Font (juce::FontOptions (bold).withPointHeight (plainSize)));
        g.drawText (text, R (x, yc - 29.0f, 900.0f, 58.0f), juce::Justification::centredLeft, false);
        return;
    }
    const juce::Font f (juce::FontOptions (bold).withPointHeight (labelSize));
    g.setFont (f);
    juce::String clean; for (auto w : juce::StringArray::fromTokens (text.replace ("    ", "|"), "|", {})) clean << (clean.isEmpty() ? "" : " ") << w.removeCharacters (" ");
    float cx = x;
    if (centreSpan > 0.0f) { float w = 0; for (auto c : clean) w += juce::GlyphArrangement::getStringWidth (f, juce::String::charToString (c)) + tracking * labelSize; w -= tracking * labelSize; cx = x + (centreSpan - w) / 2.0f; }   // no trailing spacing
    for (auto c : clean)
    {
        const auto ch = juce::String::charToString (c);
        g.drawText (ch, R (cx, yc - 29.0f, 200.0f, 58.0f), juce::Justification::centredLeft, false);
        cx += juce::GlyphArrangement::getStringWidth (f, ch) + tracking * labelSize;
    }
}

void LadderDriveEditor::paint (juce::Graphics& g)
{
    const float sc = (float) getWidth() / designW;
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (plate, getLocalBounds().toFloat());   // powder-coated metal plate with screws (ui_tex/make_plate.py)
    g.addTransform (juce::AffineTransform::scale (sc));
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.setColour (cream);

    // name and boxes
    g.setFont (juce::Font (juce::FontOptions (extraBold).withPointHeight (144.0f)));
    g.drawText ("L A D D E R    D R I V E", R (80.0f, 80.0f, 3000.0f, 230.0f), juce::Justification::centredLeft, false);
    struct Box { float x, y, w, h; const char* t; };
    const Box boxes[] = { { 80, 390.4f, 526, 556 + r2, "ON/OFF" }, { 686, 390.4f, 2442, 556 + r2, "GAIN STAGING" },
                          { 80, 1026.4f, 1333, 664 + 76, "EQ" }, { 1493, 1026.4f, 1637, 664 + 76, "LFO" } };
    g.setFont (juce::Font (juce::FontOptions (extraBold).withPointHeight (titleSize)));
    for (auto& b : boxes)
    {
        g.drawRoundedRectangle (R (b.x + 4, Y (b.y) + 4, b.w - 8, b.h - 8), 28.0f, 8.0f);
        g.drawText (b.t, R (b.x + 48, Y (b.y) + 48, b.w, 115.0f), juce::Justification::centredLeft, false);
    }

    // labels (letter-spaced like the design)
    label (g, "PLUG-IN ACTIVE", 128, 723.2f, true);
    label (g, "I N P U T    T R I M", 762, 614.4f); label (g, "O U T P U T", 1691.5f, 614.4f); label (g, "G A I N", 2621, 614.4f);
    label (g, "M O R E    D R I V E", 2621, 855.2f + 40.0f);   // 48 units under the Gain icons, like wedge -> PEAK
    label (g, "T O N E", 132, 1250.4f); label (g, "L A D D E R    F I L T E R", 877, 1250.4f);
    label (g, "P E A K", 877, 1491.2f + sh); label (g, "B R I G H T", 132, 1491.2f + sh);
    g.setFont (juce::Font (juce::FontOptions (bold).withPointHeight (40.0f)));   // what BRIGHT does, under its name
    g.drawText ("UP TO 10 kHz", R (132.0f, Y (1491.2f + sh + 66.0f) - 25.0f, 400.0f, 50.0f), juce::Justification::centredLeft, false);
    label (g, "F R E Q", 1541, 1250.4f); label (g, "T E M P O    S Y N C", 1541, 1491.2f + sh);
    centreSpan = 176.0f; label (g, "W A V E", 2235, 1250.4f); centreSpan = 0.0f;   // centred over the 4 pads
    label (g, "F I L T E R    A M O U N T", 2613, 1250.4f); label (g, "T O N E    A M O U N T", 2613, 1472.0f + sa);

    // tracks, scale dots and numbers
    g.setFont (juce::Font (juce::FontOptions (numbers).withPointHeight (numberSize)));
    const bool sync = processor.state.getRawParameterValue ("lfo_sync")->load() > 0.5f;
    for (auto& s : sliders)
    {
        const float sy = Y (s->y);
        g.drawImage (track, R (s->x, sy - 20.0f, 459.0f, 20.0f));
        g.setColour (juce::Colour (0xff7d7d73));   // track outline: 3:1 contrast against the panel (WCAG 1.4.11)
        g.drawRoundedRectangle (R (s->x + 1.5f, sy - 18.5f, 456.0f, 17.0f), 8.5f, 3.0f); g.setColour (cream);
        std::vector<std::pair<float, juce::String>> dots;
        if (s->id == "trim") dots = { { 0.0f, "-44" }, { ld::linePos, "LINE" }, { ld::trimZeroPos, "DI" }, { 1.0f, "+12" } };   // v0.6.5
        if (s->id == "outdb") dots = { { 0.0f, "-35" }, { ld::outZeroPos, "0" }, { 1.0f, "+28" } };
        if (s->id == "tone") dots = { { 0.0f, "LP" }, { ld::toneNeutral, "0" }, { 1.0f, "HP" } };
        if (s->id == "lfo_rate") dots = { { 0.0f, sync ? juce::String (ldm::lfoDivName (0)).toUpperCase() : juce::String ("0Hz") },
                                          { 1.0f, sync ? juce::String (ldm::lfoDivName (ldm::lfoNumDivs - 1)) : juce::String ("20Hz") } };
        for (auto& [v, t] : dots)
        {
            const float cx = s->x + 30.0f + v * 399.0f;
            g.drawImage (dot, R (cx - 8.0f, sy + 36.0f + gap, 16.0f, 16.0f));
            g.setColour (numInk); g.drawText (t, R (cx - 120.0f, sy + 54.0f + gap, 240.0f, 44.0f), juce::Justification::centred, false); g.setColour (cream);
        }
    }
    g.drawImage (lp, R (132 + 30 - 21, Y (1386.6f) + 67 + gap, 42, 25)); g.drawImage (hp, R (132 + 429 - 21, Y (1386.6f) + 67 + gap, 42, 25));   // 1.4x
    g.drawImage (gClean, R (2619, 749.2f, 106, 56)); g.drawImage (gDist, R (2971, 748.2f, 109, 59));   // icons 1.4x the design
    g.drawImage (wedge, R (877, Y (1387.2f) + gap, 459, 32)); g.drawImage (wedge, R (2623, Y (1379.2f) + gap + 8, 459, 32)); g.drawImage (wedge, R (2623, Y (1600.8f) + gap + 8 + sa, 459, 32));
    g.drawImage (wSine, R (2148, Y (1322.6f), 73, 56)); g.drawImage (wTri, R (2425, Y (1316.6f), 73, 62));   // wave icons 1.4x the design
    g.drawImage (wRand, R (2151, Y (1421.6f), 69, 50));  g.drawImage (wSq, R (2426, Y (1418.6f), 70, 56));
    g.drawImage (wear, R (0, 0, designW, designH));   // worn print: over everything printed, under the controls (children paint later)
}

void LadderDriveEditor::showParamMenu (const juce::String& id, juce::Component& target, HSlider* sl)
{
    auto* prm = processor.state.getParameter (id); if (prm == nullptr) return;
    juce::PopupMenu m;
    m.addSectionHeader (prm->getName (64) + ": " + prm->getCurrentValueAsText());
    m.addItem ("Default value  (Option-click)", [this, prm] { prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->getDefaultValue()); prm->endChangeGesture(); });
    if (sl != nullptr) m.addItem ("Type a value...", [this, sl] { typeValue (*sl); });
    if (auto* ctx = getHostContext())   // the host's own items: automation, MIDI learn, ... (VST3 hosts)
        if (auto hm = ctx->getContextMenuForParameter (prm))
        {
            auto hostMenu = hm->getEquivalentPopupMenu();
            if (hostMenu.getNumItems() > 0) { m.addSeparator(); for (juce::PopupMenu::MenuItemIterator it (hostMenu); it.next();) m.addItem (it.getItem()); }
        }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target));
}

void LadderDriveEditor::typeValue (HSlider& s)
{
    auto* prm = processor.state.getParameter (s.id); if (prm == nullptr) return;
    editing = &s;
    const float sc = (float) getWidth() / designW;
    valueEditor.setFont (juce::Font (juce::FontOptions (numbers).withPointHeight (46.0f * sc)));
    valueEditor.setBounds (R ((s.x + 80.0f) * sc, (Y (s.y) - 150.0f) * sc, 300.0f * sc, 80.0f * sc).toNearestInt());
    valueEditor.setText (prm->getCurrentValueAsText(), false);
    valueEditor.setVisible (true); valueEditor.toFront (true); valueEditor.grabKeyboardFocus(); valueEditor.selectAll();
}
