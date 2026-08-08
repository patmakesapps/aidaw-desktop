#pragma once

#include <JuceHeader.h>
#include <atomic>

namespace aidaw
{

// Final gain stage between the app's mix bus and the audio device.
// Owns the master fader value and feeds the master meters.
class MasterBusSource : public juce::AudioSource
{
public:
    explicit MasterBusSource (juce::AudioSource& sourceIn) : source (sourceIn) {}

    void prepareToPlay (int samplesPerBlockExpected, double sampleRate) override
    {
        source.prepareToPlay (samplesPerBlockExpected, sampleRate);
    }

    void releaseResources() override
    {
        source.releaseResources();
    }

    void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override
    {
        source.getNextAudioBlock (info);

        if (info.buffer == nullptr || info.numSamples <= 0)
            return;

        const float target = juce::Decibels::decibelsToGain (gainDb.load(), -60.0f);
        const int channels = info.buffer->getNumChannels();

        for (int ch = 0; ch < channels; ++ch)
            info.buffer->applyGainRamp (ch, info.startSample, info.numSamples, lastGain, target);
        lastGain = target;

        for (int ch = 0; ch < juce::jmin (2, channels); ++ch)
        {
            const float mag = info.buffer->getMagnitude (ch, info.startSample, info.numSamples);
            peaks[(size_t) ch].store (juce::jmax (mag, peaks[(size_t) ch].load() * 0.82f));
        }
    }

    void setGainDb (float db)          { gainDb.store (juce::jlimit (-60.0f, 12.0f, db)); }
    float getGainDb() const            { return gainDb.load(); }
    float getPeak (int channel) const  { return peaks[(size_t) juce::jlimit (0, 1, channel)].load(); }

private:
    juce::AudioSource& source;
    std::atomic<float> gainDb { 0.0f };
    float lastGain { 1.0f };
    std::atomic<float> peaks[2] { 0.0f, 0.0f };
};

} // namespace aidaw
