#include "ui/FretboardComponent.h"

#include <algorithm>
#include <array>

namespace {

// A neck read left-to-right, nut at the left, low string at the bottom --
// the orientation of a chord chart turned on its side, which is how most
// fretboard diagrams in tab software are drawn.
constexpr int kFretsShown = fretview::kDefaultFretCount;
constexpr float kNutWidth = 7.0f;
constexpr float kDotRadius = 9.0f;

/** Frets that carry inlay markers on a standard neck. */
bool hasInlay(int fret) {
    switch (fret) {
        case 3: case 5: case 7: case 9: case 15: case 17: case 19: case 21:
            return true;
        default:
            return false;
    }
}
bool hasDoubleInlay(int fret) { return fret == 12 || fret == 24; }

const juce::Colour kBackground{0xff14161a};
const juce::Colour kNeck{0xff2a2320};
const juce::Colour kFretWire{0xff6e6a66};
const juce::Colour kStringColour{0xff9a958f};
const juce::Colour kInlay{0xff4a4540};
const juce::Colour kNoteFill{0xff4aa3ff};
const juce::Colour kRootFill{0xffffa64a};
const juce::Colour kTextOnDot{0xff0b0d10};

/**
 * A colour per pitch-class, arranged as a wheel so neighbouring notes are
 * visibly different -- the same note reads as the same colour wherever it
 * appears.
 */
const std::array<juce::Colour, 12> kPitchClassColours{
    juce::Colour{0xffff5f6d}, juce::Colour{0xffff8f4d}, juce::Colour{0xffffc93c},
    juce::Colour{0xfff2b134}, juce::Colour{0xff9ada4c}, juce::Colour{0xff4fd17a},
    juce::Colour{0xff2ec4b6}, juce::Colour{0xff35a7ff}, juce::Colour{0xff6b7cff},
    juce::Colour{0xff9d6bff}, juce::Colour{0xffd95fd6}, juce::Colour{0xffff4d9d},
};

/** One colour per boxed hand position, in neck order. */
const std::array<juce::Colour, 4> kBoxColours{
    juce::Colour{0xff4ade80}, juce::Colour{0xff60a5fa},
    juce::Colour{0xfffbbf24}, juce::Colour{0xffd97bf2},
};

}  // namespace

void FretboardComponent::showPositions(const std::vector<fretview::FretPosition>& newPositions,
                                       const fretview::Tuning& newTuning) {
    positions = newPositions;
    tuning = newTuning;
    voicings.clear();
    label = {};
    repaint();
}

void FretboardComponent::showVoicings(const std::vector<fretview::Voicing>& newVoicings,
                                      const fretview::Tuning& newTuning) {
    tuning = newTuning;
    voicings = newVoicings;
    positions.clear();
    label = {};
    repaint();
}

void FretboardComponent::clear() {
    positions.clear();
    voicings.clear();
    label = {};
    repaint();
}

void FretboardComponent::setShowNoteNames(bool shouldShow) {
    if (showNoteNames == shouldShow) return;
    showNoteNames = shouldShow;
    repaint();
}

juce::Point<float> FretboardComponent::positionCentre(juce::Rectangle<float> neck, int string,
                                                      int fret) const {
    const int strings = static_cast<int>(tuning.size());
    const float fretWidth = neck.getWidth() / static_cast<float>(kFretsShown + 1);
    const float stringGap = neck.getHeight() / static_cast<float>(strings);

    // An open note sits in the margin left of the nut; a fretted note sits
    // between its own fretwire and the one before it, as a finger would.
    const float x = fret == 0 ? neck.getX() - fretWidth * 0.5f
                              : neck.getX() + (static_cast<float>(fret) - 0.5f) * fretWidth;

    // String 0 is the lowest-pitched and draws at the bottom.
    const float y = neck.getBottom() - (static_cast<float>(string) + 0.5f) * stringGap;
    return {x, y};
}

