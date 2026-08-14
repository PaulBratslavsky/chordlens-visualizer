#pragma once

#include <array>
#include <atomic>
#include <juce_audio_processors/juce_audio_processors.h>

/**
 * The processor: the half of a plugin the host owns.
 *
 * FretView produces no sound. It is declared a synth (see IS_SYNTH in
 * CMakeLists.txt) purely because Ableton Live will not route a track's MIDI to
 * a plugin in the effect slot -- presenting as an instrument is the only way a
 * monitor gets handed the notes.
 *
 * THE AUDIO THREAD CONTRACT
 * -------------------------
 * processBlock() is called on a realtime thread with a hard deadline: at 48kHz
 * with a 128-sample buffer it must return in under 2.7ms, every time, or the
 * user hears a click. That forbids anything with unbounded or unpredictable
 * timing -- allocation, locks, file or network I/O, logging.
 *
 * So processBlock does the least possible work: it reads note-ons and
 * note-offs and flips bits in `heldNotes`. Everything expensive (chord
 * detection, the voicing search) happens on the UI thread, which is allowed to
 * be slow because nobody hears it.
 *
 * The handoff is two atomics rather than a mutex, because a mutex could make
 * the audio thread *wait* for the UI thread -- and a UI thread stall that
 * would otherwise drop a frame would instead drop audio.
 */
class FretViewAudioProcessor : public juce::AudioProcessor {
public:
    FretViewAudioProcessor();
    ~FretViewAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    /**
     * Snapshot the currently held notes, for the editor.
     *
     * Safe to call from the UI thread while the audio thread is writing. The
     * two words are read independently, so a chord straddling note 63/64 can
     * in principle be seen half-updated -- at 30Hz that is at most one frame
     * showing a note a fraction of a millisecond early or late, which is
     * invisible. Paying for a lock-free FIFO to close that gap would buy
     * nothing a user could perceive.
     */
    std::vector<int> heldNotesSnapshot() const;

    /** UI state. Not audio parameters -- they only affect what is drawn. */
    std::atomic<int> instrument{0};       ///< 0 = Guitar, 1 = Piano.
    std::atomic<int> displayMode{0};      ///< 0 = Notes, 1 = Chord shapes (guitar only).
    std::atomic<bool> showNoteNames{false};
    std::atomic<int> tuningIndex{0};

private:
    /** One bit per MIDI note, 0..127. Written only by the audio thread. */
    std::array<std::atomic<uint64_t>, 2> heldNotes{};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FretViewAudioProcessor)
};
