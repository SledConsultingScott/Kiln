#include "PluginEditor.h"

using namespace kiln;
using juce::Colour;
using juce::Graphics;

namespace
{
//==============================================================================
// Palette: dark clay panels, ember accent, glaze-coloured bands
namespace pal
{
    const Colour bg      { 0xff15100d };
    const Colour panel   { 0xff211914 };
    const Colour panel2  { 0xff2c211a };
    const Colour edge    { 0xff413126 };
    const Colour text    { 0xffecdfce };
    const Colour dim     { 0xff9b8977 };
    const Colour ember   { 0xffff7b2e };
    const Colour emberHi { 0xffffb36b };
    const Colour modCol  { 0xff56d8cb };
}

Colour bandColour (int b)
{
    static const Colour c[] { Colour (0xffd9582b), Colour (0xffe8a33d), Colour (0xff9fae3f),
                              Colour (0xff3fa89c), Colour (0xff6f84dc), Colour (0xffb85aa4) };
    return c[b % 6];
}

juce::Font uiFont (float h, bool bold = false)
{
    return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
}

juce::Rectangle<float> knobArc (int w, int /*h*/)
{
    const float d = juce::jmin ((float) w - 12.0f, 56.0f);
    return { ((float) w - d) * 0.5f, 6.0f, d, d };
}

constexpr float kRotStart = juce::MathConstants<float>::pi * 1.2f;
constexpr float kRotEnd = juce::MathConstants<float>::pi * 2.8f;
} // namespace

//==============================================================================
class KilnLookAndFeel : public juce::LookAndFeel_V4
{
public:
    KilnLookAndFeel()
    {
        setColour (juce::ComboBox::backgroundColourId, pal::panel2);
        setColour (juce::ComboBox::textColourId, pal::text);
        setColour (juce::ComboBox::outlineColourId, pal::edge);
        setColour (juce::ComboBox::arrowColourId, pal::ember);
        setColour (juce::PopupMenu::backgroundColourId, Colour (0xff1b140f));
        setColour (juce::PopupMenu::textColourId, pal::text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, pal::ember.withAlpha (0.85f));
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::black);
        setColour (juce::PopupMenu::headerTextColourId, pal::dim);
        setColour (juce::TextButton::textColourOffId, pal::dim);
        setColour (juce::TextButton::textColourOnId, juce::Colours::black);
        setColour (juce::TextButton::buttonColourId, pal::panel2);
        setColour (juce::TextButton::buttonOnColourId, pal::ember);
        setColour (juce::Label::textColourId, pal::text);
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return uiFont (13.0f); }
    juce::Font getPopupMenuFont() override { return uiFont (14.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return uiFont (12.5f, true); }

    void drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (pal::edge.brighter (0.2f));
        g.drawRoundedRectangle (r, 5.0f, 1.0f);
        juce::Path arrow;
        const float cx = (float) w - 13.0f, cy = (float) h * 0.5f;
        arrow.addTriangle (cx - 4.0f, cy - 2.0f, cx + 4.0f, cy - 2.0f, cx, cy + 3.0f);
        g.setColour (box.isEnabled() ? pal::ember : pal::dim);
        g.fillPath (arrow);
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (8, 1, box.getWidth() - 28, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
    }

    void drawButtonBackground (Graphics& g, juce::Button& b, const Colour&, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        Colour fill = on ? b.findColour (juce::TextButton::buttonOnColourId) : pal::panel2;
        if (over && ! on) fill = fill.brighter (0.12f);
        if (down) fill = fill.darker (0.15f);
        g.setColour (fill);
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (on ? fill.brighter (0.3f) : pal::edge.brighter (0.2f));
        g.drawRoundedRectangle (r, 5.0f, 1.0f);
    }

    void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s) override
    {
        juce::ignoreUnused (x, y);
        auto arc = knobArc (w, h);
        const auto c = arc.getCentre();
        const float r = arc.getWidth() * 0.5f;
        const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
        const bool active = s.isEnabled();

        // body
        g.setColour (Colour (0xff120d0a));
        g.fillEllipse (arc.reduced (6.0f));
        g.setColour (pal::edge);
        g.drawEllipse (arc.reduced (6.0f), 1.0f);

        // track
        juce::Path track;
        track.addCentredArc (c.x, c.y, r - 1.5f, r - 1.5f, 0.0f, start, end, true);
        g.setColour (Colour (0xff3a2b22));
        g.strokePath (track, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // value
        const float angle = start + pos * (end - start);
        const float from = bipolar ? start + 0.5f * (end - start) : start;
        juce::Path val;
        val.addCentredArc (c.x, c.y, r - 1.5f, r - 1.5f, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
        g.setColour (active ? pal::ember : pal::dim);
        g.strokePath (val, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // pointer
        juce::Path ptr;
        ptr.addRoundedRectangle (-1.2f, -(r - 8.0f), 2.4f, 7.0f, 1.0f);
        g.setColour (pal::emberHi);
        g.fillPath (ptr, juce::AffineTransform::rotation (angle).translated (c.x, c.y));

        // value text + name
        g.setColour (pal::text);
        g.setFont (uiFont (11.5f));
        g.drawFittedText (s.getTextFromValue (s.getValue()), arc.reduced (9.0f).toNearestInt().translated (0, 7), juce::Justification::centred, 1);
        g.setColour (pal::dim);
        g.setFont (uiFont (12.0f, true));
        g.drawText (s.getName(), 0, (int) arc.getBottom() + 4, w, 16, juce::Justification::centred);
    }

    void drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider& s) override
    {
        auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (0.5f);
        g.setColour (pal::panel2);
        g.fillRoundedRectangle (r, 4.0f);
        const bool bipolar = s.getMinimum() < 0.0;
        const float centre = r.getX() + r.getWidth() * (bipolar ? 0.5f : 0.0f);
        const float p = juce::jlimit (r.getX(), r.getRight(), pos);
        g.setColour (pal::ember.withAlpha (0.55f));
        g.fillRoundedRectangle (juce::Rectangle<float> (juce::jmin (centre, p), r.getY(), std::abs (p - centre), r.getHeight()), 3.0f);
        g.setColour (pal::edge.brighter (0.2f));
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
        g.setColour (pal::text);
        g.setFont (uiFont (11.5f));
        g.drawText (s.getName(), r.reduced (6.0f, 0.0f), juce::Justification::centredLeft);
        g.drawText (s.getTextFromValue (s.getValue()), r.reduced (6.0f, 0.0f), juce::Justification::centredRight);
    }
};

//==============================================================================
class ModKnob : public juce::Slider
{
public:
    ModKnob (KilnProcessor& p, const juce::String& name) : proc (p)
    {
        setName (name);
        setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        setRotaryParameters (kRotStart, kRotEnd, true);
        setPopupMenuEnabled (false);
    }

    void setTarget (int t) { target = t; repaint(); }
    int getTarget() const { return target; }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() && target > 0) { showMenu(); return; }
        Slider::mouseDown (e);
    }

    void paint (Graphics& g) override
    {
        Slider::paint (g);
        if (target <= 0) return;
        const float m = proc.getModulatedNorm (target);
        if (m < 0.0f) return;
        const auto arc = knobArc (getWidth(), getHeight());
        const auto c = arc.getCentre();
        const float r = arc.getWidth() * 0.5f + 3.0f;
        const float base = (float) valueToProportionOfLength (getValue());
        const float a0 = kRotStart + base * (kRotEnd - kRotStart), a1 = kRotStart + m * (kRotEnd - kRotStart);
        juce::Path p;
        p.addCentredArc (c.x, c.y, r, r, 0.0f, juce::jmin (a0, a1), juce::jmax (a0, a1) + 0.001f, true);
        g.setColour (pal::modCol);
        g.strokePath (p, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.fillEllipse (c.x + std::sin (a1) * r - 2.5f, c.y - std::cos (a1) * r - 2.5f, 5.0f, 5.0f);
    }

private:
    void showMenu()
    {
        juce::PopupMenu m;
        m.addSectionHeader ("Modulate with...");
        const char* names[] { "LFO 1", "LFO 2", "Envelope 1", "Envelope 2" };
        for (int i = 0; i < 4; ++i)
            m.addItem (100 + i, names[i], true, proc.findSlot (target, i + 1) >= 0);
        m.addSeparator();
        m.addItem (200, "Clear modulation");
        const int t = target;
        auto* pr = &proc;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (juce::Rectangle<int> (juce::Desktop::getMousePosition(), juce::Desktop::getMousePosition()).expanded (1)),
                         [t, pr] (int result)
                         {
                             if (result >= 100 && result < 104) pr->toggleModulation (t, result - 100 + 1);
                             else if (result == 200) pr->clearModulation (t);
                         });
    }

    KilnProcessor& proc;
    int target = 0;
};

