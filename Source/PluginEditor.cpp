#include "PluginEditor.h"

using namespace mm;

//==============================================================================
void MidiMapperEditor::HeaderStrip::paint (juce::Graphics& g)
{
    g.fillAll (theme::bg);

    auto L = MappingRowComponent::computeLayout (getLocalBounds());
    g.setColour (theme::textDim);
    g.setFont (juce::Font (10.5f, juce::Font::bold));

    auto lab = [&g] (juce::Rectangle<int> r, const char* t)
    { g.drawText (t, r, juce::Justification::centred, false); };

    g.drawText ("LABEL", L.label, juce::Justification::centredLeft, false);
    lab (L.learn,   "LRN");
    lab (L.srcNote, "IN NOTE");
    lab (L.srcCh,   "CH");
    lab (L.velMin,  "MIN");
    lab (L.velMax,  "MAX");
    lab (L.invert,  "INV");
    lab (L.curve,   "CURVE");
    lab (L.destNote,"OUT NOTE");
    lab (L.offset,  "OFF");
    lab (L.destCh,  "CH");
    lab (L.debounce,"DEB ms");

    g.setColour (theme::line);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
}

//==============================================================================
MidiMapperEditor::GlobalCurveCell::GlobalCurveCell()
{
    thumb.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (thumb);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setRepaintsOnMouseActivity (true);
}

void MidiMapperEditor::GlobalCurveCell::resized()
{
    thumb.setBounds (getLocalBounds().reduced (2));
}

void MidiMapperEditor::GlobalCurveCell::paintOverChildren (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (colour.withAlpha (isMouseOver() ? 0.95f : 0.6f));
    g.drawRoundedRectangle (r, 4.0f, isMouseOver() ? 1.6f : 1.0f);

    g.setColour (colour);
    g.setFont (juce::Font (10.0f, juce::Font::bold));
    g.drawText (letter, getLocalBounds().reduced (4, 3), juce::Justification::bottomRight, false);
}

void MidiMapperEditor::GlobalCurveCell::mouseUp (const juce::MouseEvent& e)
{
    if (onClick && ! e.mouseWasDraggedSinceMouseDown())
        onClick();
}

void MidiMapperEditor::RowsHolder::resized()
{
    const int h = 30;
    int y = 0;
    for (auto& r : rows)
    {
        r->setBounds (0, y, getWidth(), h);
        y += h;
    }
}

//==============================================================================
MidiMapperEditor::MidiMapperEditor (MidiMapperProcessor& p)
    : juce::AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lnf);

    title.setFont (juce::Font (18.0f, juce::Font::bold));
    title.setColour (juce::Label::textColourId, theme::accent);
    addAndMakeVisible (title);

    version.setText ("v" + juce::String (JucePlugin_VersionString), juce::dontSendNotification);
    version.setFont (juce::Font (11.0f));
    version.setColour (juce::Label::textColourId, theme::textDim);
    version.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (version);

    addBtn.getProperties().set ("accent2", false);
    addAndMakeVisible (addBtn);
    addBtn.onClick = [this] { addRow(); };

    learnBtn.setClickingTogglesState (true);
    learnBtn.getProperties().set ("accent2", false);
    addAndMakeVisible (learnBtn);
    learnBtn.onClick = [this] { setGlobalLearn (learnBtn.getToggleState()); };

    fileBtn.getProperties().set ("accent2", true);
    addAndMakeVisible (fileBtn);
    fileBtn.onClick = [this] { showFileMenu(); };

    panicBtn.getProperties().set ("btnColour", (juce::int64) theme::danger.getARGB());
    addAndMakeVisible (panicBtn);
    panicBtn.onClick = [this] { proc.panic(); };
    panicBtn.setTooltip ("All notes off / release everything");

    addAndMakeVisible (passBtn);
    passBtn.setColour (juce::ToggleButton::textColourId, theme::textDim);
    passBtn.setColour (juce::ToggleButton::tickColourId, theme::accent);
    passBtn.setToggleState (proc.getPassThrough(), juce::dontSendNotification);
    passBtn.onClick = [this] { proc.setPassThrough (passBtn.getToggleState()); };

    globalLabel.setFont (juce::Font (10.5f, juce::Font::bold));
    globalLabel.setColour (juce::Label::textColourId, theme::textDim);
    globalLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (globalLabel);

    for (int i = 0; i < MidiMapperProcessor::numGlobalCurves; ++i)
    {
        auto* cell = globalCells.add (new GlobalCurveCell());
        cell->letter = MidiMapperProcessor::globalCurveName (i);
        cell->colour = theme::globalCurveColour (i);
        cell->thumb.setCurveColour (cell->colour);
        cell->onClick = [this, i] { openGlobalCurveEditor (i); };
        cell->setTooltip ("Edit global velocity curve " + MidiMapperProcessor::globalCurveName (i));
        addAndMakeVisible (cell);
    }
    refreshGlobalThumbs();

    proc.onGlobalCurvesChanged = [this] { refreshGlobalThumbs(); refreshAllThumbnails(); };

    addAndMakeVisible (header);

    viewport.setViewedComponent (&rowsHolder, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);

    emptyHint.setJustificationType (juce::Justification::centred);
    emptyHint.setColour (juce::Label::textColourId, theme::textDim);
    addAndMakeVisible (emptyHint);

    proc.onModelReloaded = [this] { rebuildRows(); refreshGlobalThumbs(); };

    rebuildRows();
    updateCapturing();
    setResizable (true, true);
    setResizeLimits (860, 220, 2600, 1600);
    setSize (1060, 480);
    startTimerHz (30);
}

