#include "MappingRowComponent.h"
#include "PluginProcessor.h"
#include "Theme.h"

using namespace mm;

//==============================================================================
/** A tiny text editor shown inside a CallOutBox. Because the CallOutBox is a
    separate top-level (desktop) window, it takes real keyboard focus away from
    the host, so keys the DAW claims globally (notably the spacebar = transport)
    reach the editor instead of triggering playback. Commits on Return or when
    the pop-up closes; Escape discards. */
struct LabelEditorPopup : juce::Component
{
    explicit LabelEditorPopup (const juce::String& initial)
    {
        editor.setMultiLine (false, false);
        editor.setReturnKeyStartsNewLine (false);
        editor.setSelectAllWhenFocused (true);
        editor.setColour (juce::TextEditor::backgroundColourId, theme::fieldEdit);
        editor.setColour (juce::TextEditor::textColourId,       theme::text);
        editor.setColour (juce::TextEditor::highlightColourId,  theme::accent.withAlpha (0.4f));
        editor.setColour (juce::TextEditor::outlineColourId,    juce::Colours::transparentBlack);
        editor.setColour (juce::TextEditor::focusedOutlineColourId, theme::accent);
        editor.setFont (juce::Font (13.0f));
        editor.setText (initial, false);
        editor.onReturnKey = [this] { commit(); dismiss(); };
        editor.onEscapeKey = [this] { committed = true; dismiss(); }; // discard
        editor.onFocusLost = [this] { commit(); dismiss(); };
        addAndMakeVisible (editor);
        setWantsKeyboardFocus (true);
    }

    ~LabelEditorPopup() override { commit(); } // last-chance commit if closed some other way

    void resized() override { editor.setBounds (getLocalBounds().reduced (2)); }

    void visibilityChanged() override
    {
        if (isShowing())
            editor.grabKeyboardFocus();
    }

    void commit()
    {
        if (committed) return;
        committed = true;
        if (onCommit) onCommit (editor.getText().trim());
    }

    void dismiss()
    {
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
            box->dismiss();
    }

    juce::TextEditor editor;
    std::function<void (const juce::String&)> onCommit;
    bool committed = false;
};

//==============================================================================
RowLayout MappingRowComponent::computeLayout (juce::Rectangle<int> r)
{
    const int gap = 4;
    auto take = [&r, gap] (int w) { auto c = r.removeFromLeft (w); r.removeFromLeft (gap); return c; };

    RowLayout L;
    L.accent = r.removeFromLeft (4);  r.removeFromLeft (gap);
    L.handle = r.removeFromLeft (12); r.removeFromLeft (gap);
    L.enable = r.removeFromLeft (20); r.removeFromLeft (gap);
    // reserve fixed columns from the right so the label flexes
    auto rr = r;
    L.del      = rr.removeFromRight (22);            rr.removeFromRight (gap);
    L.debounce = rr.removeFromRight (52);            rr.removeFromRight (gap);
    L.destCh   = rr.removeFromRight (44);            rr.removeFromRight (gap);
    L.offset   = rr.removeFromRight (38);            rr.removeFromRight (gap);
    L.destNote = rr.removeFromRight (56);            rr.removeFromRight (gap);
    L.arrow    = rr.removeFromRight (14);            rr.removeFromRight (gap);
    L.curve    = rr.removeFromRight (54);            rr.removeFromRight (gap);
    L.invert   = rr.removeFromRight (30);            rr.removeFromRight (gap);
    L.velMax   = rr.removeFromRight (40);            rr.removeFromRight (gap);
    L.velMin   = rr.removeFromRight (40);            rr.removeFromRight (gap);
    L.srcCh    = rr.removeFromRight (44);            rr.removeFromRight (gap);
    L.srcNote  = rr.removeFromRight (56);            rr.removeFromRight (gap);
    L.learn    = rr.removeFromRight (24);            rr.removeFromRight (gap);
    L.label    = rr;                                 // remaining flexes
    juce::ignoreUnused (take);
    return L;
}