//==============================================================================
class CurveView : public juce::Component
{
public:
    explicit CurveView (KilnProcessor& p) : proc (p) {}
    void setBand (int b) { band = b; repaint(); }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (Colour (0xff120d0a));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (pal::edge);
        g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);

        auto a = r.reduced (8.0f);
        g.setColour (pal::edge.withAlpha (0.8f));
        g.drawHorizontalLine ((int) a.getCentreY(), a.getX(), a.getRight());
        g.drawVerticalLine ((int) a.getCentreX(), a.getY(), a.getBottom());

        const int style = (int) proc.getParamReal (bandId (band, "style"));
        const float drive = proc.getParamReal (bandId (band, "drive")) * 0.01f;
        const float gain = driveToGain (style, drive);
        const float comp = styleCompensation (style, drive);
        const float crush = crushLevelsFor (drive);

        g.setColour (pal::dim.withAlpha (0.35f));
        g.drawLine (a.getX(), a.getBottom(), a.getRight(), a.getY(), 1.0f);

        juce::Path p;
        const int steps = 160;
        for (int i = 0; i <= steps; ++i)
        {
            const float x = -1.0f + 2.0f * (float) i / (float) steps;
            float y = (shapeSample (style, gain * x, crush) - shapeSample (style, 0.0f, crush)) * comp;
            y = juce::jlimit (-1.2f, 1.2f, y);
            const float px = a.getX() + (x * 0.5f + 0.5f) * a.getWidth();
            const float py = a.getCentreY() - y / 1.2f * a.getHeight() * 0.5f;
            if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
        }
        g.setColour (bandColour (band).brighter (0.25f));
        g.strokePath (p, juce::PathStrokeType (2.0f));
    }

private:
    KilnProcessor& proc;
    int band = 0;
};

