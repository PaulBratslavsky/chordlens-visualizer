# 6. Drawing a UI

JUCE draws everything itself. A plugin UI is not native widgets — it's a
software-rendered canvas inside a window the host owns, which is why plugins
look identical across DAWs and platforms.

## Components

`juce::Component` is the base of everything: a rectangle that can paint itself,
receive mouse and keyboard events, and contain children.

```cpp
class FretboardComponent : public juce::Component {
public:
    void paint(juce::Graphics& g) override;
    void resized() override;
};
```

Two methods carry most of the work:

- **`paint`** draws. Called by the framework — never call it directly; call
  `repaint()` to request one.
- **`resized`** positions children. Called whenever bounds change. All layout
  goes here, never in the constructor.

Add children with `addAndMakeVisible(child)`. Parents own the layout; children
own their drawing.

## Layout with rectangles

JUCE's idiom is consuming a rectangle by slicing pieces off it:

```cpp
void FretViewAudioProcessorEditor::resized() {
    auto bounds = getLocalBounds().reduced(10);

    auto header = bounds.removeFromTop(56);          // header now owns 56px
    auto controls = header.removeFromRight(430);     // bounds is what's left

    tuningBox.setBounds(controls.removeFromRight(150).reduced(2, 14));
    noteNamesButton.setBounds(controls.removeFromRight(100).reduced(2, 16));
    chordModeButton.setBounds(controls.removeFromRight(80).reduced(2, 14));
    notesModeButton.setBounds(controls.removeFromRight(80).reduced(2, 14));

    chordLabel.setBounds(header.removeFromTop(34));
    notesLabel.setBounds(header);
    ...
}
```

`removeFromTop`/`Left`/`Right`/`Bottom` **mutate** the rectangle and return the
slice. Reading top to bottom tells you the layout. `reduced(dx, dy)` insets for
padding.

Because everything is computed from `getLocalBounds()`, resizing just works —
no constraints, no anchors.

## Drawing

```cpp
void FretboardComponent::paint(juce::Graphics& g) {
    g.fillAll(kBackground);
    g.setColour(kFretWire);
    g.fillRect(x - 1.0f, neck.getY(), 2.0f, neck.getHeight());
    g.fillEllipse(centre.x - r, centre.y - r, r * 2.0f, r * 2.0f);
    g.setFont(juce::FontOptions(11.0f));
    g.drawText("3", rect, juce::Justification::centred);
}
```

Set a colour, draw, set another colour, draw. Order matters — later drawing
covers earlier. FretView paints inlays, then fretwires, then the nut, then
strings, then dots, so each layer sits correctly on top of the last.

Prefer `float` rectangles for anything positioned by arithmetic; integer
rounding on a computed grid produces visibly uneven spacing.

### Map your domain to pixels in one place

Everything on a fretboard is positioned by (string, fret). That conversion
lives in exactly one function:

```cpp
juce::Point<float> FretboardComponent::positionCentre(juce::Rectangle<float> neck,
                                                      int string, int fret) const {
    const float fretWidth = neck.getWidth() / static_cast<float>(kFretsShown + 1);
    const float stringGap = neck.getHeight() / static_cast<float>(tuning.size());

    // An open note sits in the margin left of the nut; a fretted note sits
    // between its own fretwire and the one before it, as a finger would.
    const float x = fret == 0 ? neck.getX() - fretWidth * 0.5f
                              : neck.getX() + (fret - 0.5f) * fretWidth;

    // String 0 is the lowest-pitched and draws at the bottom.
    const float y = neck.getBottom() - (string + 0.5f) * stringGap;
    return {x, y};
}
```

Note dots, barre markers, and muted-string × marks all go through it. When a
bug put the × markers off the left edge of the screen, the fix was to route
them through this function too, rather than duplicating the arithmetic.

**If you find yourself computing the same coordinate two ways, that's the bug
waiting to happen.**

## Repainting

```cpp
repaint();              // whole component, next frame
repaint(dirtyRegion);   // just part of it
```

`repaint()` is a *request*. JUCE coalesces multiple requests before the next
frame, so calling it several times in a row is cheap.

FretView repaints only when the data actually changes — the setters call
`repaint()`, and the timer's diff means they aren't called on unchanged input.

## Keep the drawing dumb

`FretboardComponent` owns **no music theory**. It's handed positions and it
draws them:

```cpp
void showPositions(const std::vector<fretview::FretPosition>&, const fretview::Tuning&);
void showVoicing(const fretview::Voicing&, const fretview::Tuning&, const juce::String& label);
void clear();
```

The editor decides *what* to show; the component decides *how* it looks. That
split is what makes the next section possible.

## Testing graphics without a DAW

Because the component needs no processor, no audio, and no message loop, it can
be painted onto an offscreen image:

```cpp
juce::Image image(juce::Image::ARGB, width, height, true);
juce::Graphics g(image);
component.paintEntireComponent(g, true);

juce::PNGImageFormat png;
png.writeImageToStream(image, *stream);
```

`tools/RenderPreview.cpp` does this for both modes:

```bash
cmake --build build --target fretview_preview
./build/fretview_preview_artefacts/Release/fretview_preview /tmp
open /tmp/preview-notes.png /tmp/preview-chords.png
```

The loop for a drawing change goes from *build plugin → launch DAW → load
plugin → play a chord → squint* down to *build → look at a PNG*. This is how
the off-screen × marker bug was found, and it took seconds.

You can go further and diff the PNGs against approved reference images to catch
unintended visual changes — the same idea as snapshot testing.

## Practical notes

- **`juce::Font` is deprecated in JUCE 8** in favour of `juce::FontOptions`:
  `g.setFont(juce::FontOptions(11.0f, juce::Font::bold))`.
- **Use `dontSendNotification`** when setting a widget's initial state, or you
  fire its callback during construction.
- **Set resize limits** — hosts will happily let a user make your window 3
  pixels tall: `setResizeLimits(640, 320, 1800, 1000)`.
- **Don't touch GUI objects from `processBlock`.** Components are message-thread
  only, with no exceptions.
- **Stock widgets are fine.** FretView uses plain `TextButton`, `ToggleButton`
  and `ComboBox` in the header, and custom drawing only for the neck — the one
  place custom drawing carries meaning. Subclass `LookAndFeel` when you want a
  distinctive style across many widgets, not before.

---

**Previous:** [← MIDI](05-midi.md) ·
**Next:** [State and parameters →](07-state-and-parameters.md)