MidiMapperEditor::~MidiMapperEditor()
{
    proc.setCapturing (false);
    proc.onModelReloaded = nullptr;
    proc.onGlobalCurvesChanged = nullptr;
    setLookAndFeel (nullptr);
}

//==============================================================================
void MidiMapperEditor::rebuildRows()
{
    rowsHolder.rows.clear();

    int idx = 0;
    for (auto& m : proc.getModel())
    {
        auto row = std::make_unique<MappingRowComponent> (proc, m.id);
        row->rowIndex = idx++;
        row->onDelete = [this] (int id)
        {
            if (armedRowId == id) { armedRowId = -1; updateCapturing(); }
            proc.removeMapping (id);
            rebuildRows();
        };
        row->onLearn = [this] (int id, bool armed) { setRowArmed (armed ? id : -1, armed); };
        row->onDuplicate = [this] (int id)
        {
            const int newId = proc.duplicateMapping (id);
            rebuildRows();
            juce::ignoreUnused (newId);
        };
        auto* rawRow = row.get();
        row->onDragStart = [this, rawRow] (const juce::MouseEvent&) { beginRowDrag (rawRow); };
        row->onDragMove  = [this, rawRow] (const juce::MouseEvent& e) { dragRowTo (rawRow, e); };
        row->onDragEnd   = [this] { endRowDrag(); };
        if (m.id == armedRowId)
            row->setLearnArmed (true);
        rowsHolder.addAndMakeVisible (*row);
        rowsHolder.rows.push_back (std::move (row));
    }

    emptyHint.setVisible (rowsHolder.rows.empty());
    resized();
    rowsHolder.resized(); // force row layout even if the holder size did not change
}

void MidiMapperEditor::addRow()
{
    proc.addMapping();
    rebuildRows();
    // scroll to bottom to reveal the new row
    viewport.setViewPosition (0, juce::jmax (0, rowsHolder.getHeight() - viewport.getHeight()));
}

//==============================================================================
void MidiMapperEditor::exportReaperMap()
{
    chooser = std::make_unique<juce::FileChooser> (
        "Export Reaper note-name map",
        juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
            .getChildFile ("MidiMapperEvo.txt"),
        "*.txt");

    const auto flags = juce::FileBrowserComponent::saveMode
                     | juce::FileBrowserComponent::canSelectFiles
                     | juce::FileBrowserComponent::warnAboutOverwriting;

    chooser->launchAsync (flags, [this] (const juce::FileChooser& fc)
    {
        const auto file = fc.getResult();
        if (file == juce::File()) return;
        file.replaceWithText (proc.buildReaperNoteNames (false));
    });
}