//==============================================================================
class MeterBar : public juce::Component
{
public:
    explicit MeterBar (KilnProcessor& p) : proc (p) {}

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        const float h = (r.getHeight() - 4.0f) * 0.5f;
        for (int ch = 0; ch < 2; ++ch)
        {
            auto bar = juce::Rectangle<float> (r.getX(), r.getY() + (h + 4.0f) * (float) ch, r.getWidth(), h);
            g.setColour (Colour (0xff120d0a));
            g.fillRoundedRectangle (bar, 3.0f);
            const float db = juce::Decibels::gainToDecibels (proc.outPeak[ch].load(), -60.0f);
            const float f = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f);
            g.setGradientFill (juce::ColourGradient (pal::ember.darker (0.4f), bar.getX(), 0.0f, pal::emberHi, bar.getRight(), 0.0f, false));
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * f), 3.0f);
            const float zero = bar.getX() + bar.getWidth() * (60.0f / 66.0f);
            g.setColour (pal::text.withAlpha (0.5f));
            g.drawVerticalLine ((int) zero, bar.getY(), bar.getBottom());
        }
    }

private:
    KilnProcessor& proc;
};

//==============================================================================
class BandDisplay : public juce::Component
{
public:
    explicit BandDisplay (KilnProcessor& p)
        : proc (p), fft (13), window (8192, juce::dsp::WindowingFunction<float>::hann)
    {
        inDb.fill (-120.0f);
        outDb.fill (-120.0f);
        setMouseCursor (juce::MouseCursor::NormalCursor);
    }

    std::function<void (int)> onSelect;
    int selected = 0;

    void updateSpectrum()
    {
        refresh (proc.inTap, inDb);
        refresh (proc.outTap, outDb);
        repaint();
    }

    void paint (Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setGradientFill (juce::ColourGradient (Colour (0xff1c1410), 0, 0, Colour (0xff100b08), 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 8.0f);

        const int nb = proc.getNumBands();
        float edges[kMaxBands + 1];
        proc.getBandEdges (edges);
        const float W = (float) getWidth(), H = (float) getHeight();

        // grid
        g.setFont (uiFont (10.5f));
        const float gridF[] { 30, 50, 100, 200, 300, 500, 1000, 2000, 3000, 5000, 10000 };
        for (float f : gridF)
        {
            const float x = freqToX (f);
            const bool major = f == 100 || f == 1000 || f == 10000;
            g.setColour (pal::edge.withAlpha (major ? 0.9f : 0.45f));
            g.drawVerticalLine ((int) x, 0.0f, H);
            if (major)
            {
                g.setColour (pal::dim);
                g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), (int) x + 3, (int) H - 16, 34, 14, juce::Justification::left);
            }
        }
        for (int db = -80; db <= -20; db += 20)
        {
            const float y = dbToY ((float) db);
            g.setColour (pal::edge.withAlpha (0.5f));
            g.drawHorizontalLine ((int) y, 0.0f, W);
            g.setColour (pal::dim.withAlpha (0.8f));
            g.drawText (juce::String (db), 4, (int) y - 12, 30, 12, juce::Justification::left);
        }

        // bands
        for (int b = 0; b < nb; ++b)
        {
            const float x0 = freqToX (edges[b]), x1 = freqToX (edges[b + 1]);
            const auto reg = juce::Rectangle<float> (x0, 0.0f, x1 - x0, H);
            const bool sel = b == selected;
            const auto col = bandColour (b);
            const float drive = proc.getParamReal (bandId (b, "drive")) * 0.01f;
            const bool muted = proc.getParamReal (bandId (b, "mute")) > 0.5f;
            const bool byp = proc.getParamReal (bandId (b, "bypass")) > 0.5f;
            const bool solo = proc.getParamReal (bandId (b, "solo")) > 0.5f;
            const int style = (int) proc.getParamReal (bandId (b, "style"));

            g.setColour (col.withAlpha (sel ? 0.16f : 0.08f));
            g.fillRect (reg);

            // ember glow that rises with drive
            const float dEff = style == 0 ? 0.0f : drive;
            if (dEff > 0.001f)
            {
                const float gh = H * (0.12f + 0.85f * dEff);
                g.setGradientFill (juce::ColourGradient (col.interpolatedWith (pal::ember, 0.45f).withAlpha (0.20f + 0.45f * dEff), 0.0f, H,
                                                         col.withAlpha (0.0f), 0.0f, H - gh, false));
                g.fillRect (reg.withTop (H - gh));
            }
            if (muted) { g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillRect (reg); }

            // label
            g.setColour (col.brighter (0.3f).withAlpha (muted ? 0.4f : 1.0f));
            g.setFont (uiFont (12.0f, true));
            auto label = juce::String (b + 1) + "  " + styleNames()[style];
            if (solo) label << "  S";
            if (muted) label << "  M";
            if (byp) label << "  B";
            g.drawText (label, reg.reduced (8.0f, 6.0f).withHeight (16.0f), juce::Justification::topLeft, true);
            g.setColour (pal::dim);
            g.setFont (uiFont (11.0f));
            g.drawText (juce::String (juce::roundToInt (drive * 100.0f)) + "%", reg.reduced (8.0f, 6.0f).withTop (22.0f).withHeight (14.0f), juce::Justification::topLeft);

            if (sel)
            {
                g.setColour (col.withAlpha (0.9f));
                g.fillRect (juce::Rectangle<float> (x0, 0.0f, x1 - x0, 3.0f));
            }
        }

