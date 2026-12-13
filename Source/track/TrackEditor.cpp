#include "TrackEditor.h"
#include "../core/theory/ChordNamer.h"
#include "../core/theory/PaletteBuilder.h"

namespace chordzimmer::ui
{
    namespace
    {
        bool isBlack (int pc) noexcept { return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }
        bool held (const TrackView& v, int note) noexcept { return note >= 0 && note < 128 && (v.held[note >> 6] >> (note & 63) & 1ull); }
    }

    //==========================================================================
    void TrackKeyboard::paint (juce::Graphics& g)
    {
        // Roles as the guide keyboard draws them: the root amber, the chord's other notes in the
        // major teal, the key's notes a faint tint; a key held or the bass sounding is lit.
        const auto area = getLocalBounds().toFloat();
        const int whites = numOctaves * 7;
        const float w = area.getWidth() / (float) whites;
        const unsigned keyMask = scalePitchClasses (view.key, (Scale) view.scale);
        const bool on = view.linked != 0;

        const auto fill = [&] (int note, bool black) -> juce::Colour
        {
            const int pc = note % 12;
            const bool lit = held (view, note) || note == view.playing;
            juce::Colour c = black ? colours::blackKey : colours::whiteKey;
            if (on && view.mask >> pc & 1u)
                c = pc == view.root ? night::accent : night::majorFrom;
            else if (on && (keyMask >> pc & 1u))
                c = c.interpolatedWith (night::majorTo, black ? 0.18f : 0.12f);
            if (lit)
                c = c.brighter (0.35f).interpolatedWith (juce::Colours::white, 0.25f);
            if (! on || ! (view.mask >> pc & 1u))
                return c;
            return lit ? c : c.withMultipliedAlpha (0.85f);
        };

        int white = 0;
        for (int note = lowest; note < lowest + numOctaves * 12; ++note)
            if (! isBlack (note % 12))
            {
                auto r = juce::Rectangle<float> (area.getX() + (float) white * w, area.getY(), w, area.getHeight()).reduced (0.75f, 0.0f);
                g.setColour (fill (note, false));
                g.fillRoundedRectangle (r, 3.0f);
                if (held (view, note) || note == view.playing)
                {
                    g.setColour (night::accent);
                    g.drawRoundedRectangle (r.reduced (1.0f), 3.0f, 1.5f);
                }
                if (note % 12 == 0)
                {
                    g.setColour (colours::whiteKeyText.withAlpha (0.7f));
                    g.setFont (font (10.0f));
                    g.drawText ("C" + juce::String (note / 12 - 2), r.removeFromBottom (16.0f), juce::Justification::centred);
                }
                ++white;
            }
        white = 0;
        for (int note = lowest; note < lowest + numOctaves * 12; ++note)
        {
            if (! isBlack (note % 12))
            {
                ++white;
                continue;
            }
            const float x = area.getX() + (float) white * w - w * 0.32f;
            auto r = juce::Rectangle<float> (x, area.getY(), w * 0.64f, area.getHeight() * 0.6f);
            g.setColour (fill (note, true));
            g.fillRoundedRectangle (r, 2.5f);
            if (held (view, note) || note == view.playing)
            {
                g.setColour (night::accent);
                g.drawRoundedRectangle (r.reduced (1.0f), 2.5f, 1.5f);
            }
        }
    }

