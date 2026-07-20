#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "MappingRowComponent.h"
#include "Theme.h"

//==============================================================================
class MidiMapperEditor : public juce::AudioProcessorEditor,
                         private juce::Timer
{
public:
    explicit MidiMapperEditor (MidiMapperProcessor&);
    ~MidiMapperEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void rebuildRows();       // recreate row components from the model
    void addRow();
    void exportReaperMap();
    void setRowArmed (int mappingId, bool armed);  // per-row MIDI learn
    void setGlobalLearn (bool on);
    void updateCapturing();
    void drainLearnedNotes();
    void openGlobalCurveEditor (int index);
    void refreshAllThumbnails();

    // Row drag-reorder
    void beginRowDrag (MappingRowComponent* row);
    void dragRowTo (MappingRowComponent* row, const juce::MouseEvent& e);
    void endRowDrag();
    int  indexOfRow (MappingRowComponent* row) const;
    void layoutRowsExcept (MappingRowComponent* dragged);

    // File menu
    void showFileMenu();
    void savePreset();
    void loadPreset();
    void importReaperMap();

    MidiMapperProcessor& proc;
    mm::theme::LookAndFeel lnf;

    int  armedRowId  = -1;    // row awaiting a learned note (-1 = none)
    bool globalLearn = false;
    int  dragFromIndex = -1;  // row index being dragged (-1 = none)

    // Header
    juce::Label   title { {}, "MIDI NOTES MAPPER" };
    juce::Label   version;
    juce::TextButton fileBtn { "File" };
    juce::TextButton addBtn { "+ Add" };
    juce::TextButton learnBtn { "Learn notes" };
    juce::TextButton panicBtn { "Panic" };
    juce::ToggleButton passBtn { "Pass unmatched" };

    // Global curve bar
    juce::Label globalLabel { {}, "GLOBAL CURVES" };

    /** A clickable, colour-coded thumbnail of one global curve (A..H). */
    struct GlobalCurveCell : juce::Component, public juce::SettableTooltipClient
    {
        GlobalCurveCell();
        void resized() override;
        void paintOverChildren (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;

        CurveEditor thumb { false };
        juce::String letter;
        juce::Colour colour;
        std::function<void()> onClick;
    };
    juce::OwnedArray<GlobalCurveCell> globalCells;
    void refreshGlobalThumbs();

    // Column header strip
    struct HeaderStrip : juce::Component { void paint (juce::Graphics&) override; } header;

    // Scrolling list
    struct RowsHolder : juce::Component
    {
        std::vector<std::unique_ptr<MappingRowComponent>> rows;
        void resized() override;
    } rowsHolder;
    juce::Viewport viewport;

    juce::Label emptyHint { {}, "No mappings yet - click \"+ Add mapping\" to begin." };

    std::unique_ptr<juce::FileChooser> chooser;
    juce::TooltipWindow tooltips { this, 500 };

    static constexpr int rowHeight = 30;
    static constexpr int globalBarHeight = 46;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiMapperEditor)
};
