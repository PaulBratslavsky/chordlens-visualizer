#include "ui/PianoComponent.h"

#include <algorithm>

#include "core/Music.h"

namespace {

const bool kPcIsBlack[12] = {false, true, false, true, false, false,
                             true,  false, true, false, true, false};

const juce::Colour kBackground{0xff0e1014};
const juce::Colour kWhiteKey{0xffe0e0e6};
const juce::Colour kBlackKey{0xff1a1c21};
const juce::Colour kKeyEdge{0xff0a0b0e};
const juce::Colour kNoteFill{0xff4aa3ff};
const juce::Colour kRootFill{0xffffa64a};
const juce::Colour kOnKey{0xff0b0d10};
const juce::Colour kDim{0xff8a8a93};

bool isBlack(int pitch) { return kPcIsBlack[fretview::pitchClass(pitch)]; }

/** How many white keys lie below `pitch`, counting from `start`. */
int whiteIndex(int pitch, int start) {
    int n = 0;
    for (int p = start; p < pitch; ++p) {
        if (!isBlack(p)) ++n;
    }
    return n;
}

/**
 * Which keys to draw. Snapped to whole octaves so the keyboard doesn't shift
 * under your hands as you play, with a three-octave floor so a single note
 * still has context around it.
 */
struct Range {
    int start, end;
};

Range rangeFor(const std::vector<int>& notes) {
    if (notes.empty()) return {48, 83};  // C3..B5

    int lo = (notes.front() / 12) * 12;
    int hi = (notes.back() / 12) * 12 + 11;

    // Grow alternately down and up, so what you played sits near the middle of
    // the keyboard rather than pinned to one end.
    bool growDown = true;
    while (hi - lo < 35) {
        if (growDown && lo >= 24) lo -= 12;
        else hi += 12;
        growDown = !growDown;
    }
    return {lo, hi};
}

}  // namespace

void PianoComponent::setNotes(const std::vector<int>& pitches) {
    notes = pitches;
    std::sort(notes.begin(), notes.end());
    repaint();
}

void PianoComponent::setShowNoteNames(bool shouldShow) {
    if (showNoteNames == shouldShow) return;
    showNoteNames = shouldShow;
    repaint();
}

void PianoComponent::clear() {
    notes.clear();
    repaint();
}

void PianoComponent::paint(juce::Graphics& g) {
    g.fillAll(kBackground);

    const auto range = rangeFor(notes);
    const int rootPitch = notes.empty() ? -1 : notes.front();

    const auto isHeld = [this](int pitch) {
        return std::find(notes.begin(), notes.end(), pitch) != notes.end();
    };

    auto area = getLocalBounds().toFloat().reduced(6.0f);

    int whiteCount = 0;
    for (int p = range.start; p <= range.end; ++p) {
        if (!isBlack(p)) ++whiteCount;
    }
    if (whiteCount == 0) return;

    const float whiteW = area.getWidth() / static_cast<float>(whiteCount);

    // White keys first: the black ones overlap them.
    for (int p = range.start; p <= range.end; ++p) {
        if (isBlack(p)) continue;
        const float x = area.getX() + static_cast<float>(whiteIndex(p, range.start)) * whiteW;

        const bool held = isHeld(p);
        g.setColour(held ? (p == rootPitch ? kRootFill : kNoteFill) : kWhiteKey);
        g.fillRect(x + 0.5f, area.getY(), whiteW - 1.0f, area.getHeight());
        g.setColour(kKeyEdge);
        g.drawRect(x + 0.5f, area.getY(), whiteW - 1.0f, area.getHeight(), 0.5f);

        // Octave markers, so you can tell where you are on the keyboard.
        const bool isC = fretview::pitchClass(p) == 0;
        if (isC || (showNoteNames && held)) {
            g.setColour(held ? kOnKey : kDim);
            g.setFont(juce::FontOptions(10.0f, held ? juce::Font::bold : juce::Font::plain));
            g.drawText(isC ? fretview::noteName(p) : fretview::pitchClassName(p),
                       juce::Rectangle<float>(x, area.getBottom() - 16.0f, whiteW, 14.0f),
                       juce::Justification::centred);
        }
    }

    const float blackW = whiteW * 0.62f;
    const float blackH = area.getHeight() * 0.62f;

    for (int p = range.start; p <= range.end; ++p) {
        if (!isBlack(p)) continue;
        // A black key straddles the gap after the white key below it.
        const float x = area.getX() +
                        static_cast<float>(whiteIndex(p, range.start)) * whiteW - blackW * 0.5f;

        const bool held = isHeld(p);
        g.setColour(held ? (p == rootPitch ? kRootFill : kNoteFill) : kBlackKey);
        g.fillRect(x, area.getY(), blackW, blackH);

        if (showNoteNames && held) {
            g.setColour(kOnKey);
            g.setFont(juce::FontOptions(9.0f, juce::Font::bold));
            g.drawText(fretview::pitchClassName(p),
                       juce::Rectangle<float>(x, area.getY() + blackH - 14.0f, blackW, 12.0f),
                       juce::Justification::centred);
        }
    }
}