void FretboardComponent::paintNeck(juce::Graphics& g, juce::Rectangle<float> neck) const {
    const int strings = static_cast<int>(tuning.size());
    const float fretWidth = neck.getWidth() / static_cast<float>(kFretsShown + 1);
    const float stringGap = neck.getHeight() / static_cast<float>(strings);

    g.setColour(kNeck);
    g.fillRect(neck);

    // Inlays sit behind everything else.
    g.setColour(kInlay);
    for (int fret = 1; fret <= kFretsShown; ++fret) {
        const float x = neck.getX() + (static_cast<float>(fret) - 0.5f) * fretWidth;
        if (hasDoubleInlay(fret)) {
            g.fillEllipse(x - 4.0f, neck.getY() + neck.getHeight() * 0.28f - 4.0f, 8.0f, 8.0f);
            g.fillEllipse(x - 4.0f, neck.getY() + neck.getHeight() * 0.72f - 4.0f, 8.0f, 8.0f);
        } else if (hasInlay(fret)) {
            g.fillEllipse(x - 4.5f, neck.getCentreY() - 4.5f, 9.0f, 9.0f);
        }
    }

    // Fretwires, then the nut as a thicker bar.
    g.setColour(kFretWire);
    for (int fret = 1; fret <= kFretsShown; ++fret) {
        const float x = neck.getX() + static_cast<float>(fret) * fretWidth;
        g.fillRect(x - 1.0f, neck.getY(), 2.0f, neck.getHeight());
    }
    g.setColour(juce::Colours::white.withAlpha(0.85f));
    g.fillRect(neck.getX() - kNutWidth, neck.getY(), kNutWidth, neck.getHeight());

    // Strings get thicker toward the bass, as they do on the instrument.
    for (int s = 0; s < strings; ++s) {
        const float y = neck.getBottom() - (static_cast<float>(s) + 0.5f) * stringGap;
        const float thickness = 1.0f + static_cast<float>(strings - 1 - s) * 0.35f;
        g.setColour(kStringColour);
        g.fillRect(neck.getX() - kNutWidth, y - thickness * 0.5f,
                   neck.getWidth() + kNutWidth, thickness);
    }

    // Fret numbers under the neck.
    g.setColour(juce::Colours::white.withAlpha(0.35f));
    g.setFont(juce::FontOptions(11.0f));
    for (int fret = 1; fret <= kFretsShown; ++fret) {
        if (!hasInlay(fret) && !hasDoubleInlay(fret)) continue;
        const float x = neck.getX() + (static_cast<float>(fret) - 0.5f) * fretWidth;
        g.drawText(juce::String(fret), juce::Rectangle<float>(x - 15.0f, neck.getBottom() + 2.0f,
                                                             30.0f, 14.0f),
                   juce::Justification::centred);
    }
}

void FretboardComponent::paintDots(juce::Graphics& g, juce::Rectangle<float> neck) const {
    const float stringGap = neck.getHeight() / static_cast<float>(tuning.size());
    const float radius = std::min(kDotRadius, stringGap * 0.45f);

    for (const auto& p : positions) {
        const auto centre = positionCentre(neck, p.string, p.fret);
        g.setColour(kNoteFill);
        g.fillEllipse(centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f);

        if (showNoteNames && radius >= 6.0f) {
            g.setColour(kTextOnDot);
            g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
            g.drawText(fretview::pitchClassName(tuning[p.string] + p.fret),
                       juce::Rectangle<float>(centre.x - radius, centre.y - radius,
                                              radius * 2.0f, radius * 2.0f),
                       juce::Justification::centred);
        }
    }
}