    //==========================================================================
    TrackEditor::TrackEditor (TrackProcessor& p)
        : AudioProcessorEditor (p), processor (p), bindings (p.state),
          enable (bindings, trackparams::enable, "On"), link (bindings, trackparams::link, "Link"), part (bindings, trackparams::part, "Part"),
          octave (bindings, trackparams::octave, "Octave"), bassOctave (bindings, trackparams::bassOctave, "Octave"),
          bassNote (bindings, trackparams::bassNote, "Note"), rhythm (bindings, trackparams::rhythm, "Rhythm"),
          velocity (bindings, trackparams::velocity, "Velocity"), fitTo (bindings, trackparams::fitTo, "Fit to"),
          channel (bindings, trackparams::channel, "Channel"), lane (bindings, trackparams::lane, "Lane")
    {
        setLookAndFeel (&lookAndFeel);
        enable.setTooltip ("On: play the part. Off: notes pass through unchanged");
        link.setTooltip ("The ChordZimmer to follow: the one whose Link is the same letter");
        part.setTooltip ("Melody: one of ChordZimmer's melody lanes. Bass: a bassline on the chords. Fit: what you play, moved onto the chord or key");
        lane.setTooltip ("Melody: which of ChordZimmer's melody lanes this track plays (its tabs 1-4 above the piano roll)");
        octave.setTooltip ("Melody: up or down by octaves");
        bassOctave.setTooltip ("Bass: the octave (C1 is MIDI note 36, as Live numbers it)");
        bassNote.setTooltip ("Bass: the chord's bass note (its lowest, a slash chord's bass) or its root");
        rhythm.setTooltip ("Bass: hold each chord, or strike it again every beat or every eighth while the song plays");
        velocity.setTooltip ("Bass: how hard each note is struck");
        fitTo.setTooltip ("Fit: each note you play moves to the nearest note of the chord, or of ChordZimmer's key");
        channel.setTooltip ("The MIDI channel this track's notes go out on");
        link.setCaptionLeft (34);
        part.setCaptionLeft (34);
        for (auto* c : { &enable, &link, &part, &octave, &bassOctave, &bassNote, &rhythm, &velocity, &fitTo, &channel, &lane })
            addChildComponent (c);
        for (auto* c : { &enable, &link, &part, &channel })
            c->setVisible (true);
        addAndMakeVisible (keyboard);
        setResizable (false, false);
        setSize (600, 320);
        refresh();
        startTimerHz (20);
    }

    TrackEditor::~TrackEditor()
    {
        stopTimer();
        setLookAndFeel (nullptr);
    }

    void TrackEditor::refresh()
    {
        TrackView v;
        auto& s = processor.status;
        const auto settings = processor.settings();
        v.linked = settings.enabled ? s.linked.load (std::memory_order_relaxed) : 0;
        v.link = settings.link;
        v.part = (int) settings.part;
        v.mask = s.mask.load (std::memory_order_relaxed);
        v.root = s.root.load (std::memory_order_relaxed);
        v.bass = s.bass.load (std::memory_order_relaxed);
        v.key = s.key.load (std::memory_order_relaxed);
        v.scale = s.scale.load (std::memory_order_relaxed);
        v.playing = s.playing.load (std::memory_order_relaxed);
        v.held[0] = s.held[0].load (std::memory_order_relaxed);
        v.held[1] = s.held[1].load (std::memory_order_relaxed);
        if (v != view || first)
            show (v);
    }

    void TrackEditor::show (const TrackView& v)
    {
        const bool partChanged = first || v.part != view.part;
        view = v;
        first = false;
        const juce::String letter = linkName (v.link);
        if (! processor.settings().enabled)
            status = "Off: notes pass through unchanged";
        else if (v.link == 0)
            status = "Link Off: notes pass through unchanged";
        else if (v.linked == 0)
            status = "No ChordZimmer on link " + letter + ": set Link to " + letter + " on ChordZimmer";
        else
            status = "Following ChordZimmer on link " + letter + (v.linked == 2 ? ", in time with its timeline" : ", the chords it plays");

        chord = {};
        keyLine = {};
        if (v.linked != 0)
        {
            const auto spelling = makeSpelling (v.key, (Scale) v.scale);
            if (v.mask != 0)
                chord = juce::String (nameChord (v.mask, v.bass, spelling, v.root).text());
            else
                chord = juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x94"));   // an em dash: no chord
            keyLine = juce::String (keyName (v.key)) + " " + juce::String (scaleInfo ((Scale) v.scale).name);
        }

        static const char* const titles[3] = { "Melody", "Bass", "Fit" };
        static const char* const hints[3] = { "A ChordZimmer melody lane, played here instead of on its own channel",
                                              "A note on every chord, from the timeline or the chords played",
                                              "Play on this track: each note moves to the nearest chord or key note" };
        partTitle = titles[juce::jlimit (0, 2, v.part)];
        partHint = hints[juce::jlimit (0, 2, v.part)];
        keyboard.set (v);
        if (partChanged)
            layoutPart();
        repaint();
    }

    bool TrackEditor::isShowing (const juce::String& paramId) const
    {
        for (auto* c : { &enable, &link, &part, &octave, &bassOctave, &bassNote, &rhythm, &velocity, &fitTo, &channel, &lane })
            if (c->getParamId() == paramId)
                return c->isVisible();
        return false;
    }

