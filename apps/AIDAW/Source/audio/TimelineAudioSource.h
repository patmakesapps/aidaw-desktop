#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <vector>

#include "../ui/shared/Models.h"

namespace aidaw
{

class TimelineAudioSource : public juce::AudioSource
{
public:
    TimelineAudioSource (std::vector<TrackModel>& tracksRef, double& bpmRefIn);

    void setPlaying (bool on);
    void resetToStart();
    void requestRebuild();

    double getPlayheadBeats() const;
    void setPlayheadBeats (double beats);

    // Decaying per-track peak level for the mixer meters.
    float getTrackPeak (int trackIndex) const
    {
        if (trackIndex < 0 || trackIndex >= maxMeterTracks)
            return 0.0f;
        return trackPeaks[(size_t) trackIndex].load();
    }

    void prepareToPlay (int samplesPerBlockExpected, double sampleRateIn) override;
    void releaseResources() override;
    void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override;

private:
    struct PitchShiftState
    {
        juce::AudioBuffer<float> delay;
        int writePos { 0 };
        double phase { 0.0 };
    };

    void buildReaders();
    void processPitchShift (juce::AudioBuffer<float>& buffer,
                            int numSamples,
                            double semitones,
                            PitchShiftState& state);

    std::vector<TrackModel>& tracks;
    double& bpmRef;

    juce::AudioFormatManager fmt;
    double deviceSampleRate { 0.0 };

    std::atomic<bool> playing { false };
    std::atomic<bool> needsRebuild { true };
    std::atomic<int64> playheadSamples { 0 };
    std::atomic<double> pendingSeekBeats { 0.0 };

    std::vector<std::unique_ptr<juce::AudioFormatReaderSource>> sources;
    std::vector<std::unique_ptr<juce::ResamplingAudioSource>> resamplers;
    std::vector<double> resampleRatios;
    std::vector<float> clipGains;
    std::vector<PitchShiftState> pitchStates;
    std::vector<ClipModel*> clipModels;
    std::vector<int> clipTrackIndices;

    static constexpr int maxMeterTracks = 64;
    std::array<std::atomic<float>, maxMeterTracks> trackPeaks {};

    juce::AudioBuffer<float> scratch;
};

} // namespace aidaw