//==============================================================================
void MidiMapperEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::bg);

    g.setColour (theme::panel);
    g.fillRect (getLocalBounds().removeFromTop (48 + globalBarHeight));
    g.setColour (theme::line);
    g.drawHorizontalLine (48, 0.0f, (float) getWidth());
    g.drawHorizontalLine (48 + globalBarHeight, 0.0f, (float) getWidth());
}

void MidiMapperEditor::resized()
{
    auto r = getLocalBounds();

    auto top = r.removeFromTop (48).reduced (12, 8);
    title.setBounds (top.removeFromLeft (196));
    version.setBounds (top.removeFromLeft (48));
    passBtn.setBounds (top.removeFromRight (128).reduced (0, 4));
    top.removeFromRight (6);
    panicBtn.setBounds (top.removeFromRight (66).reduced (0, 3));
    top.removeFromRight (6);
    learnBtn.setBounds (top.removeFromRight (110).reduced (0, 3));
    top.removeFromRight (6);
    fileBtn.setBounds (top.removeFromRight (62).reduced (0, 3));
    top.removeFromRight (6);
    addBtn.setBounds (top.removeFromRight (72).reduced (0, 3));

    // Global curve bar
    auto bar = r.removeFromTop (globalBarHeight).reduced (12, 4);
    globalLabel.setBounds (bar.removeFromLeft (104));
    for (auto* cell : globalCells)
    {
        cell->setBounds (bar.removeFromLeft (52).reduced (3, 0));
        bar.removeFromLeft (2);
    }

    auto headerArea = r.removeFromTop (22);

    viewport.setBounds (r);

    // Reserve space for the vertical scrollbar if the rows will overflow, and use
    // the same content width for both the rows and the column header so they line up.
    const int totalRowsH = (int) rowsHolder.rows.size() * rowHeight;
    const bool needScroll = totalRowsH > viewport.getHeight();
    const int contentW = viewport.getWidth() - (needScroll ? viewport.getScrollBarThickness() : 0);

    rowsHolder.setSize (contentW, juce::jmax (totalRowsH, viewport.getHeight()));
    header.setBounds (headerArea.withWidth (contentW));

    emptyHint.setBounds (r);
}

//==============================================================================
void MidiMapperEditor::updateCapturing()
{
    proc.setCapturing (globalLearn || armedRowId >= 0);
}

void MidiMapperEditor::setRowArmed (int mappingId, bool /*armed*/)
{
    armedRowId = mappingId;
    // reflect the armed state on every row (only the armed one lights up)
    for (auto& r : rowsHolder.rows)
        r->setLearnArmed (r->getMappingId() == armedRowId);
    updateCapturing();
}

void MidiMapperEditor::setGlobalLearn (bool on)
{
    globalLearn = on;
    learnBtn.setToggleState (on, juce::dontSendNotification);
    learnBtn.setButtonText (on ? "Stop learning" : "Learn notes");
    updateCapturing();
}

void MidiMapperEditor::drainLearnedNotes()
{
    int note = 0, chan = 1;
    bool structuralChange = false;

    while (proc.popLearned (note, chan))
    {
        if (armedRowId >= 0)
        {
            for (auto& m : proc.getModel())
                if (m.id == armedRowId) { m.srcNote = note; m.srcChannel = chan; }
            proc.commit();

            for (auto& r : rowsHolder.rows)
                if (r->getMappingId() == armedRowId) { r->refresh(); r->setLearnArmed (false); }

            armedRowId = -1;
            updateCapturing();
        }
        else if (globalLearn)
        {
            bool exists = false;
            for (auto& m : proc.getModel())
                if (m.srcNote == note && m.srcChannel == chan) { exists = true; break; }

            if (! exists)
            {
                const int id = proc.addMapping();
                for (auto& m : proc.getModel())
                    if (m.id == id)
                    {
                        m.srcNote    = note;
                        m.srcChannel = chan;
                        m.destNote   = note;   // sensible default: passthrough note
                        m.label      = mm::notes::name (note);
                    }
                proc.commit();
                structuralChange = true;
            }
        }
    }

    if (structuralChange)
    {
        rebuildRows();
        viewport.setViewPosition (0, juce::jmax (0, rowsHolder.getHeight() - viewport.getHeight()));
    }
}