        // spectra
        juce::Path pIn, pOut, fillOut;
        buildPath (inDb, pIn, false);
        buildPath (outDb, pOut, false);
        buildPath (outDb, fillOut, true);
        g.setGradientFill (juce::ColourGradient (pal::emberHi.withAlpha (0.55f), 0, 0, pal::ember.darker (0.6f).withAlpha (0.10f), 0, H, false));
        g.fillPath (fillOut);
        g.setColour (pal::emberHi.withAlpha (0.95f));
        g.strokePath (pOut, juce::PathStrokeType (1.4f));
        g.setColour (pal::text.withAlpha (0.35f));
        g.strokePath (pIn, juce::PathStrokeType (1.0f));

        // dividers
        for (int d = 0; d < nb - 1; ++d)
        {
            const float x = freqToX (edges[d + 1]);
            const bool hot = d == hoverDivider || d == dragDivider;
            g.setColour (pal::text.withAlpha (hot ? 1.0f : 0.7f));
            g.drawVerticalLine ((int) x, 0.0f, H);
            if (hot) g.drawVerticalLine ((int) x + 1, 0.0f, H);
            juce::Path tri;
            tri.addTriangle (x - 6.0f, 0.0f, x + 7.0f, 0.0f, x + 0.5f, 10.0f);
            g.fillPath (tri);
            g.setColour (pal::text.withAlpha (hot ? 1.0f : 0.8f));
            g.setFont (uiFont (10.5f));
            g.drawText (freqText (edges[d + 1]), (int) x - 30, (int) H - 32, 60, 14, juce::Justification::centred);
        }
        g.setColour (pal::edge);
        g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int d = dividerAt (e.position.x);
        if (d != hoverDivider)
        {
            hoverDivider = d;
            setMouseCursor (d >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
            repaint();
        }
    }

    void mouseExit (const juce::MouseEvent&) override { hoverDivider = -1; repaint(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { showMenu (e); return; }
        dragDivider = dividerAt (e.position.x);
        if (dragDivider >= 0)
        {
            if (auto* p = proc.apvts.getParameter (splitId (dragDivider))) p->beginChangeGesture();
            return;
        }
        const int b = bandAtX (e.position.x);
        select (b);
        if (auto* p = proc.apvts.getParameter (bandId (b, "drive")))
        {
            p->beginChangeGesture();
            driveGesture = true;
            driveStart = proc.getParamReal (bandId (b, "drive"));
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) return;
        if (dragDivider >= 0)
        {
            const int nb = proc.getNumBands();
            float edges[kMaxBands + 1];
            proc.getBandEdges (edges);
            const float lo = edges[dragDivider] * 1.15f;
            const float hi = (dragDivider + 2 <= nb ? edges[dragDivider + 2] : 20000.0f) / 1.15f;
            const float f = juce::jlimit (juce::jmax (30.0f, lo), juce::jmax (31.0f, juce::jmin (20000.0f, hi)), xToFreq (e.position.x));
            proc.setParamReal (splitId (dragDivider), f, false);
            repaint();
        }
        else if (driveGesture)
        {
            const float v = juce::jlimit (0.0f, 100.0f, driveStart - (float) e.getDistanceFromDragStartY() * 0.4f);
            proc.setParamReal (bandId (selected, "drive"), v, false);
            repaint();
        }
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragDivider >= 0)
        {
            if (auto* p = proc.apvts.getParameter (splitId (dragDivider))) p->endChangeGesture();
            dragDivider = -1;
        }
        if (driveGesture)
        {
            if (auto* p = proc.apvts.getParameter (bandId (selected, "drive"))) p->endChangeGesture();
            driveGesture = false;
        }
        repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int d = dividerAt (e.position.x);
        if (d >= 0)
        {
            proc.removeDivider (d);
            select (juce::jmin (selected, proc.getNumBands() - 1));
        }
        else if (proc.getNumBands() < kMaxBands)
        {
            proc.addBandAt (xToFreq (e.position.x));
            select (juce::jmin (bandAtX (e.position.x), proc.getNumBands() - 1));
        }
        repaint();
    }

