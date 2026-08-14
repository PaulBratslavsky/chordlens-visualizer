#include "ui/ChordBoxes.h"

#include <algorithm>

namespace {

/** Frets spanned by a diagram — the reach of a hand, as in a chord book. */
constexpr int kFretsInBox = 5;

const juce::Colour kBackground{0xff0e1014};
const juce::Colour kGrid{0xff6e6a66};
const juce::Colour kNut{0xffe8e6e3};
const juce::Colour kNoteFill{0xff4aa3ff};
const juce::Colour kRootFill{0xffffa64a};
const juce::Colour kText{0xffd8d8de};
const juce::Colour kDim{0xff7c7c85};

/**
 * Which frets a diagram shows. A shape with open strings is drawn from the
 * nut; anything else starts at the hand position and says so with a "5fr"
 * label, exactly as a chord book does.
 */
int windowStart(const fretview::Voicing& voicing) {
    const bool hasOpen =
        std::find(voicing.frets.begin(), voicing.frets.end(), 0) != voicing.frets.end();
    return (hasOpen || voicing.position <= 1) ? 1 : voicing.position;
}

int lowestSounding(const fretview::Voicing& voicing) {
    for (int s = 0; s < static_cast<int>(voicing.frets.size()); ++s) {
        if (voicing.frets[s] != fretview::kMuted) return s;
    }
    return -1;
}

}  // namespace

void ChordBoxes::setVoicings(const std::vector<fretview::Voicing>& newVoicings,
                             const fretview::Tuning& newTuning) {
    voicings = newVoicings;
    tuning = newTuning;
    repaint();
}

void ChordBoxes::clear() {
    voicings.clear();
    repaint();
}

void ChordBoxes::paintBox(juce::Graphics& g, const fretview::Voicing& voicing,
                          juce::Rectangle<float> bounds) const {
    const int strings = static_cast<int>(voicing.frets.size());
    if (strings < 2) return;

    const int start = windowStart(voicing);

    auto area = bounds;
    auto labelRow = area.removeFromTop(20.0f);   // the "x32010" chart
    area.removeFromBottom(16.0f);                // room for the "5fr" label

    const float stringGap = area.getHeight() / static_cast<float>(strings - 1);
    const float fretW = area.getWidth() / static_cast<float>(kFretsInBox);

    // String 0 is the lowest-pitched and sits at the bottom, as it does when
    // you look down at the neck.
    const auto stringY = [&](int s) {
        return area.getBottom() - static_cast<float>(s) * stringGap;
    };
    const auto fretX = [&](int fret) {
        return area.getX() + (static_cast<float>(fret - start) + 0.5f) * fretW;
    };

    g.setColour(kText);
    g.setFont(juce::FontOptions(14.0f, juce::Font::bold));
    g.drawText(juce::String(fretview::voicingToString(voicing)), labelRow,
               juce::Justification::centred);

    // Grid: strings horizontal, frets vertical.
    g.setColour(kGrid);
    for (int s = 0; s < strings; ++s) {
        g.fillRect(area.getX(), stringY(s) - 0.5f, area.getWidth(), 1.0f);
    }
    for (int f = 1; f <= kFretsInBox; ++f) {
        g.fillRect(area.getX() + static_cast<float>(f) * fretW - 0.5f, area.getY(), 1.0f,
                   area.getHeight());
    }

    // The nut is a thick bar, but only when the diagram actually starts there.
    if (start == 1) {
        g.setColour(kNut);
        g.fillRect(area.getX() - 2.5f, area.getY(), 3.5f, area.getHeight());
    } else {
        g.setColour(kGrid);
        g.fillRect(area.getX(), area.getY(), 1.0f, area.getHeight());
        g.setColour(kDim);
        g.setFont(juce::FontOptions(11.0f));
        g.drawText(juce::String(start) + "fr",
                   juce::Rectangle<float>(area.getX() - 6.0f, area.getBottom() + 1.0f,
                                          40.0f, 14.0f),
                   juce::Justification::centredLeft);
    }

    // Open and muted strings, marked to the left of the nut.
    g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    for (int s = 0; s < strings; ++s) {
        const int fret = voicing.frets[s];
        if (fret > 0) continue;
        g.setColour(fret == fretview::kMuted ? kDim : kText);
        g.drawText(fret == fretview::kMuted ? "x" : "o",
                   juce::Rectangle<float>(area.getX() - 22.0f, stringY(s) - 8.0f, 16.0f, 16.0f),
                   juce::Justification::centred);
    }

    // A barre is one finger laid flat across the strings: one bar, not dots.
    if (voicing.hasBarre && voicing.barreFret >= start &&
        voicing.barreFret < start + kFretsInBox) {
        const float x = fretX(voicing.barreFret);
        const float y0 = stringY(voicing.barreTo);
        const float y1 = stringY(voicing.barreFrom);
        g.setColour(kNoteFill);
        g.fillRoundedRectangle(x - 5.0f, y0 - 5.0f, 10.0f, (y1 - y0) + 10.0f, 5.0f);
    }

    const int rootString = lowestSounding(voicing);
    const float radius = std::min(7.0f, stringGap * 0.42f);

    for (int s = 0; s < strings; ++s) {
        const int fret = voicing.frets[s];
        if (fret <= 0 || fret < start || fret >= start + kFretsInBox) continue;
        g.setColour(s == rootString ? kRootFill : kNoteFill);
        g.fillEllipse(fretX(fret) - radius, stringY(s) - radius, radius * 2.0f, radius * 2.0f);
    }
}

void ChordBoxes::paint(juce::Graphics& g) {
    g.fillAll(kBackground);
    if (voicings.empty()) return;

    auto bounds = getLocalBounds().toFloat().reduced(8.0f);
    const int n = static_cast<int>(voicings.size());
    const float slot = bounds.getWidth() / static_cast<float>(n);

    // Cap the box width so two grips don't stretch into a pair of billboards;
    // extra room becomes spacing instead.
    const float boxW = std::min(slot - 50.0f, 230.0f);

    for (int i = 0; i < n; ++i) {
        // The left inset leaves room for the o / x markers.
        const float x = bounds.getX() + static_cast<float>(i) * slot + (slot - boxW) * 0.5f + 24.0f;
        paintBox(g, voicings[static_cast<size_t>(i)],
                 juce::Rectangle<float>(x, bounds.getY(), boxW, bounds.getHeight()));
    }
}
