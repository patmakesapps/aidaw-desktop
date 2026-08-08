#pragma once

#include <JuceHeader.h>
#include <functional>
#include <map>
#include <set>
#include <vector>

// JamView — the instant-play performance mode.
//
// The computer keyboard becomes the instrument (FL-style two-row mapping:
// Z-row = lower octave, Q-row = upper octave). Notes can be locked to a
// key/scale so nothing ever sounds wrong, a chord mode stacks in-scale
// triads/7ths under one finger, and everything played is silently recorded
// so CAPTURE can turn the last phrase into a MIDI loop after the fact.
class JamView : public juce::Component,
                public juce::ChangeListener,
                private juce::Timer
{
public:
    JamView();
    ~JamView() override;

    // Wiring to the outside world (set by MainComponent).
    std::function<void (int pitch, int velocity)> onNoteOn;
    std::function<void (int pitch)> onNoteOff;
    std::function<void()> onAllNotesOff;
    std::function<int (float* dest, int maxSamples)> scopeSource;
    std::function<float()> levelSource;
    std::function<double()> getBpm;
    std::function<void()> onOpenSynth;
    std::function<void (uint32 loopId)> onOpenLoop;
    std::function<void (uint32 loopId)> onCaptured;   // start looping it back, now
    std::function<void (uint32 loopId)> onAddToSong;

    // Release every sounding note (mode switches, focus loss, panic).
    void panic();

    void paint (juce::Graphics& g) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress& key) override;
    bool keyStateChanged (bool isKeyDown) override;
    void focusLost (FocusChangeType cause) override;
    void visibilityChanged() override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

private:
    void timerCallback() override;

    // ---- scale / chord helpers ----
    const std::vector<int>& currentScaleSemis() const;
    bool isScaleLocked() const;
    bool pitchInScale (int pitch) const;
    int  snapToScale (int pitch) const;
    std::vector<int> buildChord (int basePitch) const;

    // ---- sounding + capture bookkeeping ----
    struct Hold { std::vector<int> pitches; };

    void soundOn (Hold& hold, int basePitch);
    void soundOff (Hold& hold);
    void recordEvent (int pitch, int velocity, bool isOn);
    void captureNow();

    // ---- piano geometry ----
    struct KeyRect
    {
        int pitch { 0 };
        juce::Rectangle<float> rect;
        bool black { false };
    };

    void rebuildKeyRects();
    int pitchAtPosition (juce::Point<float> pos) const;
    juce::String qwertyLabelForPitch (int pitch) const;

    // ---- UI children ----
    juce::ComboBox rootBox, scaleBox, chordBox;
    juce::TextButton quantizeBtn { "Q 1/16" };
    juce::TextButton octaveDown { "-" }, octaveUp { "+" };
    juce::Label octaveLabel;
    juce::Slider velocitySlider;
    juce::Label velocityLabel;
    juce::TextButton captureBtn { "LOOP IT" };
    juce::TextButton eddieBtn { "EDDIE" };
    juce::TextButton openCapturedBtn { "EDIT" };
    juce::TextButton addToSongBtn { "+ SONG" };

    // ---- state ----
    int rootNote { 0 };            // 0 = C
    int scaleIndex { 1 };          // default: Minor — instant dark-pretty vibes
    int chordMode { 0 };           // 0 off, 1 triad, 2 seventh
    bool quantizeOn { true };
    int octaveBase { 48 };         // C3 — Z row starts here
    int velocity { 100 };

    std::map<int, Hold> keyHolds;  // QWERTY keycode -> sounding pitches
    Hold mouseHold;
    int mousePitch { -1 };

    std::multiset<int> activePitches;

    struct JamEvent
    {
        double timeMs { 0.0 };
        int pitch { 60 };
        int velocity { 100 };
        bool on { true };
    };
    std::vector<JamEvent> events;
    bool hasPlayedAnything { false };

    // captured-loop confirmation chip
    uint32 capturedLoopId { 0 };
    juce::String capturedName;
    double capturedAtMs { 0.0 };

    // cached geometry / scope
    juce::Rectangle<int> scopeArea, pianoArea;
    std::vector<KeyRect> keyRects;
    std::vector<float> scopeBuffer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (JamView)
};