    void select (int b)
    {
        selected = juce::jlimit (0, proc.getNumBands() - 1, b);
        if (onSelect) onSelect (selected);
        repaint();
    }

private:
    float freqToX (float f) const { return std::log (juce::jmax (20.0f, f) / 20.0f) / std::log (1000.0f) * (float) getWidth(); }
    float xToFreq (float x) const { return 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, x / (float) getWidth())); }
    float dbToY (float db) const { return juce::jmap (db, -100.0f, 0.0f, (float) getHeight(), 14.0f); }

    int dividerAt (float x) const
    {
        const int nb = proc.getNumBands();
        float edges[kMaxBands + 1];
        proc.getBandEdges (edges);
        for (int d = 0; d < nb - 1; ++d)
            if (std::abs (freqToX (edges[d + 1]) - x) < 7.0f) return d;
        return -1;
    }

    int bandAtX (float x) const
    {
        const int nb = proc.getNumBands();
        float edges[kMaxBands + 1];
        proc.getBandEdges (edges);
        const float f = xToFreq (x);
        for (int b = 0; b < nb; ++b)
            if (f < edges[b + 1]) return b;
        return nb - 1;
    }

    void showMenu (const juce::MouseEvent& e)
    {
        const int b = bandAtX (e.position.x);
        const int nb = proc.getNumBands();
        const float f = xToFreq (e.position.x);
        select (b);
        const bool solo = proc.getParamReal (bandId (b, "solo")) > 0.5f;
        const bool mute = proc.getParamReal (bandId (b, "mute")) > 0.5f;
        const bool byp = proc.getParamReal (bandId (b, "bypass")) > 0.5f;

        juce::PopupMenu m;
        m.addItem (1, "Split band here", nb < kMaxBands);
        m.addItem (2, "Remove band", nb > 1);
        m.addSeparator();
        m.addItem (3, "Reset band");
        m.addItem (4, "Solo", true, solo);
        m.addItem (5, "Mute", true, mute);
        m.addItem (6, "Bypass", true, byp);
        auto* pr = &proc;
        juce::Component::SafePointer<BandDisplay> self (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (juce::Rectangle<int> (e.getScreenPosition(), e.getScreenPosition()).expanded (1)),
                         [self, pr, b, f, solo, mute, byp] (int r)
                         {
                             if (r == 1) pr->addBandAt (f);
                             else if (r == 2) pr->removeBand (b);
                             else if (r == 3) pr->resetBand (b);
                             else if (r == 4) pr->setParamReal (bandId (b, "solo"), solo ? 0.0f : 1.0f);
                             else if (r == 5) pr->setParamReal (bandId (b, "mute"), mute ? 0.0f : 1.0f);
                             else if (r == 6) pr->setParamReal (bandId (b, "bypass"), byp ? 0.0f : 1.0f);
                             if (self != nullptr) { self->select (juce::jmin (self->selected, pr->getNumBands() - 1)); self->repaint(); }
                         });
    }

    void refresh (const SpectrumTap& tap, std::array<float, 4097>& smooth)
    {
        constexpr int N = 8192;
        tap.copyLatest (fftData.data(), N);
        window.multiplyWithWindowingTable (fftData.data(), N);
        std::fill (fftData.begin() + N, fftData.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform (fftData.data());
        for (int k = 0; k <= N / 2; ++k)
        {
            const float mag = fftData[(size_t) k] / ((float) N * 0.25f);
            const float db = juce::jmax (-120.0f, 20.0f * std::log10 (mag + 1.0e-9f));
            float& s = smooth[(size_t) k];
            s += (db - s) * (db > s ? 0.55f : 0.12f);
        }
    }

    void buildPath (const std::array<float, 4097>& data, juce::Path& p, bool closed) const
    {
        const float W = (float) getWidth(), H = (float) getHeight();
        const float sr = juce::jmax (8000.0f, proc.sampleRateAtomic.load());
        const float binHz = sr / 8192.0f;
        bool started = false;
        float lastX = 0.0f;
        for (float x = 0.0f; x <= W; x += 2.0f)
        {
            const float f0 = xToFreq (x - 1.0f), f1 = xToFreq (x + 1.0f), fc = xToFreq (x);
            float b0 = f0 / binHz, b1 = f1 / binHz;
            float db;
            if (b1 - b0 < 1.0f)
            {
                const float bc = juce::jlimit (0.0f, 4095.0f, fc / binHz);
                const int i = (int) bc;
                const float fr = bc - (float) i;
                db = data[(size_t) i] * (1.0f - fr) + data[(size_t) i + 1] * fr;
            }
            else
            {
                db = -120.0f;
                for (int i = juce::jmax (1, (int) b0); i <= juce::jmin (4096, (int) b1); ++i) db = juce::jmax (db, data[(size_t) i]);
            }
            db += 3.0f * std::log2 (fc / 1000.0f); // gentle tilt so pink-ish music reads flat
            const float y = juce::jlimit (0.0f, H, dbToY (db));
            if (! started) { if (closed) { p.startNewSubPath (x, H); p.lineTo (x, y); } else p.startNewSubPath (x, y); started = true; }
            else p.lineTo (x, y);
            lastX = x;
        }
        if (closed) { p.lineTo (lastX, H); p.closeSubPath(); }
    }

    KilnProcessor& proc;
    juce::dsp::FFT fft;
    juce::dsp::WindowingFunction<float> window;
    std::array<float, 16384> fftData {};
    std::array<float, 4097> inDb, outDb;
    int hoverDivider = -1, dragDivider = -1;
    bool driveGesture = false;
    float driveStart = 0.0f;
};

//==============================================================================
// Modulation target drop-down. The full list has 57 entries, which makes a normal drop-down
// scroll and makes the last entries hard to hit, so it is shown as short sub-menus instead.
class TargetBox : public juce::ComboBox
{
public:
    void showPopup() override
    {
        const int cur = getSelectedId();
        juce::PopupMenu menu;
        menu.addItem (1, "None", true, cur == 1);
        for (int b = 0; b < kMaxBands; ++b)
        {
            juce::PopupMenu sub;
            for (int k = 0; k < 8; ++k)
            {
                const int id = 1 + b * 8 + k + 1; // combo item id = target index + 1
                sub.addItem (id, bandModLabels()[k], true, cur == id);
            }
            menu.addSubMenu ("Band " + juce::String (b + 1), sub);
        }
        juce::PopupMenu glob;
        const char* names[] { "Input", "Output", "Global Mix" };
        for (int i = 0; i < 3; ++i)
        {
            const int id = 1 + kMaxBands * 8 + i + 1;
            glob.addItem (id, names[i], true, cur == id);
        }
        menu.addSubMenu ("Global", glob);
        juce::PopupMenu splits;
        for (int i = 0; i < kMaxBands - 1; ++i)
        {
            const int id = 1 + kMaxBands * 8 + 3 + i + 1;
            splits.addItem (id, "Split " + juce::String (i + 1), true, cur == id);
        }
        menu.addSubMenu ("Splits", splits);

        juce::Component::SafePointer<TargetBox> self (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()),
                            [self] (int r) { if (self != nullptr && r > 0) self->setSelectedId (r); });
    }
};

