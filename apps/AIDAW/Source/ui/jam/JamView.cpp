#include "JamView.h"

#include "../loops/LoopsRegistry.h"
#include "../shared/Theme.h"
#include "../shared/ThemeManager.h"

#include <cmath>

namespace
{
// FL-style two-row QWERTY mapping: semitone offset from octaveBase.
struct KeyMap { int keyChar; int semis; };

constexpr KeyMap kKeyMap[] =
{
    // Lower octave: Z row (sharps on the home row)
    { 'Z', 0 },  { 'S', 1 },  { 'X', 2 },  { 'D', 3 },  { 'C', 4 },
    { 'V', 5 },  { 'G', 6 },  { 'B', 7 },  { 'H', 8 },  { 'N', 9 },
    { 'J', 10 }, { 'M', 11 },
    // Upper octave(s): Q row (sharps on the number row)
    { 'Q', 12 }, { '2', 13 }, { 'W', 14 }, { '3', 15 }, { 'E', 16 },
    { 'R', 17 }, { '5', 18 }, { 'T', 19 }, { '6', 20 }, { 'Y', 21 },
    { '7', 22 }, { 'U', 23 }, { 'I', 24 }, { '9', 25 }, { 'O', 26 },
    { '0', 27 }, { 'P', 28 },
};

struct ScaleDef { const char* name; std::vector<int> semis; };

const std::vector<ScaleDef>& scaleDefs()
{
    static const std::vector<ScaleDef> defs =
    {
        { "Free (chromatic)", { 0,1,2,3,4,5,6,7,8,9,10,11 } },
        { "Minor",            { 0,2,3,5,7,8,10 } },
        { "Major",            { 0,2,4,5,7,9,11 } },
        { "Dorian",           { 0,2,3,5,7,9,10 } },
        { "Phrygian",         { 0,1,3,5,7,8,10 } },
        { "Lydian",           { 0,2,4,6,7,9,11 } },
        { "Mixolydian",       { 0,2,4,5,7,9,10 } },
        { "Harmonic minor",   { 0,2,3,5,7,8,11 } },
        { "Major pentatonic", { 0,2,4,7,9 } },
        { "Minor pentatonic", { 0,3,5,7,10 } },
        { "Blues",            { 0,3,5,6,7,10 } },
    };
    return defs;
}

const char* kNoteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

juce::String pitchName (int pitch)
{
    return juce::String (kNoteNames[((pitch % 12) + 12) % 12]) + juce::String (pitch / 12 - 1);
}

bool isBlackPc (int pitch)
{
    const int pc = ((pitch % 12) + 12) % 12;
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}

constexpr double kSilenceGapMs = 2500.0;
} // namespace