void MidiMapperEditor::refreshAllThumbnails()
{
    for (auto& r : rowsHolder.rows)
        r->refresh();
}

void MidiMapperEditor::refreshGlobalThumbs()
{
    for (int i = 0; i < globalCells.size(); ++i)
        globalCells[i]->thumb.setCurve (proc.getGlobalCurve (i));
}

void MidiMapperEditor::openGlobalCurveEditor (int index)
{
    auto popup = std::make_unique<CurveEditorPopup> (
        "Global curve " + MidiMapperProcessor::globalCurveName (index), false, 0);
    popup->setSize (404, 336);
    popup->setCurve (proc.getGlobalCurve (index));
    popup->setCurveColour (theme::globalCurveColour (index));

    auto* raw = popup.get();
    popup->onEdit = [this, index] (const mm::VelocityCurve& c)
    {
        proc.setGlobalCurve (index, c);   // re-applies to all linked rows + refreshes UI
    };
    popup->onCopyToGlobal = [this, raw] (int idx)
    {
        proc.setGlobalCurve (idx, raw->getCurve());
    };

    if (auto* cell = globalCells[index])
        juce::CallOutBox::launchAsynchronously (std::move (popup),
            cell->getScreenBounds(), nullptr);
}

//==============================================================================
int MidiMapperEditor::indexOfRow (MappingRowComponent* row) const
{
    for (int i = 0; i < (int) rowsHolder.rows.size(); ++i)
        if (rowsHolder.rows[(size_t) i].get() == row) return i;
    return -1;
}

void MidiMapperEditor::layoutRowsExcept (MappingRowComponent* dragged)
{
    for (int i = 0; i < (int) rowsHolder.rows.size(); ++i)
    {
        auto* r = rowsHolder.rows[(size_t) i].get();
        r->rowIndex = i;
        if (r != dragged)
            r->setBounds (0, i * rowHeight, rowsHolder.getWidth(), rowHeight);
        r->repaint();
    }
}

void MidiMapperEditor::beginRowDrag (MappingRowComponent* row)
{
    dragFromIndex = indexOfRow (row);
    row->setDragActive (true);
    row->toFront (false);
}

void MidiMapperEditor::dragRowTo (MappingRowComponent* row, const juce::MouseEvent& e)
{
    if (dragFromIndex < 0) return;
    const int n = (int) rowsHolder.rows.size();
    const int y = (int) e.getEventRelativeTo (&rowsHolder).position.getY();

    // dragged row follows the mouse vertically
    const int top = juce::jlimit (0, (n - 1) * rowHeight, y - rowHeight / 2);
    row->setBounds (0, top, rowsHolder.getWidth(), rowHeight);

    const int target = juce::jlimit (0, n - 1, (top + rowHeight / 2) / rowHeight);
    if (target != dragFromIndex)
    {
        auto ptr = std::move (rowsHolder.rows[(size_t) dragFromIndex]);
        rowsHolder.rows.erase (rowsHolder.rows.begin() + dragFromIndex);
        rowsHolder.rows.insert (rowsHolder.rows.begin() + target, std::move (ptr));
        dragFromIndex = target;
        layoutRowsExcept (row);
    }
}

void MidiMapperEditor::endRowDrag()
{
    if (dragFromIndex < 0) return;

    // Reorder the model to match the on-screen order, then republish.
    std::vector<int> ids;
    for (auto& r : rowsHolder.rows) ids.push_back (r->getMappingId());

    auto& model = proc.getModel();
    for (int i = 0; i < (int) ids.size(); ++i)
        for (int j = i; j < (int) model.size(); ++j)
            if (model[(size_t) j].id == ids[(size_t) i])
            {
                std::swap (model[(size_t) i], model[(size_t) j]);
                break;
            }
    proc.commit();

    dragFromIndex = -1;
    rebuildRows();
}

