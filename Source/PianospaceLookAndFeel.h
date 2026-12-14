#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace pianospace::colours
{
    const juce::Colour background   { 0xff141416 };
    const juce::Colour panel        { 0xff1d1d21 };
    const juce::Colour outline      { 0xff2c2c32 };
    const juce::Colour text         { 0xffece8e1 };
    const juce::Colour textDim      { 0xff8d8a85 };
    const juce::Colour accent       { 0xffe0a458 }; // warm brass
    const juce::Colour track        { 0xff2a2a30 };
    const juce::Colour warning      { 0xffe07a5f };
}

class PianospaceLookAndFeel : public juce::LookAndFeel_V4
{
public:
    PianospaceLookAndFeel()
    {
        using namespace pianospace;
        setColour (juce::ResizableWindow::backgroundColourId, colours::background);
        setColour (juce::Label::textColourId, colours::text);
        setColour (juce::Slider::textBoxTextColourId, colours::textDim);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::TextButton::buttonColourId, colours::panel);
        setColour (juce::TextButton::textColourOffId, colours::text);
        setColour (juce::ComboBox::backgroundColourId, colours::panel);
        setColour (juce::ComboBox::outlineColourId, colours::outline);
        setColour (juce::ComboBox::textColourId, colours::text);
        setColour (juce::ComboBox::arrowColourId, colours::accent);
        setColour (juce::PopupMenu::backgroundColourId, colours::panel);
        setColour (juce::PopupMenu::textColourId, colours::text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, colours::accent.withAlpha (0.25f));
        setColour (juce::PopupMenu::highlightedTextColourId, colours::text);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float pos, float startAngle, float endAngle, juce::Slider&) override
    {
        using namespace pianospace;

        const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (6.0f);
        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto centre = bounds.getCentre();
        const float lineW = juce::jmax (3.0f, radius * 0.11f);
        const float arcR = radius - lineW * 0.5f;

        juce::Path trackArc;
        trackArc.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour (colours::track);
        g.strokePath (trackArc, { lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });

        const float angle = startAngle + pos * (endAngle - startAngle);

        juce::Path valueArc;
        valueArc.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, angle, true);
        g.setColour (colours::accent);
        g.strokePath (valueArc, { lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });

        // Knob body
        const float bodyR = arcR - lineW * 1.6f;
        g.setColour (colours::panel);
        g.fillEllipse (centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);
        g.setColour (colours::outline);
        g.drawEllipse (centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f, 1.0f);

        // Pointer
        const juce::Point<float> tip (centre.x + bodyR * 0.78f * std::sin (angle),
                                      centre.y - bodyR * 0.78f * std::cos (angle));
        const juce::Point<float> base (centre.x + bodyR * 0.30f * std::sin (angle),
                                       centre.y - bodyR * 0.30f * std::cos (angle));
        g.setColour (colours::text);
        g.drawLine ({ base, tip }, 2.0f);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                               bool highlighted, bool down) override
    {
        using namespace pianospace;
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (down ? colours::accent.withAlpha (0.3f)
                          : highlighted ? colours::panel.brighter (0.08f) : colours::panel);
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (highlighted ? colours::accent.withAlpha (0.7f) : colours::outline);
        g.drawRoundedRectangle (r, 6.0f, 1.0f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int) override
    {
        return juce::Font (juce::FontOptions (14.0f));
    }

    void drawComboBox (juce::Graphics& g, int width, int height, bool,
                       int, int, int, int, juce::ComboBox& box) override
    {
        using namespace pianospace;
        auto r = juce::Rectangle<int> (0, 0, width, height).toFloat().reduced (0.5f);
        g.setColour (colours::panel);
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (box.isMouseOver (true) ? colours::accent.withAlpha (0.7f) : colours::outline);
        g.drawRoundedRectangle (r, 6.0f, 1.0f);

        juce::Path arrow;
        const float ax = (float) width - 18.0f, ay = (float) height * 0.5f;
        arrow.startNewSubPath (ax - 4.0f, ay - 2.0f);
        arrow.lineTo (ax, ay + 2.5f);
        arrow.lineTo (ax + 4.0f, ay - 2.0f);
        g.setColour (colours::accent);
        g.strokePath (arrow, juce::PathStrokeType (1.6f));
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override
    {
        return juce::Font (juce::FontOptions (14.0f));
    }

    juce::Font getPopupMenuFont() override
    {
        return juce::Font (juce::FontOptions (14.0f));
    }

    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* l = LookAndFeel_V4::createSliderTextBox (s);
        l->setFont (juce::Font (juce::FontOptions (13.0f)));
        l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
        l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        l->setColour (juce::Label::textColourId, pianospace::colours::text.withAlpha (0.85f));
        l->setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        l->setColour (juce::TextEditor::focusedOutlineColourId, pianospace::colours::accent);
        l->setColour (juce::TextEditor::backgroundColourId, pianospace::colours::background);
        return l;
    }
};