JamView::JamView()
{
    setOpaque (true);
    setWantsKeyboardFocus (true);
    ThemeManager::get().addChangeListener (this);

    for (int i = 0; i < 12; ++i)
        rootBox.addItem (kNoteNames[i], i + 1);
    rootBox.setSelectedId (rootNote + 1, juce::dontSendNotification);
    rootBox.onChange = [this] { rootNote = rootBox.getSelectedId() - 1; repaint(); };
    rootBox.setTooltip ("Root note for scale lock");
    addAndMakeVisible (rootBox);

    {
        int id = 1;
        for (const auto& def : scaleDefs())
            scaleBox.addItem (def.name, id++);
    }
    scaleBox.setSelectedId (scaleIndex + 1, juce::dontSendNotification);
    scaleBox.onChange = [this] { scaleIndex = scaleBox.getSelectedId() - 1; repaint(); };
    scaleBox.setTooltip ("Scale lock — every key you hit stays in key");
    addAndMakeVisible (scaleBox);

    chordBox.addItem ("Chord: off", 1);
    chordBox.addItem ("Chord: triad", 2);
    chordBox.addItem ("Chord: 7th", 3);
    chordBox.setSelectedId (1, juce::dontSendNotification);
    chordBox.onChange = [this] { chordMode = chordBox.getSelectedId() - 1; };
    chordBox.setTooltip ("One finger, full chord — stacked inside the scale");
    addAndMakeVisible (chordBox);

    quantizeBtn.setClickingTogglesState (true);
    quantizeBtn.setToggleState (quantizeOn, juce::dontSendNotification);
    quantizeBtn.onClick = [this] { quantizeOn = quantizeBtn.getToggleState(); };
    quantizeBtn.setTooltip ("Quantize captured notes to a 1/16 grid");
    addAndMakeVisible (quantizeBtn);

    auto applyOctave = [this] (int delta)
    {
        panic(); // held notes would leak note-offs across the shift
        octaveBase = juce::jlimit (12, 84, octaveBase + delta);
        octaveLabel.setText ("OCT " + juce::String (octaveBase / 12 - 1), juce::dontSendNotification);
        rebuildKeyRects();
        repaint();
    };
    octaveDown.onClick = [applyOctave] { applyOctave (-12); };
    octaveUp.onClick = [applyOctave] { applyOctave (12); };
    addAndMakeVisible (octaveDown);
    addAndMakeVisible (octaveUp);

    octaveLabel.setJustificationType (juce::Justification::centred);
    octaveLabel.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
    addAndMakeVisible (octaveLabel);

    velocityLabel.setText ("VEL", juce::dontSendNotification);
    velocityLabel.setJustificationType (juce::Justification::centredRight);
    velocityLabel.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::plain)));
    addAndMakeVisible (velocityLabel);

    velocitySlider.setSliderStyle (juce::Slider::LinearHorizontal);
    velocitySlider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    velocitySlider.setRange (1.0, 127.0, 1.0);
    velocitySlider.setValue (velocity, juce::dontSendNotification);
    velocitySlider.onValueChange = [this] { velocity = (int) velocitySlider.getValue(); };
    velocitySlider.setTooltip ("Velocity");
    addAndMakeVisible (velocitySlider);

    captureBtn.onClick = [this] { captureNow(); };
    captureBtn.setTooltip ("Turn what you just played into a loop and hear it instantly (Enter)");
    addAndMakeVisible (captureBtn);

    eddieBtn.onClick = [this] { if (onOpenSynth) onOpenSynth(); };
    eddieBtn.setTooltip ("Open Eddie and shape the sound while you play");
    addAndMakeVisible (eddieBtn);

    openCapturedBtn.onClick = [this]
    {
        if (capturedLoopId != 0 && onOpenLoop)
            onOpenLoop (capturedLoopId);
    };
    openCapturedBtn.setTooltip ("Open this loop in the MIDI editor");
    addChildComponent (openCapturedBtn);

    addToSongBtn.onClick = [this]
    {
        if (capturedLoopId != 0 && onAddToSong)
            onAddToSong (capturedLoopId);
    };
    addToSongBtn.setTooltip ("Drop this loop into the song at the playhead");
    addChildComponent (addToSongBtn);

    scopeBuffer.resize (1024, 0.0f);
    octaveLabel.setText ("OCT " + juce::String (octaveBase / 12 - 1), juce::dontSendNotification);

    startTimerHz (45);
}

JamView::~JamView()
{
    stopTimer();
    ThemeManager::get().removeChangeListener (this);
}

void JamView::changeListenerCallback (juce::ChangeBroadcaster*)
{
    repaint();
}

// ---------------------------------------------------------------- scale math

const std::vector<int>& JamView::currentScaleSemis() const
{
    return scaleDefs()[(size_t) juce::jlimit (0, (int) scaleDefs().size() - 1, scaleIndex)].semis;
}

bool JamView::isScaleLocked() const
{
    return scaleIndex != 0;
}

bool JamView::pitchInScale (int pitch) const
{
    const auto& semis = currentScaleSemis();
    const int pc = ((pitch - rootNote) % 12 + 12) % 12;
    return std::find (semis.begin(), semis.end(), pc) != semis.end();
}

int JamView::snapToScale (int pitch) const
{
    if (! isScaleLocked())
        return pitch;

    for (int delta = 0; delta <= 6; ++delta)
    {
        if (pitchInScale (pitch - delta))
            return pitch - delta;   // downward bias sounds more natural
        if (pitchInScale (pitch + delta))
            return pitch + delta;
    }
    return pitch;
}