//==============================================================================
class KilnContent : public juce::Component, private juce::Timer
{
public:
    explicit KilnContent (KilnProcessor& p)
        : proc (p), display (p), curve (p), meter (p),
          knobDrive (p, "Drive"), knobDyn (p, "Dynamics"), knobFb (p, "Feedback"), knobFbF (p, "FB Freq"),
          knobLo (p, "Low"), knobHi (p, "High"), knobMix (p, "Mix"), knobLevel (p, "Level"),
          gIn (p, "Input"), gMix (p, "Mix"), gOut (p, "Output")
    {
        setOpaque (true);
        addAndMakeVisible (display);
        addAndMakeVisible (curve);
        addAndMakeVisible (meter);

        bandKnobs = { &knobDrive, &knobDyn, &knobFb, &knobFbF, &knobLo, &knobHi, &knobMix, &knobLevel };
        for (auto* k : bandKnobs) addAndMakeVisible (*k);

        for (auto* b : { &soloBtn, &muteBtn, &bypassBtn })
        {
            b->setClickingTogglesState (true);
            addAndMakeVisible (*b);
        }
        soloBtn.setButtonText ("SOLO");  soloBtn.setColour (juce::TextButton::buttonOnColourId, bandColour (1));
        muteBtn.setButtonText ("MUTE");  muteBtn.setColour (juce::TextButton::buttonOnColourId, bandColour (0));
        bypassBtn.setButtonText ("BYPASS"); bypassBtn.setColour (juce::TextButton::buttonOnColourId, bandColour (4));

        styleBox.addItemList (styleNames(), 1);
        addAndMakeVisible (styleBox);

        // global
        for (auto* k : { &gIn, &gMix, &gOut }) addAndMakeVisible (*k);
        gIn.setTarget (targetIndexForParam ("in_gain"));
        gMix.setTarget (targetIndexForParam ("mix"));
        gOut.setTarget (targetIndexForParam ("out_gain"));
        attachKnob (gInAtt, gIn, "in_gain");
        attachKnob (gMixAtt, gMix, "mix");
        attachKnob (gOutAtt, gOut, "out_gain");

        osBox.addItemList (oversamplingNames(), 1);
        addAndMakeVisible (osBox);
        osAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "oversampling", osBox);
        autoGainBtn.setButtonText ("AUTO GAIN");
        autoGainBtn.setClickingTogglesState (true);
        addAndMakeVisible (autoGainBtn);
        autoAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "auto_gain", autoGainBtn);

        // presets
        for (int i = 0; i < proc.getNumPrograms(); ++i) presetBox.addItem (proc.getProgramName (i), i + 1);
        presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
        presetBox.onChange = [this] { proc.setCurrentProgram (presetBox.getSelectedId() - 1); };
        prevBtn.setButtonText ("<"); nextBtn.setButtonText (">");
        prevBtn.onClick = [this] { stepPreset (-1); };
        nextBtn.onClick = [this] { stepPreset (+1); };
        for (auto* c : { (juce::Component*) &presetBox, (juce::Component*) &prevBtn, (juce::Component*) &nextBtn }) addAndMakeVisible (*c);

        // modulation
        for (int l = 0; l < kNumLfo; ++l)
        {
            const auto id = "lfo" + juce::String (l + 1) + "_";
            lfoShape[l].addItemList (lfoShapes(), 1);
            lfoDiv[l].addItemList (lfoDivisions(), 1);
            lfoSync[l].setButtonText ("SYNC");
            lfoSync[l].setClickingTogglesState (true);
            lfoRate[l].setName ("Rate");
            setupBar (lfoRate[l]);
            for (auto* c : { (juce::Component*) &lfoShape[l], (juce::Component*) &lfoDiv[l], (juce::Component*) &lfoSync[l], (juce::Component*) &lfoRate[l] })
                addAndMakeVisible (*c);
            lfoShapeAtt[l] = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, id + "shape", lfoShape[l]);
            lfoDivAtt[l] = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, id + "div", lfoDiv[l]);
            lfoSyncAtt[l] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, id + "sync", lfoSync[l]);
            lfoRateAtt[l] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id + "rate", lfoRate[l]);
        }
        for (int e = 0; e < kNumEnv; ++e)
        {
            const auto id = "env" + juce::String (e + 1) + "_";
            envSrc[e].addItemList (envSources(), 1);
            envAtk[e].setName ("Atk"); envRel[e].setName ("Rel");
            setupBar (envAtk[e]); setupBar (envRel[e]);
            for (auto* c : { (juce::Component*) &envSrc[e], (juce::Component*) &envAtk[e], (juce::Component*) &envRel[e] })
                addAndMakeVisible (*c);
            envSrcAtt[e] = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, id + "src", envSrc[e]);
            envAtkAtt[e] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id + "atk", envAtk[e]);
            envRelAtt[e] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id + "rel", envRel[e]);
        }
        for (int s = 0; s < kNumSlots; ++s)
        {
            const auto id = "slot" + juce::String (s + 1) + "_";
            slotSrc[s].addItemList (modSources(), 1);
            slotDst[s].addItemList (targetNames(), 1);
            slotAmt[s].setName ("Amt");
            setupBar (slotAmt[s]);
            for (auto* c : { (juce::Component*) &slotSrc[s], (juce::Component*) &slotDst[s], (juce::Component*) &slotAmt[s] })
                addAndMakeVisible (*c);
            slotSrcAtt[s] = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, id + "src", slotSrc[s]);
            slotDstAtt[s] = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, id + "dst", slotDst[s]);
            slotAmtAtt[s] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id + "amt", slotAmt[s]);
        }

        display.onSelect = [this] (int b) { selectBand (b); };
        selectBand (0);
        updateSyncVisibility();
        startTimerHz (30);
    }

    ~KilnContent() override { stopTimer(); }

    void paint (Graphics& g) override
    {
        g.fillAll (pal::bg);

        // header
        g.setGradientFill (juce::ColourGradient (Colour (0xff271b14), 0, 0, pal::bg, 0, 50, false));
        g.fillRect (0, 0, getWidth(), 50);
        g.setColour (pal::ember);
        g.setFont (uiFont (30.0f, true));
        g.drawText ("KILN", 18, 4, 100, 36, juce::Justification::centredLeft);
        g.setColour (pal::dim);
        g.setFont (uiFont (12.5f));
        g.drawText ("multiband saturator", 112, 18, 170, 18, juce::Justification::centredLeft);
        g.setColour (pal::dim);
        g.drawText ("OVERSAMPLING", 614, 14, 100, 20, juce::Justification::centredRight);

        auto panel = [&] (juce::Rectangle<int> r)
        {
            g.setColour (pal::panel);
            g.fillRoundedRectangle (r.toFloat(), 8.0f);
            g.setColour (pal::edge);
            g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 8.0f, 1.0f);
        };
        panel ({ 12, 312, 976, 160 });
        panel ({ 12, 480, 976, 120 });
        panel ({ 12, 608, 976, 84 });

        // band caption
        float edges[kMaxBands + 1];
        proc.getBandEdges (edges);
        const int b = juce::jlimit (0, proc.getNumBands() - 1, display.selected);
        g.setColour (bandColour (b));
        g.fillRoundedRectangle (24.0f, 320.0f, 6.0f, 22.0f, 3.0f);
        g.setColour (pal::text);
        g.setFont (uiFont (13.0f, true));
        g.drawText ("BAND " + juce::String (b + 1) + "   " + freqText (edges[b]) + " - " + freqText (edges[b + 1]), 38, 320, 190, 22, juce::Justification::centredLeft);

        g.setColour (pal::dim);
        g.setFont (uiFont (11.0f, true));
        g.drawText ("MODULATION", 22, 482, 120, 12, juce::Justification::centredLeft);
        g.drawText ("OUT", 286, 622, 30, 14, juce::Justification::centredRight);
        g.setFont (uiFont (11.0f));
        g.drawText ("Latency " + juce::String (proc.getLatencyMs(), 1) + " ms   |   dbl-click display: split / remove band   |   right-click knob: modulate",
                    320, 666, 660, 16, juce::Justification::centredLeft);
    }

    void resized() override
    {
        const int pad = 12;
        presetBox.setBounds (330, 10, 200, 28);
        prevBtn.setBounds (294, 10, 30, 28);
        nextBtn.setBounds (536, 10, 30, 28);
        osBox.setBounds (722, 10, 90, 28);
        autoGainBtn.setBounds (830, 10, 120, 28);

        display.setBounds (pad, 54, 976, 250);

        styleBox.setBounds (24, 348, 200, 26);
        curve.setBounds (24, 380, 200, 84);
        int x = 240;
        for (auto* k : bandKnobs) { k->setBounds (x, 330, 84, 100); x += 84; }
        soloBtn.setBounds (922, 330, 56, 30);
        muteBtn.setBounds (922, 368, 56, 30);
        bypassBtn.setBounds (922, 406, 56, 30);

        for (int l = 0; l < kNumLfo; ++l)
        {
            const int cx = 22, cy = 496 + l * 52;
            lfoShape[l].setBounds (cx + 44, cy, 80, 22);
            lfoSync[l].setBounds (cx + 130, cy, 56, 22);
            lfoRate[l].setBounds (cx, cy + 26, 188, 20);
            lfoDiv[l].setBounds (cx, cy + 25, 188, 22);
        }
        for (int e = 0; e < kNumEnv; ++e)
        {
            const int cx = 220, cy = 496 + e * 52;
            envSrc[e].setBounds (cx + 44, cy, 100, 22);
            envAtk[e].setBounds (cx, cy + 26, 94, 20);
            envRel[e].setBounds (cx + 98, cy + 26, 94, 20);
        }
        for (int s = 0; s < kNumSlots; ++s)
        {
            const int col = s / 4, row = s % 4;
            const int cx = 424 + col * 282, cy = 496 + row * 25;
            slotSrc[s].setBounds (cx, cy, 66, 22);
            slotDst[s].setBounds (cx + 70, cy, 118, 22);
            slotAmt[s].setBounds (cx + 192, cy, 84, 22);
        }

        gIn.setBounds (24, 610, 84, 80);
        gMix.setBounds (108, 610, 84, 80);
        gOut.setBounds (192, 610, 84, 80);
        meter.setBounds (320, 624, 640, 30);
    }