//==============================================================================
void MidiMapperEditor::showFileMenu()
{
    juce::PopupMenu menu;
    menu.addItem (1, "New (clear all rows)");
    menu.addSeparator();
    menu.addItem (2, "Save preset...");
    menu.addItem (3, "Load preset...");
    menu.addSeparator();
    menu.addItem (4, "Import Reaper note map...");
    menu.addItem (5, "Export Reaper note map...");

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (fileBtn),
        [this] (int r)
        {
            switch (r)
            {
                case 1:
                    juce::NativeMessageBox::showYesNoBox (juce::AlertWindow::WarningIcon,
                        "Clear all rows?", "This removes every mapping. Global curves are kept.",
                        nullptr, juce::ModalCallbackFunction::create ([this] (int keep)
                        {
                            if (keep == 1) { proc.clearAll(); rebuildRows(); }
                        }));
                    break;
                case 2: savePreset(); break;
                case 3: loadPreset(); break;
                case 4: importReaperMap(); break;
                case 5: exportReaperMap(); break;
                default: break;
            }
        });
}

void MidiMapperEditor::savePreset()
{
    chooser = std::make_unique<juce::FileChooser> ("Save preset",
        juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
            .getChildFile ("MidiNotesMapper.mmap"), "*.mmap");

    chooser->launchAsync (juce::FileBrowserComponent::saveMode
                        | juce::FileBrowserComponent::canSelectFiles
                        | juce::FileBrowserComponent::warnAboutOverwriting,
        [this] (const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();
            if (file == juce::File()) return;
            juce::MemoryBlock mb;
            proc.getStateInformation (mb);
            file.replaceWithData (mb.getData(), mb.getSize());
        });
}

void MidiMapperEditor::loadPreset()
{
    chooser = std::make_unique<juce::FileChooser> ("Load preset",
        juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.mmap");

    chooser->launchAsync (juce::FileBrowserComponent::openMode
                        | juce::FileBrowserComponent::canSelectFiles,
        [this] (const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();
            if (file == juce::File() || ! file.existsAsFile()) return;
            juce::MemoryBlock mb;
            if (file.loadFileAsData (mb))
                proc.setStateInformation (mb.getData(), (int) mb.getSize()); // triggers rebuild
        });
}

void MidiMapperEditor::importReaperMap()
{
    chooser = std::make_unique<juce::FileChooser> ("Import Reaper note map",
        juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.txt");

    chooser->launchAsync (juce::FileBrowserComponent::openMode
                        | juce::FileBrowserComponent::canSelectFiles,
        [this] (const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();
            if (file == juce::File() || ! file.existsAsFile()) return;

            auto lines = juce::StringArray::fromLines (file.loadFileAsString());
            int added = 0;
            for (auto raw : lines)
            {
                auto line = raw.trim();
                if (line.isEmpty() || line.startsWith ("#")) continue;

                auto tok = juce::StringArray::fromTokens (line, " \t", "");
                tok.removeEmptyStrings();
                if (tok.size() < 2 || ! tok[0].containsOnly ("0123456789")) continue;

                const int note = juce::jlimit (0, 127, tok[0].getIntValue());
                int idx = 1, chan = 0; // 0 = all
                if (tok.size() >= 3 && tok[1].containsOnly ("0123456789")
                    && tok[1].getIntValue() >= 0 && tok[1].getIntValue() <= 15)
                {
                    chan = tok[1].getIntValue() + 1;
                    idx = 2;
                }
                juce::StringArray nameParts;
                for (int i = idx; i < tok.size(); ++i) nameParts.add (tok[i]);

                const int id = proc.addMapping();
                for (auto& m : proc.getModel())
                    if (m.id == id)
                    {
                        m.srcNote     = note;
                        m.destNote    = note;
                        m.srcChannel  = chan;
                        m.destChannel = chan == 0 ? 1 : chan;
                        m.label       = nameParts.joinIntoString (" ");
                    }
                ++added;
            }
            proc.commit();
            rebuildRows();
            juce::ignoreUnused (added);
        });
}

//==============================================================================
void MidiMapperEditor::timerCallback()
{
    drainLearnedNotes();

    const float dt = 1.0f / 30.0f;
    for (auto& r : rowsHolder.rows)
        r->tick (dt);
}