std::vector<int> JamView::buildChord (int basePitch) const
{
    if (chordMode == 0)
        return { basePitch };

    if (! isScaleLocked())
    {
        // Chromatic fallback: plain major triad / dominant 7th.
        std::vector<int> out { basePitch, basePitch + 4, basePitch + 7 };
        if (chordMode == 2)
            out.push_back (basePitch + 10);
        return out;
    }

    const auto& semis = currentScaleSemis();
    const int n = (int) semis.size();
    const int basePc = ((basePitch - rootNote) % 12 + 12) % 12;

    int degree = 0;
    for (int i = 0; i < n; ++i)
        if (semis[(size_t) i] == basePc)
            degree = i;

    auto degreePitch = [&] (int deg)
    {
        const int wrapped = ((deg % n) + n) % n;
        const int octaves = (deg - wrapped) / n;
        return basePitch + (semis[(size_t) wrapped] + octaves * 12)
                         - semis[(size_t) ((degree % n + n) % n)];
    };

    std::vector<int> out { basePitch, degreePitch (degree + 2), degreePitch (degree + 4) };
    if (chordMode == 2)
        out.push_back (degreePitch (degree + 6));

    for (auto& p : out)
        p = juce::jlimit (0, 127, p);
    return out;
}

// ------------------------------------------------------------ sound + record

void JamView::soundOn (Hold& hold, int basePitch)
{
    soundOff (hold);

    hold.pitches = buildChord (juce::jlimit (0, 127, basePitch));
    for (int p : hold.pitches)
    {
        if (onNoteOn)
            onNoteOn (p, velocity);
        recordEvent (p, velocity, true);
        activePitches.insert (p);
    }
    hasPlayedAnything = true;
}

void JamView::soundOff (Hold& hold)
{
    for (int p : hold.pitches)
    {
        if (onNoteOff)
            onNoteOff (p);
        recordEvent (p, velocity, false);
        auto it = activePitches.find (p);
        if (it != activePitches.end())
            activePitches.erase (it);
    }
    hold.pitches.clear();
}

void JamView::recordEvent (int pitch, int vel, bool isOn)
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    events.push_back ({ now, pitch, vel, isOn });

    // Keep the rolling memory bounded: drop anything older than 3 minutes.
    if (events.size() > 4096)
    {
        const double cutoff = now - 180000.0;
        events.erase (std::remove_if (events.begin(), events.end(),
                                      [cutoff] (const JamEvent& e) { return e.timeMs < cutoff; }),
                      events.end());
    }
}

void JamView::captureNow()
{
    const double now = juce::Time::getMillisecondCounterHiRes();

    // Snapshot, closing any still-held notes at "now".
    auto working = events;
    for (const auto& [key, hold] : keyHolds)
        for (int p : hold.pitches)
            working.push_back ({ now, p, velocity, false });
    for (int p : mouseHold.pitches)
        working.push_back ({ now, p, velocity, false });

    if (working.empty())
        return;

    // Find the start of the last phrase: the first note-on after the most
    // recent stretch of >= 2.5s where nothing was sounding.
    size_t segStart = 0;
    {
        int held = 0;
        double quietSince = -1.0;
        for (size_t i = 0; i < working.size(); ++i)
        {
            const auto& e = working[i];
            if (e.on)
            {
                if (held == 0 && quietSince >= 0.0 && e.timeMs - quietSince >= kSilenceGapMs)
                    segStart = i;
                ++held;
            }
            else
            {
                held = juce::jmax (0, held - 1);
                if (held == 0)
                    quietSince = e.timeMs;
            }
        }
    }

    // Pair note-ons with their note-offs.
    const double bpm = getBpm ? juce::jmax (40.0, getBpm()) : 120.0;
    const double beatsPerMs = bpm / 60.0 / 1000.0;

    double t0 = -1.0;
    std::vector<MidiNote> notes;
    std::vector<bool> consumed (working.size(), false);

    for (size_t i = segStart; i < working.size(); ++i)
    {
        const auto& on = working[i];
        if (! on.on)
            continue;

        double offTime = now;
        for (size_t j = i + 1; j < working.size(); ++j)
        {
            if (! consumed[j] && ! working[j].on && working[j].pitch == on.pitch)
            {
                consumed[j] = true;
                offTime = working[j].timeMs;
                break;
            }
        }

        if (t0 < 0.0)
            t0 = on.timeMs;

        MidiNote note;
        note.pitch = on.pitch;
        note.velocity = juce::jlimit (1, 127, on.velocity);
        note.startBeats = (on.timeMs - t0) * beatsPerMs;
        note.lengthBeats = juce::jmax (0.0625, (offTime - on.timeMs) * beatsPerMs);

        if (quantizeOn)
        {
            constexpr double q = 0.25; // 1/16 note
            note.startBeats = std::round (note.startBeats / q) * q;
            note.lengthBeats = juce::jmax (q, std::round (note.lengthBeats / q) * q);
        }

        notes.push_back (note);
    }

    if (notes.empty())
        return;

    double endBeats = 0.0;
    for (const auto& n : notes)
        endBeats = juce::jmax (endBeats, n.startBeats + n.lengthBeats);
    const double loopLength = juce::jmax (4.0, std::ceil (endBeats / 4.0) * 4.0);

    const auto name = "Jam " + juce::Time::getCurrentTime().formatted ("%H.%M.%S");
    capturedLoopId = LoopsRegistry::instance().addLoadedLoop (0, name, juce::Time::getCurrentTime(),
                                                              loopLength, notes);
    capturedName = name;
    capturedAtMs = now;
    events.clear();

    openCapturedBtn.setVisible (true);
    addToSongBtn.setVisible (true);
    resized();
    repaint();

    // The whole point: you hear it looping back immediately.
    if (onCaptured)
        onCaptured (capturedLoopId);
}

