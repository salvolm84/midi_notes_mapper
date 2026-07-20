#pragma once

#include <JuceHeader.h>
#include "Theme.h"

//==============================================================================
/** A tiny, dense editable field:
      - vertical left-drag  -> scrub the value up/down
      - mouse wheel         -> nudge the value
      - double-click        -> type a value
    Displays an int via a custom formatter; parses via a custom parser so it works
    for note names, channels, velocities and debounce.

    Set `scrubEnabled = false` to use it as a plain free-text label. */
class Field : public juce::Label
{
public:
    Field()
    {
        setEditable (false, true, false); // double-click to type
        setJustificationType (juce::Justification::centred);
        setColour (juce::Label::backgroundColourId, mm::theme::field);
        setColour (juce::Label::textColourId, mm::theme::text);
        setColour (juce::Label::backgroundWhenEditingColourId, mm::theme::fieldEdit);
        setColour (juce::Label::outlineWhenEditingColourId, mm::theme::accent);
        setFont (juce::Font (12.5f));
        setBorderSize ({ 1, 2, 1, 2 });
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        onEditorShow = [this]
        {
            if (auto* ed = getCurrentTextEditor())
                ed->setJustification (juce::Justification::centred);
        };
        onTextChange = [this] { commitFromText(); };
    }

    // int value + range
    std::function<void (int)>            onValue;
    std::function<juce::String (int)>    format = [] (int v) { return juce::String (v); };
    std::function<int (const juce::String&)> parse =
        [] (const juce::String& s) { return s.getIntValue(); };

    int  minV = 0, maxV = 127, step = 1;
    int  dragPixelsPerStep = 4;
    bool scrubEnabled = true;

    void setValue (int v, juce::NotificationType n = juce::dontSendNotification)
    {
        value = juce::jlimit (minV, maxV, v);
        setText (format (value), juce::dontSendNotification);
        if (n != juce::dontSendNotification && onValue) onValue (value);
    }

    int getValue() const noexcept { return value; }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (scrubEnabled && ! isBeingEdited())
            dragStartValue = value;
        juce::Label::mouseDown (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! scrubEnabled || isBeingEdited())
        {
            juce::Label::mouseDrag (e);
            return;
        }
        // Up = increase. getDistanceFromDragStartY is negative when dragging up.
        const int delta = (-e.getDistanceFromDragStartY() / dragPixelsPerStep) * step;
        setValue (dragStartValue + delta, juce::sendNotification);
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (! scrubEnabled || isBeingEdited()) { juce::Label::mouseWheelMove (e, w); return; }
        const int dir = w.deltaY > 0 ? 1 : (w.deltaY < 0 ? -1 : 0);
        if (dir != 0)
            setValue (value + dir * step, juce::sendNotification);
    }

private:
    void commitFromText()
    {
        const int parsed = parse (getText());
        value = juce::jlimit (minV, maxV, parsed);
        setText (format (value), juce::dontSendNotification);
        if (onValue) onValue (value);
    }

    int value = 0;
    int dragStartValue = 0;
};