//==============================================================================
MappingRowComponent::MappingRowComponent (MidiMapperProcessor& p, int mappingId)
    : proc (p), id (mappingId)
{
    auto noteFmt   = [] (int v) { return notes::name (v); };
    auto noteParse = [] (const juce::String& s) { const int n = notes::parse (s); return n < 0 ? 60 : n; };

    for (auto* f : { &label, &srcNote, &srcCh, &velMin, &velMax, &destNote, &offset, &destCh, &debounce })
        addAndMakeVisible (f);

    // Label is free text (no value scrubbing). Editing happens in a pop-up
    // (see openLabelEditor) rather than in-place, so the editor lives in its own
    // desktop window and can capture keys the DAW claims globally (e.g. space).
    label.scrubEnabled = false;
    label.setEditable (false, false, false);
    label.setMouseCursor (juce::MouseCursor::IBeamCursor);
    label.setJustificationType (juce::Justification::centredLeft);
    label.setColour (juce::Label::backgroundColourId, theme::field);
    label.onValue = nullptr;
    label.format  = [] (int v) { return juce::String (v); };
    label.setInterceptsMouseClicks (true, false);
    label.addMouseListener (this, false);

    srcNote.format = noteFmt;  srcNote.parse = noteParse;  srcNote.minV = 0; srcNote.maxV = 127;

    // Destination note: -1 == "Src" (use the incoming note)
    destNote.minV = -1; destNote.maxV = 127;
    destNote.format = [] (int v) { return v < 0 ? juce::String ("Src") : notes::name (v); };
    destNote.parse  = [] (const juce::String& s)
    {
        if (s.trim().startsWithIgnoreCase ("s")) return -1;
        const int n = notes::parse (s);
        return n < 0 ? 60 : n;
    };

    srcCh.minV = 0;  srcCh.maxV = 16;
    srcCh.format = [] (int v) { return v == 0 ? juce::String ("All") : juce::String (v); };
    srcCh.parse  = [] (const juce::String& s)
    {
        return s.trim().equalsIgnoreCase ("all") || s.trim().equalsIgnoreCase ("any")
                 ? 0 : s.getIntValue();
    };

    // Destination channel: 0 == "Src" (use the incoming channel)
    destCh.minV = 0; destCh.maxV = 16;
    destCh.format = [] (int v) { return v == 0 ? juce::String ("Src") : juce::String (v); };
    destCh.parse  = [] (const juce::String& s)
    {
        return s.trim().startsWithIgnoreCase ("s") ? 0 : s.getIntValue();
    };

    velMin.minV = 0; velMin.maxV = 127;
    velMax.minV = 0; velMax.maxV = 127;

    debounce.minV = 0; debounce.maxV = 5000; debounce.step = 5;
    debounce.format = [] (int v) { return juce::String (v); };

    // Transpose offset (only used when OUT NOTE == Src)
    offset.minV = -48; offset.maxV = 48;
    offset.format = [] (int v) { return (v > 0 ? "+" : "") + juce::String (v); };
    offset.setTooltip ("Semitone offset added to the incoming note (applies when OUT NOTE = Src)");

    srcNote.onValue  = [this] (int v) { if (auto* m = find()) { m->srcNote = v; proc.commit(); } };
    destNote.onValue = [this] (int v) { if (auto* m = find()) { m->destNote = v; proc.commit(); } updateOffsetEnabled(); };
    srcCh.onValue    = [this] (int v) { if (auto* m = find()) { m->srcChannel = v; proc.commit(); } };
    destCh.onValue   = [this] (int v) { if (auto* m = find()) { m->destChannel = v; proc.commit(); } };
    debounce.onValue = [this] (int v) { if (auto* m = find()) { m->debounceMs = (double) v; proc.commit(); } };
    offset.onValue   = [this] (int v) { if (auto* m = find()) { m->transpose = v; proc.commit(); } };

    velMin.onValue = [this] (int v)
    {
        if (auto* m = find()) { m->velMin = v; if (m->velMax < v) { m->velMax = v; velMax.setValue (v); } proc.commit(); }
    };
    velMax.onValue = [this] (int v)
    {
        if (auto* m = find()) { m->velMax = v; if (m->velMin > v) { m->velMin = v; velMin.setValue (v); } proc.commit(); }
    };

    thumb = std::make_unique<CurveEditor> (false);
    addAndMakeVisible (*thumb);
    thumb->setInterceptsMouseClicks (true, false);
    thumb->addMouseListener (this, false);

    addAndMakeVisible (learnBtn);
    learnBtn.setClickingTogglesState (true);
    learnBtn.setColour (juce::TextButton::buttonColourId, theme::field);
    learnBtn.setColour (juce::TextButton::buttonOnColourId, theme::glow);
    learnBtn.setColour (juce::TextButton::textColourOffId, theme::textDim);
    learnBtn.setColour (juce::TextButton::textColourOnId, theme::bg);
    learnBtn.setTooltip ("MIDI learn: arm, then play a note to set this row's IN note + channel");
    learnBtn.onClick = [this] { if (onLearn) onLearn (id, learnBtn.getToggleState()); };

    addAndMakeVisible (invertBtn);
    invertBtn.setClickingTogglesState (true);
    invertBtn.setColour (juce::TextButton::buttonColourId, theme::field);
    invertBtn.setColour (juce::TextButton::buttonOnColourId, theme::accent2);
    invertBtn.setColour (juce::TextButton::textColourOffId, theme::textDim);
    invertBtn.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    invertBtn.setTooltip ("Invert velocity gate: trigger only when velocity is OUTSIDE the min-max range");
    invertBtn.onClick = [this]
    {
        if (auto* m = find()) { m->invertVel = invertBtn.getToggleState(); proc.commit(); }
    };

    addAndMakeVisible (enableBtn);
    enableBtn.setClickingTogglesState (true);
    enableBtn.getProperties().set ("btnColour", (juce::int64) juce::Colour (0xff2fa877).getARGB());
    enableBtn.setTooltip ("Enable / mute this row");
    enableBtn.onClick = [this]
    {
        if (auto* m = find()) { m->enabled = enableBtn.getToggleState(); proc.commit(); }
        repaint();
    };

    addAndMakeVisible (deleteBtn);
    deleteBtn.setColour (juce::TextButton::textColourOffId, theme::danger);
    deleteBtn.onClick = [this] { if (onDelete) onDelete (id); };
    deleteBtn.setTooltip ("Delete this mapping  (right-click row for more)");

    if (auto* m = find())
        rt = m->rt;

    pull();
}