// ------------------------------------------------------------------ keyboard

bool JamView::keyPressed (const juce::KeyPress& key)
{
    if (key.getKeyCode() == juce::KeyPress::upKey)     { octaveUp.triggerClick();   return true; }
    if (key.getKeyCode() == juce::KeyPress::downKey)   { octaveDown.triggerClick(); return true; }
    if (key.getKeyCode() == juce::KeyPress::returnKey) { captureNow();              return true; }
    return false; // space etc. bubble up to the transport
}

bool JamView::keyStateChanged (bool)
{
    bool consumed = false;

    for (const auto& m : kKeyMap)
    {
        const bool down = juce::KeyPress::isKeyCurrentlyDown (m.keyChar);
        const bool sounding = keyHolds.find (m.keyChar) != keyHolds.end();

        if (down && ! sounding)
        {
            auto& hold = keyHolds[m.keyChar];
            soundOn (hold, snapToScale (octaveBase + m.semis));
            consumed = true;
        }
        else if (! down && sounding)
        {
            soundOff (keyHolds[m.keyChar]);
            keyHolds.erase (m.keyChar);
            consumed = true;
        }
    }

    if (consumed)
        repaint (pianoArea);
    return consumed;
}

void JamView::focusLost (FocusChangeType)
{
    // Never leave notes hanging when the keyboard walks away.
    for (auto& [key, hold] : keyHolds)
        soundOff (hold);
    keyHolds.clear();
    repaint (pianoArea);
}

void JamView::visibilityChanged()
{
    if (isVisible() && isShowing())
        grabKeyboardFocus();
    else
        panic();
}

void JamView::panic()
{
    for (auto& [key, hold] : keyHolds)
        soundOff (hold);
    keyHolds.clear();
    soundOff (mouseHold);
    mousePitch = -1;
    if (onAllNotesOff)
        onAllNotesOff();
    repaint();
}

// --------------------------------------------------------------------- mouse

void JamView::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();

    const int pitch = pitchAtPosition (e.position);
    if (pitch < 0)
        return;

    mousePitch = pitch;
    soundOn (mouseHold, snapToScale (pitch));
    repaint (pianoArea);
}

void JamView::mouseDrag (const juce::MouseEvent& e)
{
    if (mousePitch < 0)
        return;

    const int pitch = pitchAtPosition (e.position);
    if (pitch >= 0 && pitch != mousePitch)
    {
        mousePitch = pitch;
        soundOn (mouseHold, snapToScale (pitch)); // soundOn releases the old chord first
        repaint (pianoArea);
    }
}

void JamView::mouseUp (const juce::MouseEvent&)
{
    if (mousePitch < 0)
        return;

    mousePitch = -1;
    soundOff (mouseHold);
    repaint (pianoArea);
}

// ------------------------------------------------------------------ geometry

