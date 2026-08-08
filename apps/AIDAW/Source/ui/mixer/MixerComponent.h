#pragma once

#include <JuceHeader.h>
#include <functional>
#include <memory>
#include <vector>

#include "../shared/Models.h"

// FL-inspired mixer: a rail of channel strips — MASTER and EDDIE pinned on
// the left, one strip per arranger track — each with fader, pan, mute/solo,
// and live stereo meters fed by the audio engine.
class MixerComponent : public juce::Component,
                       public juce::ChangeListener,
                       private juce::Timer
{
public:
    explicit MixerComponent (std::vector<TrackModel>& tracksRef);
    ~MixerComponent() override;

    // ---- hooks wired by MainComponent ----
    std::function<float (int trackIndex)> trackPeakSource;

    std::function<float()> masterGetGainDb;
    std::function<void (float)> masterSetGainDb;
    std::function<float (int channel)> masterPeakSource;

    std::function<float()> eddieGetGainDb;
    std::function<void (float)> eddieSetGainDb;
    std::function<float()> eddieGetPan;
    std::function<void (float)> eddieSetPan;
    std::function<bool()> eddieGetMuted;
    std::function<void (bool)> eddieSetMuted;
    std::function<float()> eddieLevelSource;

    std::function<void()> onMixChanged;

    // Rebuild the track strips from the current track list.
    void refreshFromModel();

    void paint (juce::Graphics& g) override;
    void resized() override;
    void visibilityChanged() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

private:
    void timerCallback() override;
    void layoutStrips();

    class Strip;

    std::vector<TrackModel>& tracks;

    std::unique_ptr<Strip> masterStrip;
    std::unique_ptr<Strip> eddieStrip;
    std::vector<std::unique_ptr<Strip>> trackStrips;

    juce::Viewport viewport;
    juce::Component stripRail;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixerComponent)
};
