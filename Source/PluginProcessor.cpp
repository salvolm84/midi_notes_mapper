#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace mm;

//==============================================================================
MidiMapperProcessor::MidiMapperProcessor()
    // Audio passes through untouched; the buses exist so hosts like Cubase
    // accept the plug-in (it cannot load VST3s with no audio buses).
    : juce::AudioProcessor (BusesProperties()
                                .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    commit(); // publish an (empty) snapshot up front
}

bool MidiMapperProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    const auto in = layouts.getMainInputChannelSet();
    return in.isDisabled() || in == out;
}

void MidiMapperProcessor::prepareToPlay (double sr, int)
{
    sampleRate   = sr > 0.0 ? sr : 44100.0;
    totalSamples = 0;
    activeNotes.clear();
    activeNotes.reserve (256);
}

//==============================================================================
std::shared_ptr<const MappingList> MidiMapperProcessor::getSnapshot() const
{
    const juce::SpinLock::ScopedLockType sl (snapshotLock);
    return snapshot;
}

void MidiMapperProcessor::applyCurveLinks()
{
    for (auto& m : model)
        if (m.curveLink >= 0 && m.curveLink < numGlobalCurves)
            m.curve = globalCurves[m.curveLink];
}

void MidiMapperProcessor::commit()
{
    applyCurveLinks();
    auto snap = std::make_shared<const MappingList> (model); // deep copy, shares RuntimeState
    const juce::SpinLock::ScopedLockType sl (snapshotLock);
    snapshot = std::move (snap);
}

int MidiMapperProcessor::addMapping()
{
    Mapping m;
    m.id    = nextId++;
    m.label = "Note " + juce::String (model.size() + 1);
    model.push_back (m);
    commit();
    return m.id;
}

int MidiMapperProcessor::duplicateMapping (int id)
{
    for (size_t i = 0; i < model.size(); ++i)
    {
        if (model[i].id == id)
        {
            Mapping copy = model[i];
            copy.id = nextId++;
            copy.rt = std::make_shared<RuntimeState>(); // fresh runtime state
            copy.label = model[i].label + " copy";
            model.insert (model.begin() + (long) i + 1, copy);
            commit();
            return copy.id;
        }
    }
    return -1;
}

void MidiMapperProcessor::removeMapping (int id)
{
    model.erase (std::remove_if (model.begin(), model.end(),
                                 [id] (const Mapping& m) { return m.id == id; }),
                 model.end());
    commit();
}

void MidiMapperProcessor::moveMapping (int fromIndex, int toIndex)
{
    const int n = (int) model.size();
    if (fromIndex < 0 || fromIndex >= n) return;
    toIndex = juce::jlimit (0, n - 1, toIndex);
    if (fromIndex == toIndex) return;

    Mapping m = std::move (model[(size_t) fromIndex]);
    model.erase (model.begin() + fromIndex);
    model.insert (model.begin() + toIndex, std::move (m));
    commit();
}

void MidiMapperProcessor::clearAll()
{
    model.clear();
    commit();
}

bool MidiMapperProcessor::popLearned (int& note, int& channel)
{
    const auto r = learnFifo.read (1);
    if (r.blockSize1 <= 0)
        return false;
    note    = learnNotes[r.startIndex1];
    channel = learnChans[r.startIndex1];
    return true;
}