void JamView::resized()
{
    auto area = getLocalBounds().reduced (14, 12);

    auto header = area.removeFromTop (34);
    eddieBtn.setBounds (header.removeFromRight (86).reduced (0, 2));
    header.removeFromRight (8);
    captureBtn.setBounds (header.removeFromRight (130).reduced (0, 0));

    area.removeFromTop (8);
    auto controls = area.removeFromTop (32);
    rootBox.setBounds (controls.removeFromLeft (64));
    controls.removeFromLeft (8);
    scaleBox.setBounds (controls.removeFromLeft (170));
    controls.removeFromLeft (8);
    chordBox.setBounds (controls.removeFromLeft (130));
    controls.removeFromLeft (8);
    quantizeBtn.setBounds (controls.removeFromLeft (72));
    controls.removeFromLeft (16);
    octaveDown.setBounds (controls.removeFromLeft (30));
    octaveLabel.setBounds (controls.removeFromLeft (58));
    octaveUp.setBounds (controls.removeFromLeft (30));

    velocitySlider.setBounds (controls.removeFromRight (140));
    velocityLabel.setBounds (controls.removeFromRight (40));

    area.removeFromTop (10);
    pianoArea = area.removeFromBottom (juce::jmax (120, area.getHeight() / 3));
    area.removeFromBottom (10);
    scopeArea = area;

    addToSongBtn.setBounds (scopeArea.getRight() - 268, scopeArea.getY() + 48, 122, 26);
    openCapturedBtn.setBounds (scopeArea.getRight() - 140, scopeArea.getY() + 48, 122, 26);

    rebuildKeyRects();
}

void JamView::rebuildKeyRects()
{
    keyRects.clear();
    if (pianoArea.isEmpty())
        return;

    const int firstPitch = juce::jlimit (0, 120, octaveBase - 12);
    const int lastPitch = juce::jlimit (firstPitch, 127, firstPitch + 48); // 4 octaves

    int whiteCount = 0;
    for (int p = firstPitch; p <= lastPitch; ++p)
        if (! isBlackPc (p))
            ++whiteCount;
    if (whiteCount == 0)
        return;

    const auto pf = pianoArea.toFloat();
    const float whiteW = pf.getWidth() / (float) whiteCount;
    const float blackW = whiteW * 0.62f;
    const float blackH = pf.getHeight() * 0.60f;

    // White keys first (so black keys sit on top for hit-testing in reverse).
    int wi = 0;
    for (int p = firstPitch; p <= lastPitch; ++p)
    {
        if (isBlackPc (p))
            continue;
        keyRects.push_back ({ p,
                              { pf.getX() + wi * whiteW, pf.getY(), whiteW, pf.getHeight() },
                              false });
        ++wi;
    }

    wi = 0;
    for (int p = firstPitch; p <= lastPitch; ++p)
    {
        if (! isBlackPc (p))
        {
            ++wi;
            continue;
        }
        const float centerX = pf.getX() + wi * whiteW;
        keyRects.push_back ({ p,
                              { centerX - blackW * 0.5f, pf.getY(), blackW, blackH },
                              true });
    }
}

int JamView::pitchAtPosition (juce::Point<float> pos) const
{
    if (! pianoArea.toFloat().contains (pos))
        return -1;

    // Black keys overlap whites — test them first.
    for (const auto& k : keyRects)
        if (k.black && k.rect.contains (pos))
            return k.pitch;
    for (const auto& k : keyRects)
        if (! k.black && k.rect.contains (pos))
            return k.pitch;
    return -1;
}

juce::String JamView::qwertyLabelForPitch (int pitch) const
{
    const int offset = pitch - octaveBase;
    for (const auto& m : kKeyMap)
        if (m.semis == offset)
            return juce::String::charToString ((juce::juce_wchar) m.keyChar);
    return {};
}

// --------------------------------------------------------------------- paint

void JamView::timerCallback()
{
    repaint (scopeArea);
    const float level = levelSource ? levelSource() : 0.0f;
    if (level > 0.004f)
        repaint (pianoArea);

    // Safety net: a key-up can be swallowed by popups — verify held keys.
    bool changed = false;
    for (auto it = keyHolds.begin(); it != keyHolds.end();)
    {
        if (! juce::KeyPress::isKeyCurrentlyDown (it->first))
        {
            soundOff (it->second);
            it = keyHolds.erase (it);
            changed = true;
        }
        else
            ++it;
    }
    if (changed)
        repaint (pianoArea);
}

