#pragma once

#include <JuceHeader.h>
#include "MidiMapperTypes.h"

//==============================================================================
class MidiMapperProcessor : public juce::AudioProcessor
{
public:
    MidiMapperProcessor();
    ~MidiMapperProcessor() override = default;

    //== AudioProcessor ========================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "MIDI notes mapper"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int sizeInBytes) override;

    //== Model access (message thread) =========================================
    /** The editable model. Mutate on the message thread, then call commit(). */
    mm::MappingList& getModel() noexcept { return model; }

    int  addMapping();                 // returns new id
    int  duplicateMapping (int id);    // returns new id (-1 if not found)
    void removeMapping (int id);
    void moveMapping (int fromIndex, int toIndex);
    void clearAll();
    void commit();                     // publish an immutable snapshot to audio

    //== Global velocity curves (A..H) =========================================
    static constexpr int numGlobalCurves = 8;
    const mm::VelocityCurve& getGlobalCurve (int i) const { return globalCurves[i]; }
    /** Updates a global curve and re-applies it to every row linked to it. */
    void setGlobalCurve (int i, const mm::VelocityCurve& c)
    {
        globalCurves[i] = c;
        commit();
        if (onGlobalCurvesChanged) onGlobalCurvesChanged();
    }
    static juce::String globalCurveName (int i) { return juce::String::charToString ((juce_wchar) ('A' + i)); }

    // Notifies the editor that a global curve changed (refresh thumbnails).
    std::function<void()> onGlobalCurvesChanged;

    bool getPassThrough() const noexcept          { return passThrough.load(); }
    void setPassThrough (bool b) noexcept          { passThrough.store (b); }

    /** Requests an all-notes-off / release of everything currently held. */
    void panic() noexcept { panicRequested.store (true); }

    //== MIDI learn ============================================================
    /** When true, the audio thread captures incoming note-ons for the editor. */
    void setCapturing (bool b) noexcept { capturing.store (b); }

    /** Pops one captured (note, channel) from the audio thread. Returns false if empty. */
    bool popLearned (int& note, int& channel);

    /** Renders the current model as a Reaper note-name (.txt) map. */
    juce::String buildReaperNoteNames (bool includeChannel) const;

    // Notifies the editor to rebuild after external state changes (load).
    std::function<void()> onModelReloaded;

private:
    std::shared_ptr<const mm::MappingList> getSnapshot() const;

    void applyCurveLinks();  // copy linked global curves into their rows

    int  nextId = 1;
    mm::MappingList model;                            // message-thread owned
    mm::VelocityCurve globalCurves[numGlobalCurves];  // A..H

    juce::SpinLock snapshotLock;
    std::shared_ptr<const mm::MappingList> snapshot;  // audio reads this

    std::atomic<bool> passThrough { false };
    std::atomic<bool> panicRequested { false };
    double sampleRate = 44100.0;
    int64_t totalSamples = 0;

    // Tracks notes we emitted so note-offs release exactly what was triggered.
    static uint16_t noteKey (int channel, int note) noexcept
    {
        return (uint16_t) (((channel & 0xff) << 8) | (note & 0xff));
    }
    struct ActiveNote { uint16_t srcKey; uint8_t destChan; uint8_t destNote; };
    std::vector<ActiveNote> activeNotes;

    // MIDI-learn capture (audio thread -> UI, single-producer/single-consumer)
    std::atomic<bool> capturing { false };
    static constexpr int learnCapacity = 256;
    juce::AbstractFifo learnFifo { learnCapacity };
    int learnNotes[learnCapacity] {};
    int learnChans[learnCapacity] {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiMapperProcessor)
};
