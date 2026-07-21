#pragma once

#include <JuceHeader.h>
#include "MidiMapperTypes.h"
#include "CurveEditor.h"
#include "Field.h"

class MidiMapperProcessor;

//==============================================================================
struct RowLayout
{
    juce::Rectangle<int> accent, handle, enable, label, learn, srcNote, srcCh,
                         velMin, velMax, invert, curve, arrow, destNote, offset,
                         destCh, debounce, del;
};

//==============================================================================
class MappingRowComponent : public juce::Component
{
public:
    MappingRowComponent (MidiMapperProcessor& p, int mappingId);

    /** Column layout shared by rows and the header. */
    static RowLayout computeLayout (juce::Rectangle<int> r);

    /** Polls runtime hit state and advances the glow envelope. Returns true if it repainted. */
    void tick (float dtSeconds);

    int getMappingId() const noexcept { return id; }

    void setLearnArmed (bool armed); // highlight + toggle the learn button
    void refresh() { pull(); }        // reload widget values from the model
    void setDragActive (bool active) { dragActive = active; repaint(); }

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override; // opens the curve editor from the thumb

    std::function<void (int)> onDelete;         // passes mapping id
    std::function<void (int)> onDuplicate;      // passes mapping id
    std::function<void (int, bool)> onLearn;    // (mapping id, armed)
    std::function<void (const juce::MouseEvent&)> onDragStart;
    std::function<void (const juce::MouseEvent&)> onDragMove;
    std::function<void()> onDragEnd;

private:
    mm::Mapping* find() const;       // look up by id in the model (message thread)
    void pull();                     // load widget values from the model
    void refreshThumb();             // update thumbnail curve + link colour
    void updateOffsetEnabled();      // grey the offset field unless OUT NOTE = Src
    void openCurveEditor();
    void openLabelEditor();          // pop-up text editor (owns keyboard focus)
    void showContextMenu();

    MidiMapperProcessor& proc;
    int id;
    int rowIndex = 0;

    Field label, srcNote, srcCh, velMin, velMax, destNote, offset, destCh, debounce;
    std::unique_ptr<CurveEditor> thumb;
    juce::TextButton enableBtn;
    juce::TextButton learnBtn { "L" };
    juce::TextButton invertBtn { "INV" };
    juce::TextButton deleteBtn { "x" };

    std::shared_ptr<mm::RuntimeState> rt;
    uint32_t prevStamp = 0;
    float glow = 0.0f;
    bool dragActive = false;
    bool draggingHandle = false;

    friend class MidiMapperEditor;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MappingRowComponent)
};