void MappingRowComponent::updateOffsetEnabled()
{
    auto* m = find();
    offset.setEnabled (m != nullptr && m->destNote < 0);
    offset.setAlpha (offset.isEnabled() ? 1.0f : 0.4f);
}

void MappingRowComponent::showContextMenu()
{
    juce::PopupMenu menu;
    menu.addItem (1, "Duplicate row");
    if (auto* m = find())
        menu.addItem (2, m->enabled ? "Mute row" : "Un-mute row");
    menu.addSeparator();
    menu.addItem (3, "Delete row");

    juce::Component::SafePointer<MappingRowComponent> self (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
        [self] (int r)
        {
            if (self == nullptr) return;
            if (r == 1 && self->onDuplicate) self->onDuplicate (self->id);
            else if (r == 2) { if (auto* m = self->find()) { m->enabled = ! m->enabled; self->proc.commit(); } self->pull(); }
            else if (r == 3 && self->onDelete) self->onDelete (self->id);
        });
}

//==============================================================================
Mapping* MappingRowComponent::find() const
{
    for (auto& m : proc.getModel())
        if (m.id == id) return &m;
    return nullptr;
}

void MappingRowComponent::setLearnArmed (bool armed)
{
    learnBtn.setToggleState (armed, juce::dontSendNotification);
    learnBtn.setButtonText (armed ? juce::String (juce::CharPointer_UTF8 ("\xe2\x97\x8f")) : "L");
}

void MappingRowComponent::pull()
{
    auto* m = find();
    if (m == nullptr) return;

    label.setText (m->label, juce::dontSendNotification);
    srcNote.setValue (m->srcNote);
    srcCh.setValue (m->srcChannel);
    velMin.setValue (m->velMin);
    velMax.setValue (m->velMax);
    destNote.setValue (m->destNote);
    destCh.setValue (m->destChannel);
    offset.setValue (m->transpose);
    debounce.setValue ((int) m->debounceMs);
    invertBtn.setToggleState (m->invertVel, juce::dontSendNotification);
    enableBtn.setToggleState (m->enabled, juce::dontSendNotification);
    updateOffsetEnabled();
    refreshThumb();
}