void FretboardComponent::paintVoicings(juce::Graphics& g, juce::Rectangle<float> neck) const {
    const float fretWidth = neck.getWidth() / static_cast<float>(kFretsShown + 1);
    const float stringGap = neck.getHeight() / static_cast<float>(tuning.size());
    const float radius = std::min(kDotRadius, stringGap * 0.45f);

    for (size_t i = 0; i < voicings.size() && i < kBoxColours.size(); ++i) {
        const auto& voicing = voicings[i];
        const auto colour = kBoxColours[i];

        const int lowFret = voicing.position > 0 ? voicing.position : 1;
        int highFret = lowFret;
        for (int f : voicing.frets) highFret = juce::jmax(highFret, f);

        const float x0 = neck.getX() + static_cast<float>(lowFret - 1) * fretWidth;
        const float x1 = neck.getX() + static_cast<float>(highFret) * fretWidth;

        // The box: this hand position, spanning the whole neck vertically.
        g.setColour(colour.withAlpha(0.8f));
        g.drawRoundedRectangle(x0, neck.getY() - 2.0f, x1 - x0, neck.getHeight() + 4.0f,
                               4.0f, 1.5f);

        g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        g.drawText("FR " + juce::String(lowFret),
                   juce::Rectangle<float>(x0 + 3.0f, neck.getY() - 17.0f, 60.0f, 14.0f),
                   juce::Justification::centredLeft);

        // A barre is one finger laid flat across a fret: show it as a bar
        // behind the dots, the way the shape actually feels to play.
        if (voicing.hasBarre) {
            const auto top = positionCentre(neck, voicing.barreTo, voicing.barreFret);
            const auto bottom = positionCentre(neck, voicing.barreFrom, voicing.barreFret);
            g.setColour(juce::Colours::white.withAlpha(0.16f));
            g.fillRoundedRectangle(top.x - radius, top.y - radius, radius * 2.0f,
                                   (bottom.y - top.y) + radius * 2.0f, radius);
        }

        // Muted strings, marked at the left edge of this box.
        g.setColour(juce::Colours::white.withAlpha(0.4f));
        g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
        for (int s = 0; s < static_cast<int>(voicing.frets.size()); ++s) {
            if (voicing.frets[s] != fretview::kMuted) continue;
            const float y = neck.getBottom() - (static_cast<float>(s) + 0.5f) * stringGap;
            g.drawText("x", juce::Rectangle<float>(x0 - 18.0f, y - 8.0f, 16.0f, 16.0f),
                       juce::Justification::centred);
        }

        for (int s = 0; s < static_cast<int>(voicing.frets.size()); ++s) {
            if (voicing.frets[s] == fretview::kMuted) continue;
            const auto centre = positionCentre(neck, s, voicing.frets[s]);
            const int pc = fretview::pitchClass(tuning[s] + voicing.frets[s]);

            g.setColour(kPitchClassColours[static_cast<size_t>(pc)]);
            g.fillEllipse(centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f);

            if (radius >= 6.0f) {
                g.setColour(kTextOnDot);
                g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
                g.drawText(fretview::pitchClassName(tuning[s] + voicing.frets[s]),
                           juce::Rectangle<float>(centre.x - radius, centre.y - radius,
                                                  radius * 2.0f, radius * 2.0f),
                           juce::Justification::centred);
            }
        }
    }
}

void FretboardComponent::paint(juce::Graphics& g) {
    g.fillAll(kBackground);

    // Leave room for the open-string column on the left and fret numbers below.
    auto bounds = getLocalBounds().toFloat().reduced(4.0f);
    if (label.isNotEmpty()) {
        g.setColour(juce::Colours::white.withAlpha(0.55f));
        g.setFont(juce::FontOptions(12.0f));
        g.drawText(label, bounds.removeFromTop(16.0f).toNearestInt(),
                   juce::Justification::centredLeft);
    }
    bounds.removeFromBottom(16.0f);
    // Neck mode labels each boxed position above the neck; leave it room.
    if (!voicings.empty()) bounds.removeFromTop(16.0f);
    const auto neck = bounds.withTrimmedLeft(38.0f).withTrimmedRight(6.0f);

    paintNeck(g, neck);
    if (voicings.empty()) paintDots(g, neck);
    else paintVoicings(g, neck);
}
