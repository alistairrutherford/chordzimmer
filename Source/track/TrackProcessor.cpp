#include "TrackProcessor.h"
#include "TrackEditor.h"
#include <cmath>

namespace chordzimmer
{
    namespace trackparams
    {
        juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
        {
            using namespace juce;
            AudioProcessorValueTreeState::ParameterLayout layout;
            const auto id = [] (const char* s) { return ParameterID { s, 1 }; };
            StringArray links;
            for (int i = 0; i <= numLinkGroups; ++i)
                links.add (linkName (i));
            layout.add (std::make_unique<AudioParameterBool> (id (enable), "Enable", true));
            layout.add (std::make_unique<AudioParameterChoice> (id (link), "Link", links, 1));
            layout.add (std::make_unique<AudioParameterChoice> (id (part), "Part", StringArray { "Melody", "Bass", "Fit" }, 0));
            layout.add (std::make_unique<AudioParameterInt> (id (octave), "Octave", -3, 3, 0));
            layout.add (std::make_unique<AudioParameterInt> (id (bassOctave), "Bass octave", -1, 4, 1,
                                                             AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int)
                                                                                                                        { return "C" + String (v); })));
            layout.add (std::make_unique<AudioParameterChoice> (id (bassNote), "Bass note", StringArray { "Bass", "Root" }, 0));
            layout.add (std::make_unique<AudioParameterChoice> (id (rhythm), "Rhythm", StringArray { "Hold", "Beats", "Eighths" }, 0));
            layout.add (std::make_unique<AudioParameterInt> (id (velocity), "Velocity", 1, 127, 100));
            layout.add (std::make_unique<AudioParameterChoice> (id (fitTo), "Fit to", StringArray { "Chord", "Key" }, 0));
            layout.add (std::make_unique<AudioParameterInt> (id (channel), "Channel", 1, 16, 1));
            StringArray lanes;   // 1.12: the leader's melody lane a Melody track plays
            for (int i = 1; i <= maxMelodyLanes; ++i)
                lanes.add (String (i));
            layout.add (std::make_unique<AudioParameterChoice> (id (lane), "Lane", lanes, 0));
            return layout;
        }
    }

    namespace
    {
        const char* const ids[trackparams::numParameters] = { trackparams::enable, trackparams::link, trackparams::part, trackparams::octave,
                                                              trackparams::bassOctave, trackparams::bassNote, trackparams::rhythm,
                                                              trackparams::velocity, trackparams::fitTo, trackparams::channel,
                                                              trackparams::lane };

        int whole (const std::atomic<float>* v, int lo, int hi) noexcept
        {
            const float f = v != nullptr ? v->load (std::memory_order_relaxed) : 0.0f;
            return std::isfinite (f) ? juce::jlimit (lo, hi, (int) std::lround (f)) : lo;
        }
    }

    juce::AudioProcessor::BusesProperties TrackProcessor::makeBuses()
    {
        // Like ChordZimmer: an instrument with a silent stereo output, which hosts route MIDI from
        // more reliably than a MIDI effect.
        return BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true);
    }

    TrackProcessor::TrackProcessor()
        : AudioProcessor (makeBuses()), state (*this, nullptr, "ChordZimmerTrack", trackparams::createLayout())
    {
        for (int i = 0; i < trackparams::numParameters; ++i)
            p[i] = state.getRawParameterValue (ids[i]);
        input.reserve (2048);
        passed.ensureSize (4096 * 4);
    }

    TrackProcessor::~TrackProcessor() = default;

    TrackSettings TrackProcessor::settings() const noexcept
    {
        TrackSettings s;
        s.enabled = whole (p[0], 0, 1) != 0;
        s.link = whole (p[1], 0, numLinkGroups);
        s.part = (TrackPart) whole (p[2], 0, 2);
        s.octave = whole (p[3], -3, 3);
        s.bassOctave = whole (p[4], -1, 4);
        s.bassNote = (BassNote) whole (p[5], 0, 1);
        s.rhythm = (BassRhythm) whole (p[6], 0, 2);
        s.velocity = whole (p[7], 1, 127);
        s.fitTo = (FitTo) whole (p[8], 0, 1);
        s.outputChannel = whole (p[9], 1, 16) - 1;
        s.lane = whole (p[10], 0, maxMelodyLanes - 1);
        return s;
    }

    void TrackProcessor::prepareToPlay (double sampleRate, int)
    {
        preparedSampleRate.store (sampleRate);
        engine.requestReset();
    }

    void TrackProcessor::releaseResources() { engine.requestReset(); }
    void TrackProcessor::reset() { engine.requestReset(); }

    bool TrackProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
    {
        const auto out = layouts.getMainOutputChannelSet();
        return layouts.getMainInputChannelSet().isDisabled() && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
    }

    Transport TrackProcessor::readTransport()
    {
        Transport t = lastTransport;
        t.sampleRate = getSampleRate() > 0.0 ? getSampleRate() : preparedSampleRate.load();
        t.playing = false;
        t.looping = false;
        t.hasBarStart = false;
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
            {
                t.playing = pos->getIsPlaying();
                if (auto b = pos->getBpm(); b.hasValue() && std::isfinite (*b) && *b > 0.0)
                    t.bpm = *b;
                if (auto q = pos->getPpqPosition(); q.hasValue() && std::isfinite (*q))
                    t.ppq = *q;
                if (auto ts = pos->getTimeSignature(); ts.hasValue() && ts->numerator > 0 && ts->denominator > 0)
                {
                    t.numerator = ts->numerator;
                    t.denominator = ts->denominator;
                }
                if (auto loop = pos->getLoopPoints(); loop.hasValue() && std::isfinite (loop->ppqStart) && std::isfinite (loop->ppqEnd))
                {
                    t.looping = pos->getIsLooping() && loop->ppqEnd > loop->ppqStart;
                    t.loopStart = loop->ppqStart;
                    t.loopEnd = loop->ppqEnd;
                }
                if (auto bar = pos->getPpqPositionOfLastBarStart(); bar.hasValue() && std::isfinite (*bar))
                {
                    t.hasBarStart = true;
                    t.barStartPpq = *bar;
                }
            }
        lastTransport = t;
        return t;
    }

    void TrackProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) { run (buffer, midi, false); }
    void TrackProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) { run (buffer, midi, true); }

    void TrackProcessor::run (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi, bool bypassed)
    {
        juce::ScopedNoDenormals noDenormals;
        buffer.clear();
        const int numSamples = buffer.getNumSamples();
        const Transport transport = readTransport();
        TrackSettings s = settings();
        if (bypassed)
            s.enabled = false;

        // Short messages go through the engine; anything longer (SysEx) passes straight on.
        input.clear();
        passed.clear();
        for (const auto meta : midi)
        {
            if (meta.numBytes >= 1 && meta.numBytes <= 3 && input.size() < input.capacity())
            {
                MidiEvent e;
                e.sample = meta.samplePosition;
                e.size = (uint8_t) meta.numBytes;
                for (int i = 0; i < meta.numBytes; ++i)
                    e.data[i] = meta.data[i];
                input.push_back (e);
            }
            else if (meta.numBytes > 3)
                passed.addEvent (meta.data, meta.numBytes, meta.samplePosition);
        }

        output.clear();
        engine.process (s, transport, linkMemory.load (std::memory_order_relaxed), SharedLink::nowMs(), input.data(), (int) input.size(),
                        numSamples, output);
        for (const auto& e : output)
            passed.addEvent (e.data, e.size, juce::jlimit (0, juce::jmax (0, numSamples - 1), (int) e.sample));
        midi.swapWith (passed);

        // The editor's view.
        const auto& c = engine.currentChord();
        status.linked.store (engine.isLinked() ? (engine.isFollowingTimeline() ? 2 : 1) : 0, std::memory_order_relaxed);
        status.mask.store (c.mask, std::memory_order_relaxed);
        status.root.store (c.root, std::memory_order_relaxed);
        status.bass.store (c.bass, std::memory_order_relaxed);
        status.key.store (engine.score().key, std::memory_order_relaxed);
        status.scale.store (engine.score().scale, std::memory_order_relaxed);
        status.playing.store (engine.bassNote(), std::memory_order_relaxed);
        // The keys held on this track (the editor's keyboard).
        uint64_t held[2] = { status.held[0].load (std::memory_order_relaxed), status.held[1].load (std::memory_order_relaxed) };
        for (const auto& e : input)
            if (e.isNoteOn())
                held[e.note() >> 6] |= 1ull << (e.note() & 63);
            else if (e.isNoteOff())
                held[e.note() >> 6] &= ~(1ull << (e.note() & 63));
            else if (e.isAllNotesOff())
                held[0] = held[1] = 0;
        status.held[0].store (held[0], std::memory_order_relaxed);
        status.held[1].store (held[1], std::memory_order_relaxed);
    }

    void TrackProcessor::getStateInformation (juce::MemoryBlock& destData)
    {
        auto tree = state.copyState();
        tree.setProperty ("version", "1.8.0", nullptr);
        if (auto xml = tree.createXml())
            copyXmlToBinary (*xml, destData);
    }

    void TrackProcessor::setStateInformation (const void* data, int sizeInBytes)
    {
        auto xml = getXmlFromBinary (data, sizeInBytes);
        if (xml == nullptr || ! xml->hasTagName (state.state.getType()))
            return;
        auto tree = juce::ValueTree::fromXml (*xml);
        for (auto child : tree)
            if (child.hasType ("PARAM") && child.hasProperty ("value") && ! std::isfinite ((double) child.getProperty ("value")))
                child.removeProperty ("value", nullptr);
        state.replaceState (tree);
    }

    juce::AudioProcessorEditor* TrackProcessor::createEditor() { return new ui::TrackEditor (*this); }
}
