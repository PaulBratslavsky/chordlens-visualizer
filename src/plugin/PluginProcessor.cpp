#include "plugin/PluginProcessor.h"

#include "plugin/PluginEditor.h"

FretViewAudioProcessor::FretViewAudioProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output",
                                                  juce::AudioChannelSet::stereo(),
                                                  true)) {}

void FretViewAudioProcessor::prepareToPlay(double, int) {
    // Nothing to prepare: no audio is generated and no buffers are needed.
    // A note held while the transport stops would otherwise stay lit forever,
    // so start from silence.
    heldNotes[0].store(0, std::memory_order_relaxed);
    heldNotes[1].store(0, std::memory_order_relaxed);
}

bool FretViewAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    // Output only, mono or stereo. The host still needs a valid audio bus even
    // though every sample we write is zero.
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void FretViewAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                          juce::MidiBuffer& midiMessages) {
    juce::ScopedNoDenormals noDenormals;

    // A monitor is silent. Say so explicitly: the host hands us a buffer that
    // may contain anything, and leaving it alone would pass junk through.
    buffer.clear();

    // The entire audio-thread workload: flip bits. No allocation, no locks,
    // nothing that can block. Everything expensive happens in the editor.
    for (const auto metadata : midiMessages) {
        const auto message = metadata.getMessage();
        const int note = message.getNoteNumber();
        if (note < 0 || note > 127) continue;

        const int word = note / 64;
        const uint64_t bit = uint64_t(1) << (note % 64);

        if (message.isNoteOn()) {
            heldNotes[word].fetch_or(bit, std::memory_order_relaxed);
        } else if (message.isNoteOff()) {
            heldNotes[word].fetch_and(~bit, std::memory_order_relaxed);
        } else if (message.isAllNotesOff() || message.isAllSoundOff()) {
            // Live sends this when the transport stops. Without it, whatever
            // was sounding at the moment of the stop stays lit on the neck.
            heldNotes[0].store(0, std::memory_order_relaxed);
            heldNotes[1].store(0, std::memory_order_relaxed);
        }
    }

    // We accept MIDI but produce none. Clearing avoids echoing the input back
    // into the host, which some hosts would treat as us generating notes.
    midiMessages.clear();
}

std::vector<int> FretViewAudioProcessor::heldNotesSnapshot() const {
    std::vector<int> notes;
    for (int word = 0; word < 2; ++word) {
        const uint64_t bits = heldNotes[word].load(std::memory_order_relaxed);
        if (bits == 0) continue;
        for (int i = 0; i < 64; ++i) {
            if (bits & (uint64_t(1) << i)) notes.push_back(word * 64 + i);
        }
    }
    return notes;
}

void FretViewAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    // Persist the view settings so a saved Live set reopens as the user left it.
    juce::ValueTree state("FretView");
    state.setProperty("instrument", instrument.load(), nullptr);
    state.setProperty("displayMode", displayMode.load(), nullptr);
    state.setProperty("showNoteNames", showNoteNames.load(), nullptr);
    state.setProperty("tuningIndex", tuningIndex.load(), nullptr);

    juce::MemoryOutputStream stream(destData, false);
    state.writeToStream(stream);
}

void FretViewAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    const auto state = juce::ValueTree::readFromData(data, static_cast<size_t>(sizeInBytes));
    if (!state.isValid()) return;

    instrument.store(state.getProperty("instrument", 0));
    displayMode.store(state.getProperty("displayMode", 0));
    showNoteNames.store(state.getProperty("showNoteNames", false));
    tuningIndex.store(state.getProperty("tuningIndex", 0));
}

juce::AudioProcessorEditor* FretViewAudioProcessor::createEditor() {
    return new FretViewAudioProcessorEditor(*this);
}

// The host calls this to instantiate the plugin.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new FretViewAudioProcessor();
}
