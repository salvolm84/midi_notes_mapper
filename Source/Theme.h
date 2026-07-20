#pragma once

#include <JuceHeader.h>

namespace mm::theme
{
    // A modern, cool dark palette.
    const juce::Colour bg           { 0xff14161c }; // window background
    const juce::Colour panel        { 0xff1c1f28 }; // header / footer bars
    const juce::Colour rowA         { 0xff222634 }; // zebra row
    const juce::Colour rowB         { 0xff1a1d27 };
    const juce::Colour rowHover     { 0xff2b3040 };
    const juce::Colour field        { 0xff2a2f3d }; // editable field bg
    const juce::Colour fieldEdit    { 0xff353c4e };
    const juce::Colour text         { 0xffe6e9f0 };
    const juce::Colour textDim      { 0xff8b93a7 };
    const juce::Colour line         { 0xff2f3546 };

    const juce::Colour accent       { 0xff4dd0e1 }; // teal / cyan
    const juce::Colour accent2      { 0xff7c6cff }; // violet
    const juce::Colour glow         { 0xff4dffb0 }; // note-hit glow (mint)
    const juce::Colour danger       { 0xffff5d73 };
    const juce::Colour curveDefault { 0xffc3cad8 }; // unlinked/custom curve (neutral)

    // Distinct colours for the 8 global velocity curves (A..H)
    inline juce::Colour globalCurveColour (int i)
    {
        static const juce::Colour cols[8] = {
            juce::Colour (0xff35d0d0), // A cyan
            juce::Colour (0xff4d8dff), // B blue
            juce::Colour (0xff7c6cff), // C violet
            juce::Colour (0xffd46cff), // D magenta
            juce::Colour (0xffff6f91), // E pink
            juce::Colour (0xffff9f45), // F orange
            juce::Colour (0xffcbe04d), // G lime
            juce::Colour (0xff45d67f), // H green
        };
        return cols[juce::jlimit (0, 7, i)];
    }

    /** Custom LookAndFeel giving flat, rounded, modern widgets. */
    class LookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        LookAndFeel()
        {
            setColour (juce::ResizableWindow::backgroundColourId, bg);
            setColour (juce::PopupMenu::backgroundColourId,       panel);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, accent.withAlpha (0.25f));
            setColour (juce::PopupMenu::textColourId, text);
            setColour (juce::Label::textColourId, text);
            setColour (juce::TextEditor::backgroundColourId, fieldEdit);
            setColour (juce::TextEditor::textColourId, text);
            setColour (juce::TextEditor::highlightColourId, accent.withAlpha (0.4f));
            setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
            setColour (juce::TextEditor::focusedOutlineColourId, accent);
            setColour (juce::CaretComponent::caretColourId, accent);
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b,
                                   const juce::Colour& /*base*/,
                                   bool over, bool down) override
        {
            auto r = b.getLocalBounds().toFloat().reduced (0.5f);

            auto c = accent;
            if (auto* prop = b.getProperties().getVarPointer ("accent2"))
                if ((bool) *prop) c = accent2;
            if (auto* prop = b.getProperties().getVarPointer ("btnColour"))
                c = juce::Colour ((juce::uint32) (juce::int64) *prop);

            // Toggle buttons that are OFF read as a faint, tinted, outlined chip
            // (visible but clearly inactive).
            if (b.getClickingTogglesState() && ! b.getToggleState())
            {
                g.setColour (c.withAlpha (over ? 0.30f : 0.18f));
                g.fillRoundedRectangle (r, 6.0f);
                g.setColour (c.withAlpha (0.55f));
                g.drawRoundedRectangle (r, 6.0f, 1.0f);
                return;
            }

            const float a = down ? 0.95f : (over ? 0.85f : (b.getClickingTogglesState() ? 0.8f : 0.62f));
            g.setColour (c.withAlpha (a));
            g.fillRoundedRectangle (r, 6.0f);
        }

        juce::Font getTextButtonFont (juce::TextButton&, int h) override
        {
            return juce::Font (juce::jmin (14.0f, h * 0.5f), juce::Font::bold);
        }

        void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
        {
            const bool lit = ! b.getClickingTogglesState() || b.getToggleState();
            g.setColour (lit ? juce::Colours::white.withAlpha (0.95f) : textDim);
            g.setFont (getTextButtonFont (b, b.getHeight()));
            g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, false);
        }
    };
}