void MappingRowComponent::refreshThumb()
{
    auto* m = find();
    if (m == nullptr) return;
    thumb->setCurve (m->curve);
    thumb->setCurveColour (m->curveLink >= 0 ? theme::globalCurveColour (m->curveLink)
                                             : theme::curveDefault);
    repaint();
}

//==============================================================================
void MappingRowComponent::openCurveEditor()
{
    auto* m = find();
    if (m == nullptr) return;

    auto popup = std::make_unique<CurveEditorPopup> (
        "Velocity curve", true, MidiMapperProcessor::numGlobalCurves);
    popup->setSize (404, 384);
    popup->setCurve (m->curve);
    popup->setCurveColour (m->curveLink >= 0 ? theme::globalCurveColour (m->curveLink)
                                             : theme::curveDefault);
    popup->setActiveLink (m->curveLink);

    auto* raw = popup.get();
    juce::Component::SafePointer<MappingRowComponent> self (this);

    popup->onEdit = [self, raw] (const VelocityCurve& c)
    {
        if (self == nullptr) return;
        if (auto* mm = self->find()) { mm->curveLink = -1; mm->curve = c; self->proc.commit(); }
        raw->setCurveColour (theme::curveDefault);
        self->refreshThumb();
    };
    popup->onLink = [self, raw] (int idx)
    {
        if (self == nullptr) return;
        if (auto* mm = self->find()) { mm->curveLink = idx; self->proc.commit(); }
        const auto& gc = self->proc.getGlobalCurve (idx);
        raw->setCurve (gc);
        raw->setCurveColour (theme::globalCurveColour (idx));
        raw->setActiveLink (idx);
        self->refreshThumb();
    };
    popup->onCopyToGlobal = [self, raw] (int idx)
    {
        if (self == nullptr) return;
        self->proc.setGlobalCurve (idx, raw->getCurve());   // overwrite the global slot
        if (auto* mm = self->find()) { mm->curveLink = idx; self->proc.commit(); } // link to it
        raw->setCurveColour (theme::globalCurveColour (idx));
        raw->setActiveLink (idx);
        self->refreshThumb();
    };

    juce::CallOutBox::launchAsynchronously (
        std::move (popup),
        localAreaToGlobal (thumb->getBounds()),
        nullptr);
}

//==============================================================================
void MappingRowComponent::openLabelEditor()
{
    auto* m = find();
    if (m == nullptr) return;

    auto popup = std::make_unique<LabelEditorPopup> (m->label);
    popup->setSize (juce::jmax (180, label.getWidth()), 26);

    juce::Component::SafePointer<MappingRowComponent> self (this);
    popup->onCommit = [self] (const juce::String& text)
    {
        if (self == nullptr) return;
        if (auto* mm = self->find()) { mm->label = text; self->proc.commit(); }
        self->label.setText (text, juce::dontSendNotification);
    };

    juce::CallOutBox::launchAsynchronously (
        std::move (popup),
        label.localAreaToGlobal (label.getLocalBounds()),
        nullptr);
}

//==============================================================================
void MappingRowComponent::mouseDown (const juce::MouseEvent& e)
{
    if (e.eventComponent == this && e.mods.isPopupMenu())
    {
        showContextMenu();
        return;
    }

    auto L = computeLayout (getLocalBounds());
    if (e.eventComponent == this && L.handle.contains (e.getPosition()))
    {
        draggingHandle = true;
        if (onDragStart) onDragStart (e);
    }
}

void MappingRowComponent::mouseDrag (const juce::MouseEvent& e)
{
    if (draggingHandle && onDragMove)
        onDragMove (e);
}

void MappingRowComponent::mouseUp (const juce::MouseEvent& e)
{
    if (draggingHandle)
    {
        draggingHandle = false;
        if (onDragEnd) onDragEnd();
        return;
    }
    if (e.eventComponent == thumb.get() && ! e.mouseWasDraggedSinceMouseDown())
        openCurveEditor();
    else if (e.eventComponent == &label && ! e.mods.isPopupMenu()
             && ! e.mouseWasDraggedSinceMouseDown())
        openLabelEditor();
}