//==============================================================================
void MidiMapperProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();

    // Audio is passed through; only clear outputs with no matching input.
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    auto snap = getSnapshot();
    const bool pass = passThrough.load();
    const double sr = sampleRate;

    juce::MidiBuffer out;

    // Panic: release everything we know about + belt-and-braces all-notes-off.
    if (panicRequested.exchange (false))
    {
        for (const auto& a : activeNotes)
            out.addEvent (juce::MidiMessage::noteOff (a.destChan, a.destNote), 0);
        activeNotes.clear();
        for (int c = 1; c <= 16; ++c)
            out.addEvent (juce::MidiMessage::allNotesOff (c), 0);
    }

    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        const int  pos = meta.samplePosition;

        if (msg.isNoteOn())
        {
            const int note = msg.getNoteNumber();
            const int ch   = msg.getChannel();
            const int vel  = msg.getVelocity();
            bool matched = false;

            if (capturing.load (std::memory_order_relaxed))
            {
                const auto w = learnFifo.write (1);
                if (w.blockSize1 > 0)
                {
                    learnNotes[w.startIndex1] = note;
                    learnChans[w.startIndex1] = ch;
                }
            }

            for (const auto& m : *snap)
            {
                if (! m.enabled) continue;
                if (m.srcNote != note) continue;
                if (m.srcChannel != 0 && m.srcChannel != ch) continue;
                matched = true;

                const bool inRange = vel >= m.velMin && vel <= m.velMax;
                if (inRange == m.invertVel) continue; // gate (optionally inverted)

                const double nowMs = (double) (totalSamples + pos) / sr * 1000.0;
                if (m.debounceMs > 0.0)
                {
                    const double last = m.rt->lastTrigMs.load (std::memory_order_relaxed);
                    if (nowMs - last < m.debounceMs) continue;
                }
                m.rt->lastTrigMs.store (nowMs, std::memory_order_relaxed);

                const float shaped = m.curve.apply ((float) vel / 127.0f);
                const int   outVel = juce::jlimit (1, 127, juce::roundToInt (shaped * 127.0f));

                const int outNote = m.destNote < 0 ? juce::jlimit (0, 127, note + m.transpose)
                                                   : m.destNote;
                const int outChan = m.destChannel <= 0 ? ch : m.destChannel;

                m.rt->hitStamp.fetch_add (1, std::memory_order_relaxed);
                out.addEvent (juce::MidiMessage::noteOn (outChan, outNote,
                                                         (juce::uint8) outVel), pos);

                // Remember what we actually emitted so the matching note-off releases it,
                // even if the mapping is edited while the note is held.
                activeNotes.push_back ({ noteKey (ch, note),
                                         (uint8_t) outChan, (uint8_t) outNote });
            }

            if (! matched && pass)
                out.addEvent (msg, pos);
        }
        else if (msg.isNoteOff())
        {
            const int note = msg.getNoteNumber();
            const int ch   = msg.getChannel();
            const uint16_t key = noteKey (ch, note);
            int released = 0;

            for (size_t i = 0; i < activeNotes.size();)
            {
                if (activeNotes[i].srcKey == key)
                {
                    out.addEvent (juce::MidiMessage::noteOff (activeNotes[i].destChan,
                                                              activeNotes[i].destNote,
                                                              msg.getVelocity()), pos);
                    ++released;
                    activeNotes[i] = activeNotes.back();
                    activeNotes.pop_back();
                }
                else ++i;
            }

            if (released == 0 && pass)
                out.addEvent (msg, pos);
        }
        else
        {
            // Pass through all non-note messages (CC, pitch bend, clock, etc.)
            out.addEvent (msg, pos);
        }
    }

    midi.swapWith (out);
    totalSamples += numSamples;
}

//==============================================================================
juce::AudioProcessorEditor* MidiMapperProcessor::createEditor()
{
    return new MidiMapperEditor (*this);
}

//==============================================================================
juce::String MidiMapperProcessor::buildReaperNoteNames (bool includeChannel) const
{
    struct Entry { int note, chan; juce::String name; };
    std::vector<Entry> entries;

    for (const auto& m : model)
    {
        // Reaper note-name maps describe the *incoming* notes this plugin listens
        // for, so name the source (in) note/channel, not the mapped output.
        auto nm = m.label.trim();
        if (nm.isEmpty())
            nm = notes::name (m.srcNote);
        entries.push_back ({ m.srcNote, m.srcChannel, nm });
    }

    std::sort (entries.begin(), entries.end(),
               [] (const Entry& a, const Entry& b)
               {
                   if (a.note != b.note) return a.note > b.note; // Reaper convention: high -> low
                   return a.chan < b.chan;
               });

    juce::StringArray lines;
    lines.add ("# MIDI note/CC name map");
    lines.add ("# Exported by Midi Mapper Evo");
    if (includeChannel)
        lines.add ("# Format: <note> <channel 0-15> <name>");
    else
        lines.add ("# Format: <note> <name>");

    for (const auto& e : entries)
    {
        if (includeChannel)
            lines.add (juce::String (e.note) + " " + juce::String (e.chan - 1) + " " + e.name);
        else
            lines.add (juce::String (e.note) + " " + e.name);
    }

    return lines.joinIntoString ("\n") + "\n";
}

