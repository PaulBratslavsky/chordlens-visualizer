// Renders the fretboard to PNG files without a plugin host.
//
// A GUI component is normally only observable by loading the plugin into a DAW
// and playing something, which is a slow and awkward loop for iterating on
// drawing code. FretboardComponent takes positions and draws them -- it needs
// no processor, no audio, and no message loop -- so it can be painted straight
// onto an offscreen image and written out.
//
// Build and run:  cmake --build build --target fretview_preview && ./build/tools/fretview_preview

#include <juce_gui_basics/juce_gui_basics.h>

#include "core/Chords.h"
#include "core/Music.h"
#include "core/Voicings.h"
#include "ui/ChordBoxes.h"
#include "ui/PianoComponent.h"
#include "ui/FretboardComponent.h"

namespace {

void writePng(juce::Component& component, int width, int height, const juce::String& path) {
    component.setBounds(0, 0, width, height);

    juce::Image image(juce::Image::ARGB, width, height, true);
    juce::Graphics g(image);
    component.paintEntireComponent(g, true);

    juce::File file(path);
    file.deleteFile();
    if (auto stream = file.createOutputStream()) {
        juce::PNGImageFormat png;
        png.writeImageToStream(image, *stream);
    }
    juce::Logger::writeToLog("wrote " + path);
}

}  // namespace

int main(int argc, char* argv[]) {
    const juce::ScopedJuceInitialiser_GUI juceInit;

    const juce::String outDir = argc > 1 ? juce::String(argv[1]) : juce::String(".");
    const auto& tuning = fretview::kStandardGuitar;

    // Notes mode: a C major triad, every position on the neck lit.
    {
        FretboardComponent board;
        board.setShowNoteNames(true);
        board.showPositions(fretview::fretPositionsFor({60, 64, 67}, tuning), tuning);
        writePng(board, 940, 150, outDir + "/preview-notes.png");
    }

    // Chord mode: grips for a chord, side by side as a chord book shows them.
    for (const auto* symbol : {"C", "Am7", "F"}) {
        ChordBoxes boxes;
        boxes.setVoicings(fretview::voicingsFor(symbol, tuning, fretview::kDefaultFretCount, 5),
                          tuning);
        writePng(boxes, 940, 260,
                 outDir + "/preview-chords-" + juce::String(symbol) + ".png");
    }

    // Neck mode: every grip for the chord, boxed on one neck.
    {
        FretboardComponent board;
        board.showVoicings(fretview::voicingsFor("B", tuning, fretview::kDefaultFretCount, 3),
                           tuning);
        writePng(board, 940, 190, outDir + "/preview-neck-shapes.png");
    }

    // Piano: the same C major triad, plus a wider voicing to show the range
    // snapping to whole octaves.
    {
        PianoComponent keys;
        keys.setShowNoteNames(true);
        keys.setNotes({60, 64, 67});
        writePng(keys, 940, 150, outDir + "/preview-piano.png");

        keys.setNotes({41, 60, 64, 69, 76});
        writePng(keys, 940, 150, outDir + "/preview-piano-wide.png");
    }

    return 0;
}
