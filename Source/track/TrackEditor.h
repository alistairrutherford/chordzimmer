// ChordZimmer Track's editor (1.8): the link and the part, whether it's following, the chord it
// follows (and in what key), the controls of the part chosen, and a keyboard marking the chord's
// root and tones, the key's notes, and what this track plays.
#pragma once

#include "TrackProcessor.h"
#include "../ui/ParamControl.h"
#include "../ui/Theme.h"

namespace chordzimmer::ui
{
    // What the editor shows, from the processor's status (tests set it directly).
    struct TrackView
    {
        int linked = 0, link = 1, part = 0;
        uint32_t mask = 0;
        int root = -1, bass = -1, key = 0, scale = 0, playing = -1;
        uint64_t held[2] {};

        bool operator== (const TrackView& o) const noexcept
        {
            return linked == o.linked && link == o.link && part == o.part && mask == o.mask && root == o.root && bass == o.bass && key == o.key
                && scale == o.scale && playing == o.playing && held[0] == o.held[0] && held[1] == o.held[1];
        }
        bool operator!= (const TrackView& o) const noexcept { return ! (*this == o); }
    };

    class TrackKeyboard : public juce::Component
    {
    public:
        static constexpr int lowest = 36, numOctaves = 5;   // C1 … B5 (Live's numbering: C3 is MIDI 60)
        void set (const TrackView& v) { view = v; repaint(); }
        void paint (juce::Graphics&) override;

    private:
        TrackView view;
    };

    class TrackEditor : public juce::AudioProcessorEditor,
                        private juce::Timer
    {
    public:
        explicit TrackEditor (TrackProcessor&);
        ~TrackEditor() override;

        void paint (juce::Graphics&) override;
        void resized() override;

        // For tests: what it shows now (refresh: read the processor again).
        void refresh();
        const juce::String& statusText() const noexcept { return status; }
        const juce::String& chordText() const noexcept { return chord; }
        const juce::String& keyText() const noexcept { return keyLine; }
        const std::set<juce::String>& boundParameters() const noexcept { return bindings.boundIds(); }
        bool isShowing (const juce::String& paramId) const;

    private:
        void timerCallback() override { refresh(); }
        void show (const TrackView&);
        void layoutPart();

        TrackProcessor& processor;
        ui::LookAndFeel lookAndFeel;
        Bindings bindings;
        ParamControl enable, link, part, octave, bassOctave, bassNote, rhythm, velocity, fitTo, channel, lane;
        TrackKeyboard keyboard;
        juce::TooltipWindow tooltips { this, 600 };
        juce::Rectangle<int> nameArea, chordArea, partArea;
        TrackView view;
        bool first = true;
        juce::String status, chord, keyLine, partTitle, partHint;
    };
}
