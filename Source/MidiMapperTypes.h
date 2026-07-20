#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <cmath>
#include <memory>
#include <vector>

namespace mm
{

//==============================================================================
/** MIDI note-number <-> name helpers. Convention: note 60 == "C4" (scientific). */
namespace notes
{
    inline juce::String name (int noteNumber)
    {
        static const char* n[] = { "C", "C#", "D", "D#", "E", "F",
                                   "F#", "G", "G#", "A", "A#", "B" };
        noteNumber = juce::jlimit (0, 127, noteNumber);
        const int octave = noteNumber / 12 - 1;
        return juce::String (n[noteNumber % 12]) + juce::String (octave);
    }

    /** Parses "C4", "c#3", "-2" style note names OR a plain number. Returns -1 on failure. */
    inline int parse (juce::String text)
    {
        text = text.trim();
        if (text.isEmpty())
            return -1;

        // Plain number?
        if (text.containsOnly ("0123456789-+"))
            return juce::jlimit (0, 127, text.getIntValue());

        static const char* letters = "cdefgab";
        static const int   base[]  = { 0, 2, 4, 5, 7, 9, 11 }; // c d e f g a b

        auto s = text.toLowerCase();
        const int letterIdx = juce::String (letters).indexOfChar (s[0]);
        if (letterIdx < 0)
            return -1;

        int semis = base[letterIdx];
        int i = 1;
        if (i < s.length() && (s[i] == '#' || s[i] == 's')) { ++semis; ++i; }
        else if (i < s.length() && (s[i] == 'b'))           { --semis; ++i; }

        const juce::String octPart = s.substring (i);
        if (octPart.isEmpty() || ! octPart.containsOnly ("0123456789-+"))
            return -1;

        const int octave = octPart.getIntValue();
        return juce::jlimit (0, 127, (octave + 1) * 12 + semis);
    }
}

//==============================================================================
/** A velocity-shaping curve made of anchor points in normalised [0,1] space.

    Each point carries a `tension` that bends the segment to its RIGHT:
      tension  0  -> straight line
      tension >0  -> bulges up (convex)
      tension <0  -> bulges down (concave)
*/
class VelocityCurve
{
public:
    struct Point { float x = 0.0f, y = 0.0f, tension = 0.0f; };

    VelocityCurve() { reset(); }

    void reset()
    {
        points = { { 0.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 0.0f } };
    }

    const std::vector<Point>& getPoints() const noexcept { return points; }
    std::vector<Point>&       getPoints()       noexcept { return points; }

    void sort()
    {
        std::sort (points.begin(), points.end(),
                   [] (const Point& a, const Point& b) { return a.x < b.x; });
    }

    /** Maps a normalised input [0,1] to a normalised output [0,1]. */
    float apply (float x) const noexcept
    {
        x = juce::jlimit (0.0f, 1.0f, x);
        if (points.size() < 2)
            return x;

        for (size_t i = 0; i + 1 < points.size(); ++i)
        {
            const auto& a = points[i];
            const auto& b = points[i + 1];
            if (x <= b.x || i + 2 == points.size())
            {
                const float span = juce::jmax (1.0e-6f, b.x - a.x);
                const float t = juce::jlimit (0.0f, 1.0f, (x - a.x) / span);
                const float s = shape (t, a.tension);
                return juce::jlimit (0.0f, 1.0f, a.y + (b.y - a.y) * s);
            }
        }
        return points.back().y;
    }

    /** Shapes a linear parameter t[0,1] according to tension c[-1,1]. Monotonic. */
    static float shape (float t, float c) noexcept
    {
        const float k = c * 6.0f;
        if (std::abs (k) < 1.0e-4f)
            return t;
        return (std::exp (k * t) - 1.0f) / (std::exp (k) - 1.0f);
    }

    //== Serialisation ==========================================================
    juce::String toString() const
    {
        juce::StringArray segs;
        for (auto& p : points)
            segs.add (juce::String (p.x, 4) + "," + juce::String (p.y, 4)
                      + "," + juce::String (p.tension, 4));
        return segs.joinIntoString (";");
    }

    static VelocityCurve fromString (const juce::String& s)
    {
        VelocityCurve c;
        auto segs = juce::StringArray::fromTokens (s, ";", "");
        std::vector<Point> pts;
        for (auto& seg : segs)
        {
            auto v = juce::StringArray::fromTokens (seg, ",", "");
            if (v.size() >= 2)
                pts.push_back ({ v[0].getFloatValue(), v[1].getFloatValue(),
                                 v.size() >= 3 ? v[2].getFloatValue() : 0.0f });
        }
        if (pts.size() >= 2)
            c.points = std::move (pts);
        return c;
    }

private:
    std::vector<Point> points;
};

//==============================================================================
/** Per-mapping runtime state shared (by shared_ptr) across snapshot copies so that
    glow + debounce survive edits. Written by the audio thread, read by the UI. */
struct RuntimeState
{
    std::atomic<uint32_t> hitStamp   { 0 };        // bumped on every trigger (glow)
    std::atomic<double>   lastTrigMs { -1.0e18 };  // last trigger time (debounce)
};

//==============================================================================
/** One mapping row. Copyable; copies share the same RuntimeState. */
struct Mapping
{
    int           id           = 0;
    bool          enabled      = true; // false = row muted (ignored on note-on)
    juce::String  label;
    int           srcNote      = 60;   // 0..127
    int           srcChannel   = 0;    // 0 = any, else 1..16
    int           velMin       = 1;
    int           velMax       = 127;
    bool          invertVel    = false; // true = trigger OUTSIDE [velMin, velMax]
    VelocityCurve curve;               // the effective curve used by audio
    int           curveLink    = -1;   // -1 = custom, else index of a global curve (0..7)
    int           destNote     = 60;   // -1 = "Source" (use incoming note)
    int           transpose    = 0;    // semitone offset applied when destNote == Source
    int           destChannel  = 1;    // 1..16, or 0 = "Source" (use incoming channel)
    double        debounceMs   = 0.0;

    std::shared_ptr<RuntimeState> rt = std::make_shared<RuntimeState>();
};

using MappingList = std::vector<Mapping>;

} // namespace mm