private:
    void timerCallback() override
    {
        const int nb = proc.getNumBands();
        if (display.selected >= nb) display.select (nb - 1);
        display.updateSpectrum();
        curve.repaint();
        meter.repaint();
        for (auto* k : bandKnobs) k->repaint();
        gIn.repaint(); gMix.repaint(); gOut.repaint();
        if (proc.getCurrentProgram() + 1 != presetBox.getSelectedId() && ! presetBox.isPopupActive())
            presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
        updateSyncVisibility();
        if ((++tick % 15) == 0) repaint (0, 312, getWidth(), 50);
    }

    void stepPreset (int d)
    {
        const int n = proc.getNumPrograms();
        const int next = (proc.getCurrentProgram() + d + n) % n;
        proc.setCurrentProgram (next);
        presetBox.setSelectedId (next + 1, juce::dontSendNotification);
    }

    void updateSyncVisibility()
    {
        for (int l = 0; l < kNumLfo; ++l)
        {
            const bool sync = proc.getParamReal ("lfo" + juce::String (l + 1) + "_sync") > 0.5f;
            lfoRate[l].setVisible (! sync);
            lfoDiv[l].setVisible (sync);
        }
    }

    static void setupBar (juce::Slider& s)
    {
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        s.setPopupMenuEnabled (false);
    }

    void attachKnob (std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>& att, juce::Slider& s, const juce::String& id)
    {
        att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, s);
    }

    void selectBand (int b)
    {
        b = juce::jlimit (0, kMaxBands - 1, b);
        for (auto& a : knobAtt) a.reset();
        styleAtt.reset(); soloAtt.reset(); muteAtt.reset(); bypassAtt.reset();

        static const char* suffix[] { "drive", "dyn", "fb", "fbfreq", "lotone", "hitone", "mix", "level" };
        for (int k = 0; k < 8; ++k)
        {
            attachKnob (knobAtt[(size_t) k], *bandKnobs[(size_t) k], bandId (b, suffix[k]));
            bandKnobs[(size_t) k]->setTarget (1 + b * 8 + k);
        }
        styleAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, bandId (b, "style"), styleBox);
        soloAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, bandId (b, "solo"), soloBtn);
        muteAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, bandId (b, "mute"), muteBtn);
        bypassAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, bandId (b, "bypass"), bypassBtn);
        curve.setBand (b);
        display.selected = b;
        repaint (0, 312, getWidth(), 160);
    }

    KilnProcessor& proc;
    BandDisplay display;
    CurveView curve;
    MeterBar meter;
    int tick = 0;

    ModKnob knobDrive, knobDyn, knobFb, knobFbF, knobLo, knobHi, knobMix, knobLevel;
    std::array<ModKnob*, 8> bandKnobs {};
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 8> knobAtt;
    juce::ComboBox styleBox;
    juce::TextButton soloBtn, muteBtn, bypassBtn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> styleAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> soloAtt, muteAtt, bypassAtt;

    ModKnob gIn, gMix, gOut;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> gInAtt, gMixAtt, gOutAtt;
    juce::ComboBox osBox, presetBox;
    juce::TextButton autoGainBtn, prevBtn, nextBtn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> osAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoAtt;

    juce::ComboBox lfoShape[kNumLfo], lfoDiv[kNumLfo], envSrc[kNumEnv], slotSrc[kNumSlots];
    TargetBox slotDst[kNumSlots];
    juce::TextButton lfoSync[kNumLfo];
    juce::Slider lfoRate[kNumLfo], envAtk[kNumEnv], envRel[kNumEnv], slotAmt[kNumSlots];
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> lfoShapeAtt[kNumLfo], lfoDivAtt[kNumLfo], envSrcAtt[kNumEnv], slotSrcAtt[kNumSlots], slotDstAtt[kNumSlots];
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> lfoSyncAtt[kNumLfo];
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> lfoRateAtt[kNumLfo], envAtkAtt[kNumEnv], envRelAtt[kNumEnv], slotAmtAtt[kNumSlots];

    // labels drawn for the mod cells
    void paintOverChildren (Graphics& g) override
    {
        g.setColour (pal::dim);
        g.setFont (uiFont (12.0f, true));
        for (int l = 0; l < kNumLfo; ++l) g.drawText ("LFO " + juce::String (l + 1), 22, 496 + l * 52, 42, 22, juce::Justification::centredLeft);
        for (int e = 0; e < kNumEnv; ++e) g.drawText ("ENV " + juce::String (e + 1), 220, 496 + e * 52, 42, 22, juce::Justification::centredLeft);

        // live modulation indicators
        for (int l = 0; l < kNumLfo; ++l)
        {
            const float v = proc.getLfoDisplay (l);
            g.setColour (pal::modCol);
            g.fillEllipse (211.0f, 505.0f + (float) l * 52.0f - v * 5.0f, 5.0f, 5.0f);
        }
        for (int e = 0; e < kNumEnv; ++e)
        {
            const float v = proc.getEnvDisplay (e);
            g.setColour (pal::modCol);
            g.fillRect (404.0f, 518.0f + (float) e * 52.0f - 20.0f * v, 4.0f, 20.0f * v);
        }
    }
};

//==============================================================================
KilnEditor::KilnEditor (KilnProcessor& p) : AudioProcessorEditor (&p)
{
    lnf = std::make_unique<KilnLookAndFeel>();
    setLookAndFeel (lnf.get());
    content = std::make_unique<KilnContent> (p);
    addAndMakeVisible (*content);

    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) designWidth / (double) designHeight);
    getConstrainer()->setSizeLimits (600, 420, 1900, 1330);
    setSize (designWidth, designHeight);
}

KilnEditor::~KilnEditor()
{
    setLookAndFeel (nullptr);
}

void KilnEditor::paint (Graphics& g) { g.fillAll (pal::bg); }

void KilnEditor::resized()
{
    const float scale = (float) getWidth() / (float) designWidth;
    content->setBounds (0, 0, designWidth, designHeight);
    content->setTransform (juce::AffineTransform::scale (scale));
}
