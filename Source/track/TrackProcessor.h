// ChordZimmer Track (1.8): a companion plug-in for melody and bass tracks. It follows the
// ChordZimmer leading its link (A-D) and plays one part: the melody lane, a bassline, or what you
// play fitted to the chord (Source/core/engine/TrackEngine.h, LinkHub.h).
//
// A separate VST3 (ChordZimmerTrack.jucer). Its parameter IDs and choice lists are saved in Live
// sets: never rename or reorder them, only append.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "../core/engine/SharedLink.h"
#include "../core/engine/TrackEngine.h"

namespace chordzimmer
{
    namespace trackparams
    {
        inline constexpr const char* enable     = "enable";
        inline constexpr const char* link       = "link";
        inline constexpr const char* part       = "part";
        inline constexpr const char* octave     = "octave";
        inline constexpr const char* bassOctave = "bassOctave";
        inline constexpr const char* bassNote   = "bassNote";
        inline constexpr const char* rhythm     = "rhythm";
        inline constexpr const char* velocity   = "velocity";
        inline constexpr const char* fitTo      = "fitTo";
        inline constexpr const char* channel    = "channel";
        inline constexpr const char* lane       = "lane";       // 1.12
        constexpr int numParameters = 11;

        juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    }

    class TrackProcessor : public juce::AudioProcessor
    {
    public:
        TrackProcessor();
        ~TrackProcessor() override;

        void prepareToPlay (double sampleRate, int samplesPerBlock) override;
        void releaseResources() override;
        void reset() override;
        bool isBusesLayoutSupported (const BusesLayout&) const override;
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
        void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
        using AudioProcessor::processBlock;

        juce::AudioProcessorEditor* createEditor() override;
        bool hasEditor() const override { return true; }

        const juce::String getName() const override { return "ChordZimmer Track"; }
        bool acceptsMidi() const override { return true; }
        bool producesMidi() const override { return true; }
        bool isMidiEffect() const override { return false; }
        double getTailLengthSeconds() const override { return 0.0; }

        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override {}
        const juce::String getProgramName (int) override { return "Default"; }
        void changeProgramName (int, const juce::String&) override {}

        void getStateInformation (juce::MemoryBlock&) override;
        void setStateInformation (const void*, int) override;

        TrackSettings settings() const noexcept;

        juce::AudioProcessorValueTreeState state;

        // Status for the editor (written by the audio thread).
        struct Status
        {
            std::atomic<int> linked { 0 };          // 0 no, 1 linked, 2 following the timeline
            std::atomic<uint32_t> mask { 0 };       // the chord followed (pitch classes)
            std::atomic<int> root { -1 }, bass { -1 };
            std::atomic<int> key { 0 }, scale { 0 };
            std::atomic<int> playing { -1 };        // the bass note sounding, or -1
            std::atomic<uint64_t> held[2] {};       // notes held on the keys (Fit)
        } status;

        // For tests (Tests/Snapshot): the link this instance uses (default: SharedLink::process()).
        void useLink (LinkMemory* mem) noexcept { linkMemory.store (mem); }

    private:
        static BusesProperties makeBuses();
        Transport readTransport();
        void run (juce::AudioBuffer<float>&, juce::MidiBuffer&, bool bypassed);

        std::atomic<LinkMemory*> linkMemory { SharedLink::process() };
        TrackEngine engine;
        Transport lastTransport;
        std::atomic<double> preparedSampleRate { 44100.0 };
        std::vector<MidiEvent> input;
        BlockEvents output;
        juce::MidiBuffer passed;
        std::atomic<float>* p[trackparams::numParameters] {};

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackProcessor)
    };
}