void MappingRowComponent::paintOverChildren (juce::Graphics& g)
{
    auto L = computeLayout (getLocalBounds());

    // drag-handle grip dots
    auto h = L.handle.toFloat();
    g.setColour (theme::textDim.withAlpha (0.55f));
    for (int i = 0; i < 3; ++i)
    {
        const float y = h.getCentreY() - 4.0f + i * 4.0f;
        g.fillRect (h.getCentreX() - 3.0f, y, 2.0f, 2.0f);
        g.fillRect (h.getCentreX() + 1.0f, y, 2.0f, 2.0f);
    }

    // dim when muted
    if (auto* m = find())
        if (! m->enabled)
        {
            g.setColour (theme::bg.withAlpha (0.5f));
            g.fillRect (getLocalBounds().withTrimmedLeft (L.enable.getRight()));
        }

    // highlight while being dragged
    if (dragActive)
    {
        g.setColour (theme::accent.withAlpha (0.9f));
        g.drawRect (getLocalBounds(), 2);
    }
}

void MappingRowComponent::tick (float dt)
{
    if (rt != nullptr)
    {
        const uint32_t s = rt->hitStamp.load (std::memory_order_relaxed);
        if (s != prevStamp) { prevStamp = s; glow = 1.0f; }
    }

    if (glow > 0.0f)
    {
        glow = juce::jmax (0.0f, glow - dt * 3.0f); // ~330ms fade
        repaint();
    }
}

//==============================================================================
void MappingRowComponent::paint (juce::Graphics& g)
{
    auto r = getLocalBounds();
    const bool even = (rowIndex % 2) == 0;

    g.setColour (even ? theme::rowA : theme::rowB);
    g.fillRect (r);

    // glow wash
    if (glow > 0.0f)
    {
        g.setColour (theme::glow.withAlpha (0.22f * glow));
        g.fillRect (r);
        g.setColour (theme::glow.withAlpha (0.9f * glow));
        g.fillRect (r.removeFromLeft (4)); // bright accent strip
    }
    else
    {
        g.setColour (theme::accent.withAlpha (0.0f));
    }

    auto L = computeLayout (getLocalBounds());

    // accent strip (idle)
    if (glow <= 0.0f)
    {
        g.setColour (theme::line);
        g.fillRect (L.accent);
    }

    // arrow between src / dest groups
    g.setColour (theme::textDim);
    g.setFont (13.0f);
    g.drawText (juce::String (juce::CharPointer_UTF8 ("\xe2\x86\x92")), L.arrow,
                juce::Justification::centred);

    // global-curve link badge on the thumbnail
    if (auto* m = find())
        if (m->curveLink >= 0)
        {
            g.setColour (theme::globalCurveColour (m->curveLink));
            g.setFont (juce::Font (9.0f, juce::Font::bold));
            g.drawText (juce::String::charToString ((juce_wchar) ('A' + m->curveLink)),
                        L.curve.reduced (3, 1), juce::Justification::topRight, false);
        }

    // bottom separator
    g.setColour (theme::line.withAlpha (0.5f));
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
}

void MappingRowComponent::resized()
{
    auto L = computeLayout (getLocalBounds());
    auto pad = [] (juce::Rectangle<int> b) { return b.reduced (0, 3); };

    enableBtn.setBounds (L.enable.reduced (0, 6));
    label.setBounds (pad (L.label));
    learnBtn.setBounds (L.learn.reduced (0, 4));
    srcNote.setBounds (pad (L.srcNote));
    srcCh.setBounds (pad (L.srcCh));
    velMin.setBounds (pad (L.velMin));
    velMax.setBounds (pad (L.velMax));
    invertBtn.setBounds (L.invert.reduced (0, 4));
    thumb->setBounds (pad (L.curve));
    destNote.setBounds (pad (L.destNote));
    offset.setBounds (pad (L.offset));
    destCh.setBounds (pad (L.destCh));
    debounce.setBounds (pad (L.debounce));
    deleteBtn.setBounds (L.del.reduced (1, 4));
}