//==============================================================================
void MidiMapperProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::ValueTree state ("MidiMapperEvo");
    state.setProperty ("version", 1, nullptr);
    state.setProperty ("passThrough", passThrough.load(), nullptr);
    state.setProperty ("nextId", nextId, nullptr);

    for (int i = 0; i < numGlobalCurves; ++i)
        state.setProperty ("globalCurve" + juce::String (i), globalCurves[i].toString(), nullptr);

    for (const auto& m : model)
    {
        juce::ValueTree r ("Mapping");
        r.setProperty ("id",          m.id, nullptr);
        r.setProperty ("enabled",     m.enabled, nullptr);
        r.setProperty ("label",       m.label, nullptr);
        r.setProperty ("srcNote",     m.srcNote, nullptr);
        r.setProperty ("srcChannel",  m.srcChannel, nullptr);
        r.setProperty ("velMin",      m.velMin, nullptr);
        r.setProperty ("velMax",      m.velMax, nullptr);
        r.setProperty ("invertVel",   m.invertVel, nullptr);
        r.setProperty ("curve",       m.curve.toString(), nullptr);
        r.setProperty ("curveLink",   m.curveLink, nullptr);
        r.setProperty ("destNote",    m.destNote, nullptr);
        r.setProperty ("transpose",   m.transpose, nullptr);
        r.setProperty ("destChannel", m.destChannel, nullptr);
        r.setProperty ("debounceMs",  m.debounceMs, nullptr);
        state.appendChild (r, nullptr);
    }

    juce::MemoryOutputStream mos (dest, false);
    state.writeToStream (mos);
}

void MidiMapperProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto state = juce::ValueTree::readFromData (data, (size_t) sizeInBytes);
    if (! state.hasType ("MidiMapperEvo"))
        return;

    passThrough.store ((bool) state.getProperty ("passThrough", false));
    nextId = (int) state.getProperty ("nextId", 1);

    for (int i = 0; i < numGlobalCurves; ++i)
    {
        const auto key = "globalCurve" + juce::String (i);
        if (state.hasProperty (key))
            globalCurves[i] = VelocityCurve::fromString (state.getProperty (key).toString());
    }

    MappingList loaded;
    for (int i = 0; i < state.getNumChildren(); ++i)
    {
        auto r = state.getChild (i);
        if (! r.hasType ("Mapping")) continue;

        Mapping m;
        m.id          = (int)    r.getProperty ("id", nextId++);
        m.enabled     = (bool)   r.getProperty ("enabled", true);
        m.label       =         r.getProperty ("label", "").toString();
        m.srcNote     = (int)    r.getProperty ("srcNote", 60);
        m.srcChannel  = (int)    r.getProperty ("srcChannel", 0);
        m.velMin      = (int)    r.getProperty ("velMin", 1);
        m.velMax      = (int)    r.getProperty ("velMax", 127);
        m.invertVel   = (bool)   r.getProperty ("invertVel", false);
        m.curve       = VelocityCurve::fromString (r.getProperty ("curve", "").toString());
        m.curveLink   = (int)    r.getProperty ("curveLink", -1);
        m.destNote    = (int)    r.getProperty ("destNote", 60);
        m.transpose   = (int)    r.getProperty ("transpose", 0);
        m.destChannel = (int)    r.getProperty ("destChannel", 1);
        m.debounceMs  = (double) r.getProperty ("debounceMs", 0.0);
        loaded.push_back (std::move (m));
    }

    model = std::move (loaded);
    commit();

    if (onModelReloaded)
        onModelReloaded();
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MidiMapperProcessor();
}
