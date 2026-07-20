#pragma once

#include <JuceHeader.h>
#include "MidiMapperTypes.h"

//==============================================================================
/** Draws a velocity curve. In `interactive` mode it is a full editor:
      - double-click empty space  -> add a point
      - double-click a point      -> remove it (endpoints kept)
      - drag a point              -> move it
      - drag a segment            -> bend it (change tension)
    Otherwise it is a compact, non-interactive thumbnail.
*/
class CurveEditor : public juce::Component
{
public:
    explicit CurveEditor (bool interactive);

    void setCurve (const mm::VelocityCurve& c) { curve = c; repaint(); }
    const mm::VelocityCurve& getCurve() const  { return curve; }

    void setCurveColour (juce::Colour c) { curveColour = c; repaint(); }

    /** Collapses the curve to a horizontal line (fixed output velocity). */
    void flatten();

    /** Called whenever the curve is edited (interactive mode only). */
    std::function<void (const mm::VelocityCurve&)> onChange;

    /** For the thumbnail: a 0..1 marker of the most recent input velocity. <0 hides it. */
    void setLiveInput (float normVel) { liveInput = normVel; repaint(); }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp   (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> plotArea() const;
    juce::Point<float> toPixel (float x, float y) const;
    juce::Point<float> toValue (juce::Point<float> px) const;
    int   hitPoint (juce::Point<float> px) const;   // index or -1
    int   hitSegment (float valueX) const;          // left-point index or -1
    void  notify();

    bool interactive;
    mm::VelocityCurve curve;
    juce::Colour curveColour { 0xffc3cad8 }; // == theme::curveDefault by default
    float liveInput = -1.0f;

    int   dragPoint   = -1;
    int   dragSegment = -1;
    float dragStartTension = 0.0f;
    juce::Point<float> dragStartPx;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CurveEditor)
};

//==============================================================================
/** The pop-up shown when a row's curve thumbnail is clicked: a full interactive
    CurveEditor plus (optionally) a row of global-curve link buttons A..H. */
class CurveEditorPopup : public juce::Component
{
public:
    CurveEditorPopup (const juce::String& title, bool showLinks, int numLinks);

    void setCurve (const mm::VelocityCurve& c) { editor.setCurve (c); }
    void setCurveColour (juce::Colour c)       { editor.setCurveColour (c); }
    mm::VelocityCurve getCurve() const         { return editor.getCurve(); }
    void setActiveLink (int idx);   // highlight A..H (-1 = none/custom)

    /** User dragged the curve -> should unlink and store this shape. */
    std::function<void (const mm::VelocityCurve&)> onEdit;
    /** User clicked a link letter -> link to that global curve. */
    std::function<void (int)> onLink;
    /** User chose "copy to global X" -> write this shape into global X. */
    std::function<void (int)> onCopyToGlobal;

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    juce::Label heading;
    juce::Label linkLabel;
    CurveEditor editor { true };
    juce::TextButton flatBtn { "Flat" };
    juce::TextButton copyBtn { "Copy to global" };
    juce::OwnedArray<juce::TextButton> linkButtons;
    bool hasLinks;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CurveEditorPopup)
};