void JamView::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (Theme::colBgPanel));

    const auto accent = juce::Colour (Theme::colAccent);
    const auto accent2 = juce::Colour (Theme::colAccent2);

    // ---- header ----
    {
        auto header = getLocalBounds().reduced (14, 12).removeFromTop (34);
        g.setColour (juce::Colour (Theme::colText));
        g.setFont (juce::Font (juce::FontOptions (20.0f, juce::Font::bold)));
        g.drawText ("JAM", header.removeFromLeft (58), juce::Justification::centredLeft);

        g.setColour (juce::Colour (Theme::colTextDim));
        g.setFont (juce::Font (juce::FontOptions (12.5f, juce::Font::plain)));
        g.drawText ("play (Z + Q rows)  ->  LOOP IT (Enter)  ->  it loops right back  ->  + SONG",
                    header, juce::Justification::centredLeft);
    }

    // ---- scope ----
    {
        auto sf = scopeArea.toFloat();
        g.setColour (juce::Colour (Theme::colBgMain));
        g.fillRoundedRectangle (sf, 8.0f);
        g.setColour (juce::Colour (Theme::colBtnStroke));
        g.drawRoundedRectangle (sf, 8.0f, 1.0f);

        const float level = levelSource ? levelSource() : 0.0f;

        int got = 0;
        if (scopeSource)
            got = scopeSource (scopeBuffer.data(), (int) scopeBuffer.size());

        const float midY = sf.getCentreY();
        if (got > 8)
        {
            juce::Path wave;
            const float amp = sf.getHeight() * 0.42f;
            const float dx = sf.getWidth() / (float) (got - 1);
            wave.startNewSubPath (sf.getX(), midY - scopeBuffer[0] * amp);
            for (int i = 1; i < got; ++i)
                wave.lineTo (sf.getX() + dx * i, midY - scopeBuffer[(size_t) i] * amp);

            g.setColour (accent.withAlpha (0.18f));
            g.strokePath (wave, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved));
            g.setColour (accent.withAlpha (juce::jlimit (0.45f, 1.0f, 0.45f + level * 2.0f)));
            g.strokePath (wave, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));
        }
        else if (hasPlayedAnything)
        {
            g.setColour (accent.withAlpha (0.25f));
            g.drawHorizontalLine ((int) midY, sf.getX() + 6.0f, sf.getRight() - 6.0f);
        }

        // Active note readout, big and proud.
        if (! activePitches.empty())
        {
            juce::StringArray names;
            int last = -1;
            for (int p : activePitches)
            {
                if (p == last)
                    continue;
                names.add (pitchName (p));
                last = p;
            }
            g.setColour (accent2.withAlpha (0.92f));
            g.setFont (juce::Font (juce::FontOptions (26.0f, juce::Font::bold)));
            g.drawText (names.joinIntoString ("  "),
                        scopeArea.reduced (18, 10), juce::Justification::bottomLeft);
        }
        else if (! hasPlayedAnything)
        {
            g.setColour (juce::Colour (Theme::colTextDim));
            g.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::plain)));
            g.drawText ("hit a key. play anything. then press Enter and it loops right back.",
                        scopeArea, juce::Justification::centred);
        }

        // Looping-status chip: persistent while a captured loop is cycling.
        if (capturedLoopId != 0)
        {
            auto chip = juce::Rectangle<int> (scopeArea.getRight() - 278, scopeArea.getY() + 10,
                                              268, 72);
            g.setColour (juce::Colour (Theme::colBgPanel).withAlpha (0.94f));
            g.fillRoundedRectangle (chip.toFloat(), 8.0f);
            g.setColour (accent2.withAlpha (0.8f));
            g.drawRoundedRectangle (chip.toFloat(), 8.0f, 1.2f);

            auto textRow = chip.reduced (10, 6).removeFromTop (22);

            // pulsing dot in tempo-ish time
            const float pulse = 0.55f
                + 0.45f * std::sin ((float) (juce::Time::getMillisecondCounterHiRes()
                                             - capturedAtMs) * 0.006f);
            g.setColour (accent2.withAlpha (pulse));
            g.fillEllipse (textRow.removeFromLeft (16).withSizeKeepingCentre (9, 9).toFloat());
            textRow.removeFromLeft (6);

            g.setColour (juce::Colour (Theme::colText));
            g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
            g.drawText ("LOOPING   " + capturedName + "   (space = stop)",
                        textRow, juce::Justification::centredLeft);
        }
    }

    // ---- piano ----
    {
        const float level = levelSource ? levelSource() : 0.0f;

        // Level-driven glow bar above the keys.
        auto glowStrip = juce::Rectangle<float> ((float) pianoArea.getX(),
                                                 (float) pianoArea.getY() - 7.0f,
                                                 (float) pianoArea.getWidth(), 4.0f);
        g.setColour (accent.withAlpha (juce::jlimit (0.05f, 0.85f, level * 2.4f)));
        g.fillRoundedRectangle (glowStrip, 2.0f);

        auto drawKey = [&] (const KeyRect& k)
        {
            const bool active = activePitches.count (k.pitch) > 0;
            const bool inScale = isScaleLocked() && pitchInScale (k.pitch);
            const bool isRoot = isScaleLocked()
                              && ((k.pitch - rootNote) % 12 + 12) % 12 == 0;

            auto r = k.rect.reduced (k.black ? 1.0f : 0.75f, 0.0f);

            if (k.black)
            {
                g.setColour (active ? accent : juce::Colour (Theme::colKeyBlack));
                g.fillRoundedRectangle (r.withTrimmedTop (0.0f), 3.0f);
                if (! active && inScale)
                {
                    g.setColour (accent.withAlpha (0.30f));
                    g.fillRoundedRectangle (r.removeFromBottom (5.0f), 2.0f);
                }
            }
            else
            {
                // The jam piano should read as a piano — bright ivories, not
                // the muted sidebar tint the MIDI editor's key strip uses.
                const auto ivory = juce::Colour (Theme::colText).withAlpha (1.0f)
                                       .interpolatedWith (juce::Colour (Theme::colKeyWhite), 0.18f);
                g.setColour (active ? accent.withAlpha (0.92f) : ivory);
                g.fillRect (r);
                g.setColour (juce::Colour (Theme::colKeySep).withAlpha (0.9f));
                g.drawRect (r, 0.8f);

                if (! active && inScale)
                {
                    g.setColour ((isRoot ? accent2 : accent).withAlpha (isRoot ? 0.65f : 0.28f));
                    g.fillRoundedRectangle (r.reduced (3.0f).removeFromBottom (5.0f), 2.0f);
                }
            }

            if (active)
            {
                // A soft bloom rising off the played key.
                auto bloom = k.rect.withHeight (26.0f).translated (0.0f, -27.0f).expanded (5.0f, 0.0f);
                juce::ColourGradient grad (accent.withAlpha (0.0f), bloom.getCentreX(), bloom.getY(),
                                           accent.withAlpha (0.5f), bloom.getCentreX(), bloom.getBottom(),
                                           false);
                g.setGradientFill (grad);
                g.fillRect (bloom);
            }

            // QWERTY hint on mapped keys; note names on Cs.
            const auto label = qwertyLabelForPitch (k.pitch);
            if (label.isNotEmpty())
            {
                g.setColour (k.black && ! active ? juce::Colour (Theme::colTextDim)
                                                 : juce::Colours::black.withAlpha (0.60f));
                g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
                g.drawText (label, k.rect.reduced (2.0f, 4.0f).toNearestInt(),
                            k.black ? juce::Justification::centredBottom
                                    : juce::Justification::centredBottom);
            }
            else if (! k.black && k.pitch % 12 == 0)
            {
                g.setColour (juce::Colours::black.withAlpha (0.45f));
                g.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::plain)));
                g.drawText (pitchName (k.pitch), k.rect.reduced (2.0f, 4.0f).toNearestInt(),
                            juce::Justification::centredBottom);
            }
        };

        for (const auto& k : keyRects)
            if (! k.black)
                drawKey (k);
        for (const auto& k : keyRects)
            if (k.black)
                drawKey (k);
    }
}
