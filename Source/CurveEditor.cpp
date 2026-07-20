#include "CurveEditor.h"
#include "Theme.h"

using namespace mm;

CurveEditor::CurveEditor (bool interactiveMode) : interactive (interactiveMode)
{
    setInterceptsMouseClicks (interactive, interactive);
}

//==============================================================================
juce::Rectangle<float> CurveEditor::plotArea() const
{
    const float pad = interactive ? 14.0f : 2.0f;
    return getLocalBounds().toFloat().reduced (pad);
}

juce::Point<float> CurveEditor::toPixel (float x, float y) const
{
    auto r = plotArea();
    return { r.getX() + x * r.getWidth(),
             r.getBottom() - y * r.getHeight() };
}

juce::Point<float> CurveEditor::toValue (juce::Point<float> px) const
{
    auto r = plotArea();
    return { juce::jlimit (0.0f, 1.0f, (px.x - r.getX()) / juce::jmax (1.0f, r.getWidth())),
             juce::jlimit (0.0f, 1.0f, (r.getBottom() - px.y) / juce::jmax (1.0f, r.getHeight())) };
}

int CurveEditor::hitPoint (juce::Point<float> px) const
{
    const auto& pts = curve.getPoints();
    for (int i = 0; i < (int) pts.size(); ++i)
        if (toPixel (pts[i].x, pts[i].y).getDistanceFrom (px) < 9.0f)
            return i;
    return -1;
}

int CurveEditor::hitSegment (float vx) const
{
    const auto& pts = curve.getPoints();
    for (int i = 0; i + 1 < (int) pts.size(); ++i)
        if (vx >= pts[i].x && vx <= pts[i + 1].x)
            return i;
    return -1;
}

void CurveEditor::notify()
{
    curve.sort();
    if (onChange) onChange (curve);
    repaint();
}

static bool curveIsFlat (const VelocityCurve& c)
{
    const auto& p = c.getPoints();
    if (p.size() != 2) return false;
    return std::abs (p[0].y - p[1].y) < 0.001f;
}

void CurveEditor::flatten()
{
    const float level = juce::jlimit (0.0f, 1.0f, curve.apply (0.5f));
    curve.getPoints() = { { 0.0f, level, 0.0f }, { 1.0f, level, 0.0f } };
    notify();
}

//==============================================================================
void CurveEditor::paint (juce::Graphics& g)
{
    auto full = getLocalBounds().toFloat();
    auto r    = plotArea();

    // background
    g.setColour (interactive ? theme::panel : theme::field);
    g.fillRoundedRectangle (full, interactive ? 8.0f : 4.0f);

    // grid
    if (interactive)
    {
        g.setColour (theme::line.withAlpha (0.6f));
        for (int i = 0; i <= 4; ++i)
        {
            const float t = (float) i / 4.0f;
            g.drawHorizontalLine (juce::roundToInt (r.getBottom() - t * r.getHeight()),
                                  r.getX(), r.getRight());
            g.drawVerticalLine (juce::roundToInt (r.getX() + t * r.getWidth()),
                                r.getY(), r.getBottom());
        }
        // diagonal reference
        g.setColour (theme::line.withAlpha (0.5f));
        g.drawLine ({ toPixel (0, 0), toPixel (1, 1) }, 1.0f);
    }

    // curve path (sample the mapping)
    juce::Path p;
    const int steps = juce::jmax (16, (int) r.getWidth());
    for (int i = 0; i <= steps; ++i)
    {
        const float x = (float) i / (float) steps;
        const auto pt = toPixel (x, curve.apply (x));
        if (i == 0) p.startNewSubPath (pt);
        else        p.lineTo (pt);
    }

    g.setColour (curveColour);
    g.strokePath (p, juce::PathStrokeType (interactive ? 2.2f : 1.6f,
                                           juce::PathStrokeType::curved));

    // filled area under curve (subtle)
    juce::Path fill = p;
    fill.lineTo (toPixel (1, 0));
    fill.lineTo (toPixel (0, 0));
    fill.closeSubPath();
    g.setColour (curveColour.withAlpha (0.10f));
    g.fillPath (fill);

    // live input marker
    if (liveInput >= 0.0f)
    {
        const auto pt = toPixel (liveInput, curve.apply (liveInput));
        g.setColour (theme::glow);
        g.fillEllipse (juce::Rectangle<float> (6, 6).withCentre (pt));
    }

    // anchor points (interactive only)
    if (interactive)
    {
        for (auto& pt : curve.getPoints())
        {
            const auto c = toPixel (pt.x, pt.y);
            g.setColour (theme::bg);
            g.fillEllipse (juce::Rectangle<float> (11, 11).withCentre (c));
            g.setColour (theme::accent2);
            g.fillEllipse (juce::Rectangle<float> (7, 7).withCentre (c));
        }

        if (curveIsFlat (curve))
        {
            const int vel = juce::jlimit (1, 127, juce::roundToInt (curve.getPoints()[0].y * 127.0f));
            g.setColour (theme::glow);
            g.setFont (juce::Font (12.0f, juce::Font::bold));
            g.drawText ("Fixed velocity: " + juce::String (vel),
                        getLocalBounds().reduced (16, 8), juce::Justification::topRight, false);
        }
    }
}

//==============================================================================
void CurveEditor::mouseDown (const juce::MouseEvent& e)
{
    if (! interactive) return;

    dragPoint = dragSegment = -1;
    const auto px = e.position;

    dragPoint = hitPoint (px);
    if (dragPoint >= 0)
        return;

    const auto v = toValue (px);
    dragSegment = hitSegment (v.x);
    if (dragSegment >= 0)
    {
        dragStartTension = curve.getPoints()[(size_t) dragSegment].tension;
        dragStartPx = px;
    }
}

void CurveEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (! interactive) return;
    auto& pts = curve.getPoints();

    if (dragPoint >= 0)
    {
        auto v = toValue (e.position);

        // Flat (fixed-velocity) line: move as a whole so it stays horizontal.
        if (curveIsFlat (curve))
        {
            pts[0].y = pts[1].y = v.y;
            notify();
            return;
        }

        auto& p = pts[(size_t) dragPoint];

        const bool isFirst = dragPoint == 0;
        const bool isLast  = dragPoint == (int) pts.size() - 1;

        if (! isFirst && ! isLast)
        {
            const float lo = pts[(size_t) dragPoint - 1].x + 0.01f;
            const float hi = pts[(size_t) dragPoint + 1].x - 0.01f;
            p.x = juce::jlimit (lo, hi, v.x);
        }
        else
        {
            p.x = isFirst ? 0.0f : 1.0f; // endpoints locked in x
        }
        p.y = v.y;
        notify();
    }
    else if (dragSegment >= 0)
    {
        const float dy = e.position.y - dragStartPx.y;      // down = positive
        // Dragging up should bulge the segment up (negative tension in our shaping).
        float tension = dragStartTension + dy / 90.0f;
        pts[(size_t) dragSegment].tension = juce::jlimit (-1.0f, 1.0f, tension);
        if (onChange) onChange (curve);
        repaint();
    }
}

void CurveEditor::mouseUp (const juce::MouseEvent&)
{
    dragPoint = dragSegment = -1;
}

void CurveEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! interactive) return;

    const int hit = hitPoint (e.position);
    auto& pts = curve.getPoints();

    if (hit > 0 && hit < (int) pts.size() - 1)
    {
        pts.erase (pts.begin() + hit); // remove interior point
        notify();
        return;
    }
    if (hit >= 0)
        return; // don't remove endpoints

    const auto v = toValue (e.position);
    curve.getPoints().push_back ({ v.x, v.y, 0.0f });
    notify();
}

//==============================================================================
CurveEditorPopup::CurveEditorPopup (const juce::String& title, bool showLinks, int numLinks)
    : hasLinks (showLinks)
{
    heading.setText (title, juce::dontSendNotification);
    heading.setFont (juce::Font (13.0f, juce::Font::bold));
    heading.setColour (juce::Label::textColourId, theme::accent);
    addAndMakeVisible (heading);

    addAndMakeVisible (editor);
    editor.onChange = [this] (const VelocityCurve& c)
    {
        setActiveLink (-1);           // a direct edit unlinks
        if (onEdit) onEdit (c);
    };

    addAndMakeVisible (flatBtn);
    flatBtn.setTooltip ("Flatten to a horizontal line (fixed output velocity) - then drag it up/down");
    flatBtn.onClick = [this] { editor.flatten(); };

    addAndMakeVisible (copyBtn);
    copyBtn.onClick = [this]
    {
        juce::PopupMenu menu;
        menu.addSectionHeader ("Copy this curve to:");
        for (int i = 0; i < 8; ++i)
        {
            juce::PopupMenu::Item it (juce::String ("Global ")
                + juce::String::charToString ((juce_wchar) ('A' + i)));
            it.itemID = i + 1;
            it.colour = theme::globalCurveColour (i);
            menu.addItem (it);
        }
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (copyBtn),
            [this] (int r) { if (r > 0 && onCopyToGlobal) onCopyToGlobal (r - 1); });
    };

    if (hasLinks)
    {
        linkLabel.setText ("Link to global:", juce::dontSendNotification);
        linkLabel.setFont (juce::Font (11.0f));
        linkLabel.setColour (juce::Label::textColourId, theme::textDim);
        addAndMakeVisible (linkLabel);

        for (int i = 0; i < numLinks; ++i)
        {
            auto* b = linkButtons.add (new juce::TextButton (
                juce::String::charToString ((juce_wchar) ('A' + i))));
            b->setClickingTogglesState (true);
            b->setRadioGroupId (7001);
            b->getProperties().set ("btnColour", (juce::int64) theme::globalCurveColour (i).getARGB());
            b->setColour (juce::TextButton::textColourOffId, theme::textDim);
            b->setColour (juce::TextButton::textColourOnId, juce::Colours::white);
            b->onClick = [this, i] { if (onLink) onLink (i); };
            addAndMakeVisible (b);
        }
    }
}

void CurveEditorPopup::setActiveLink (int idx)
{
    for (int i = 0; i < linkButtons.size(); ++i)
        linkButtons[i]->setToggleState (i == idx, juce::dontSendNotification);
}

void CurveEditorPopup::resized()
{
    auto r = getLocalBounds().reduced (10);
    auto top = r.removeFromTop (22);
    copyBtn.setBounds (top.removeFromRight (120).reduced (0, 1));
    top.removeFromRight (6);
    flatBtn.setBounds (top.removeFromRight (48).reduced (0, 1));
    heading.setBounds (top);

    if (hasLinks)
    {
        auto bar = r.removeFromBottom (26);
        linkLabel.setBounds (bar.removeFromLeft (92));
        const int n = linkButtons.size();
        if (n > 0)
        {
            const int w = bar.getWidth() / n;
            for (int i = 0; i < n; ++i)
                linkButtons[i]->setBounds (bar.removeFromLeft (i == n - 1 ? bar.getWidth() : w).reduced (2, 0));
        }
        r.removeFromBottom (6);
    }

    editor.setBounds (r);
}

void CurveEditorPopup::paint (juce::Graphics& g)
{
    g.fillAll (theme::bg);
}