    void TrackEditor::layoutPart()
    {
        std::vector<ParamControl*> shown;
        if (view.part == (int) TrackPart::Melody)
            shown = { &lane, &octave, &channel };
        else if (view.part == (int) TrackPart::Bass)
            shown = { &bassOctave, &bassNote, &rhythm, &velocity, &channel };
        else
            shown = { &fitTo, &channel };
        for (auto* c : { &lane, &octave, &bassOctave, &bassNote, &rhythm, &velocity, &fitTo })
            c->setVisible (std::find (shown.begin(), shown.end(), c) != shown.end());

        // Two columns of captioned controls under the part's title.
        auto r = partArea.reduced (14, 0).withTrimmedTop (50).withTrimmedBottom (10);
        const int colW = (r.getWidth() - 12) / 2, rowH = 30;
        for (size_t i = 0; i < shown.size(); ++i)
        {
            const int col = (int) (i % 2), row = (int) (i / 2);
            shown[i]->setCaptionLeft (60);
            shown[i]->setBounds (r.getX() + col * (colW + 12), r.getY() + row * (rowH + 6), colW, rowH);
        }
    }

    void TrackEditor::paint (juce::Graphics& g)
    {
        fillBackground (g, getLocalBounds());
        g.setColour (night::bgTop.withAlpha (0.55f));
        g.fillRect (getLocalBounds().removeFromTop (44));

        // The wordmark.
        const auto f = headingFont (19.0f, true);
        const float w = juce::GlyphArrangement::getStringWidth (f, "ChordZimmer");
        const auto nr = nameArea.toFloat();
        g.setGradientFill (juce::ColourGradient::horizontal (night::majorFrom, nr.getX(), night::minorFrom, nr.getX() + w));
        g.setFont (f);
        g.drawText ("ChordZimmer", nameArea, juce::Justification::centredLeft);
        g.setColour (night::textDim);
        g.setFont (headingFont (15.0f));
        g.drawText ("Track", nameArea.withTrimmedLeft ((int) w + 6), juce::Justification::centredLeft);

        // The status line, with a dot: teal following, amber linked, dim not.
        auto sr = getLocalBounds().withTrimmedTop (44).removeFromTop (26).reduced (16, 0);
        g.setColour (view.linked == 2 ? night::majorFrom : (view.linked == 1 ? night::accent : night::textDim));
        g.fillEllipse (sr.removeFromLeft (8).withSizeKeepingCentre (7, 7).toFloat());
        sr.removeFromLeft (8);
        g.setColour (view.linked != 0 ? night::text : night::textDim);
        g.setFont (font (12.5f));
        g.drawText (status, sr, juce::Justification::centredLeft, true);

        // The chord followed.
        drawGlassPanel (g, chordArea.toFloat());
        auto cr = chordArea.reduced (14, 10);
        g.setColour (night::textDim);
        g.setFont (font (11.0f, true));
        g.drawText ("NOW", cr.removeFromTop (16), juce::Justification::centredLeft);
        g.setColour (view.linked != 0 ? night::text : night::textDim);
        g.setFont (headingFont (34.0f, true));
        g.drawFittedText (view.linked != 0 ? chord : juce::String ("Not linked"), cr.removeFromTop (48), juce::Justification::centredLeft, 1, 0.6f);
        g.setColour (night::textDim);
        g.setFont (font (12.5f));
        g.drawText (keyLine, cr.removeFromTop (20), juce::Justification::centredLeft);

        // The part.
        drawGlassPanel (g, partArea.toFloat());
        auto pr = partArea.reduced (14, 10);
        g.setColour (night::text);
        g.setFont (headingFont (16.0f, true));
        g.drawText (partTitle, pr.removeFromTop (20), juce::Justification::centredLeft);
        g.setColour (night::textDim);
        g.setFont (font (11.5f));
        g.drawFittedText (partHint, pr.removeFromTop (18), juce::Justification::centredLeft, 1, 0.8f);
    }

    void TrackEditor::resized()
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop (44).reduced (16, 8);
        nameArea = top.removeFromLeft (170);
        enable.setBounds (top.removeFromLeft (44));
        top.removeFromLeft (14);
        link.setBounds (top.removeFromLeft (100));
        top.removeFromLeft (12);
        part.setBounds (top.removeFromLeft (130));
        r.removeFromTop (26);
        keyboard.setBounds (r.removeFromBottom (80).reduced (16, 0).withTrimmedBottom (14));
        r = r.withTrimmedBottom (6).reduced (16, 6);
        chordArea = r.removeFromLeft (200);
        r.removeFromLeft (12);
        partArea = r;
        layoutPart();
    }
}
