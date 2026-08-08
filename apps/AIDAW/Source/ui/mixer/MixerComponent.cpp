#include "MixerComponent.h"

#include "../shared/Theme.h"
#include "../shared/ThemeManager.h"

#include <cmath>

namespace
{
constexpr int stripW = 96;
constexpr int stripGap = 6;
constexpr int railPad = 8;

float levelToNorm (float level)
{
    const float db = juce::Decibels::gainToDecibels (level, -60.0f);
    return juce::jmap (juce::jlimit (-60.0f, 0.0f, db), -60.0f, 0.0f, 0.0f, 1.0f);
}
} // namespace

// ============================================================== Strip

class MixerComponent::Strip : public juce::Component
{
public:
    enum class Kind { master, eddie, track };

    // ---- bindings ----
    std::function<float()> getGainDb;
    std::function<void (float)> setGainDb;
    std::function<float()> getPan;          // null -> no pan knob
    std::function<void (float)> setPan;
    std::function<bool()> getMuted;         // null -> no mute button
    std::function<void (bool)> setMuted;
    std::function<bool()> getSoloed;        // null -> no solo button
    std::function<void (bool)> setSoloed;
    std::function<float (int channel)> meter;
    std::function<void()> onChanged;

    Strip (Kind kindIn, juce::String titleIn, int badgeIn = -1)
        : kind (kindIn), title (std::move (titleIn)), badge (badgeIn)
    {
        fader.setSliderStyle (juce::Slider::LinearVertical);
        fader.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        fader.setRange (-60.0, 6.0, 0.1);
        fader.setSkewFactorFromMidPoint (-12.0);
        fader.setDoubleClickReturnValue (true, 0.0);
        fader.onValueChange = [this]
        {
            if (setGainDb)
                setGainDb ((float) fader.getValue());
            if (onChanged)
                onChanged();
            repaint();
        };
        addAndMakeVisible (fader);

        pan.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        pan.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        pan.setRange (-1.0, 1.0, 0.01);
        pan.setDoubleClickReturnValue (true, 0.0);
        pan.setTooltip ("Pan");
        pan.onValueChange = [this]
        {
            if (setPan)
                setPan ((float) pan.getValue());
            if (onChanged)
                onChanged();
        };
        addChildComponent (pan);

        mute.setButtonText ("M");
        mute.setClickingTogglesState (true);
        mute.setTooltip ("Mute");
        mute.onClick = [this]
        {
            if (setMuted)
                setMuted (mute.getToggleState());
            if (onChanged)
                onChanged();
        };
        addChildComponent (mute);

        solo.setButtonText ("S");
        solo.setClickingTogglesState (true);
        solo.setTooltip ("Solo");
        solo.onClick = [this]
        {
            if (setSoloed)
                setSoloed (solo.getToggleState());
            if (onChanged)
                onChanged();
        };
        addChildComponent (solo);

        refreshColours();
    }

    void refresh()
    {
        if (getGainDb)
            fader.setValue (getGainDb(), juce::dontSendNotification);

        pan.setVisible (getPan != nullptr);
        if (getPan)
            pan.setValue (getPan(), juce::dontSendNotification);

        mute.setVisible (getMuted != nullptr);
        if (getMuted)
            mute.setToggleState (getMuted(), juce::dontSendNotification);

        solo.setVisible (getSoloed != nullptr);
        if (getSoloed)
            solo.setToggleState (getSoloed(), juce::dontSendNotification);

        repaint();
    }

    void refreshColours()
    {
        auto styleToggle = [] (juce::TextButton& b, juce::uint32 onColour)
        {
            b.setColour (juce::TextButton::buttonColourId, juce::Colour (Theme::colBtnIdle));
            b.setColour (juce::TextButton::buttonOnColourId, juce::Colour (onColour));
            b.setColour (juce::TextButton::textColourOffId, juce::Colour (Theme::colTextDim));
            b.setColour (juce::TextButton::textColourOnId, juce::Colours::black.withAlpha (0.8f));
        };
        styleToggle (mute, Theme::colDanger);
        styleToggle (solo, Theme::colAccent2);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 8);
        r.removeFromTop (22);                        // title (painted)

        if (getPan != nullptr)
            pan.setBounds (r.removeFromTop (44).withSizeKeepingCentre (40, 40));
        else
            r.removeFromTop (10);

        auto bottom = r.removeFromBottom (24);
        r.removeFromBottom (4);
        const int btnW = (bottom.getWidth() - 4) / 2;
        if (getSoloed != nullptr)
        {
            mute.setBounds (bottom.removeFromLeft (btnW));
            bottom.removeFromLeft (4);
            solo.setBounds (bottom);
        }
        else
        {
            mute.setBounds (bottom.withSizeKeepingCentre (btnW, bottom.getHeight()));
        }

        r.removeFromBottom (18);                     // dB readout (painted)
        meterBounds = r.removeFromRight (16).reduced (2, 4).toFloat();
        fader.setBounds (r);
    }

    void paint (juce::Graphics& g) override
    {
        const auto accent = juce::Colour (kind == Kind::master ? Theme::colAccent2
                                                               : Theme::colAccent);

        auto bg = getLocalBounds().toFloat();
        g.setColour (juce::Colour (Theme::colBgPanel));
        g.fillRoundedRectangle (bg, 8.0f);
        g.setColour (kind == Kind::track ? juce::Colour (Theme::colBtnStroke)
                                         : accent.withAlpha (0.45f));
        g.drawRoundedRectangle (bg.reduced (0.5f), 8.0f, 1.0f);

        // title + badge
        auto titleArea = getLocalBounds().reduced (8, 8).removeFromTop (22);
        if (badge >= 0)
        {
            auto badgeArea = titleArea.removeFromLeft (18);
            g.setColour (accent.withAlpha (0.22f));
            g.fillRoundedRectangle (badgeArea.reduced (0, 2).toFloat(), 4.0f);
            g.setColour (accent);
            g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
            g.drawText (juce::String (badge), badgeArea, juce::Justification::centred);
            titleArea.removeFromLeft (4);
        }
        g.setColour (juce::Colour (kind == Kind::track ? Theme::colText : 0xFFFFFFFF)
                         .withAlpha (kind == Kind::track ? 0.85f : 1.0f));
        g.setFont (juce::Font (juce::FontOptions (12.5f, juce::Font::bold)));
        g.drawText (title, titleArea, juce::Justification::centredLeft);

        // stereo meter
        {
            g.setColour (juce::Colour (Theme::colBgMain));
            g.fillRoundedRectangle (meterBounds, 3.0f);

            const int chans = 2;
            const float barW = (meterBounds.getWidth() - 2.0f) / (float) chans;
            for (int ch = 0; ch < chans; ++ch)
            {
                const float level = meter ? meter (ch) : 0.0f;
                const float norm = levelToNorm (level);
                if (norm <= 0.001f)
                    continue;

                auto bar = juce::Rectangle<float> (meterBounds.getX() + 1.0f + barW * (float) ch,
                                                   meterBounds.getY(),
                                                   barW - 1.0f,
                                                   meterBounds.getHeight())
                               .withTrimmedTop (meterBounds.getHeight() * (1.0f - norm));

                juce::ColourGradient grad (accent.withAlpha (0.85f),
                                           bar.getCentreX(), meterBounds.getBottom(),
                                           level >= 0.98f ? juce::Colour (Theme::colDanger)
                                                          : accent.brighter (0.4f),
                                           bar.getCentreX(), meterBounds.getY(), false);
                g.setGradientFill (grad);
                g.fillRoundedRectangle (bar, 2.0f);
            }
        }

        // dB readout
        {
            auto readout = getLocalBounds().reduced (8, 8);
            readout.removeFromBottom (28);
            auto line = readout.removeFromBottom (18);
            g.setColour (juce::Colour (Theme::colTextDim));
            g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::plain)));
            const double db = fader.getValue();
            g.drawText ((db > -59.9 ? juce::String (db, 1) : juce::String ("-inf")) + " dB",
                        line, juce::Justification::centred);
        }
    }

    juce::Slider fader, pan;
    juce::TextButton mute, solo;

private:
    Kind kind;
    juce::String title;
    int badge { -1 };
    juce::Rectangle<float> meterBounds;
};

// ============================================================== MixerComponent

MixerComponent::MixerComponent (std::vector<TrackModel>& tracksRef)
    : tracks (tracksRef)
{
    setOpaque (true);
    ThemeManager::get().addChangeListener (this);

    viewport.setViewedComponent (&stripRail, false);
    viewport.setScrollBarsShown (false, true);
    addAndMakeVisible (viewport);

    masterStrip = std::make_unique<Strip> (Strip::Kind::master, "MASTER");
    addAndMakeVisible (*masterStrip);

    eddieStrip = std::make_unique<Strip> (Strip::Kind::eddie, "EDDIE");
    addAndMakeVisible (*eddieStrip);
}

MixerComponent::~MixerComponent()
{
    ThemeManager::get().removeChangeListener (this);
}

void MixerComponent::changeListenerCallback (juce::ChangeBroadcaster*)
{
    masterStrip->refreshColours();
    eddieStrip->refreshColours();
    for (auto& s : trackStrips)
        s->refreshColours();
    repaint();
}

void MixerComponent::visibilityChanged()
{
    if (isVisible())
    {
        refreshFromModel();
        startTimerHz (30);
    }
    else
    {
        stopTimer();
    }
}

void MixerComponent::timerCallback()
{
    masterStrip->repaint();
    eddieStrip->repaint();
    for (auto& s : trackStrips)
        s->repaint();
}

void MixerComponent::refreshFromModel()
{
    // ---- pinned strips ----
    masterStrip->getGainDb = masterGetGainDb;
    masterStrip->setGainDb = masterSetGainDb;
    masterStrip->meter = masterPeakSource;
    masterStrip->onChanged = [this] { if (onMixChanged) onMixChanged(); };
    masterStrip->refresh();

    eddieStrip->getGainDb = eddieGetGainDb;
    eddieStrip->setGainDb = eddieSetGainDb;
    eddieStrip->getPan = eddieGetPan;
    eddieStrip->setPan = eddieSetPan;
    eddieStrip->getMuted = eddieGetMuted;
    eddieStrip->setMuted = eddieSetMuted;
    eddieStrip->meter = [this] (int) { return eddieLevelSource ? eddieLevelSource() : 0.0f; };
    eddieStrip->onChanged = [this] { if (onMixChanged) onMixChanged(); };
    eddieStrip->refresh();

    // ---- track strips ----
    trackStrips.clear();
    for (int i = 0; i < (int) tracks.size(); ++i)
    {
        auto strip = std::make_unique<Strip> (Strip::Kind::track, tracks[(size_t) i].name, i + 1);
        auto* s = strip.get();

        auto valid = [this, i] { return i < (int) tracks.size(); };
        s->getGainDb = [this, i, valid] { return valid() ? (float) tracks[(size_t) i].gainDb : 0.0f; };
        s->setGainDb = [this, i, valid] (float db) { if (valid()) tracks[(size_t) i].gainDb = db; };
        s->getPan = [this, i, valid] { return valid() ? (float) tracks[(size_t) i].pan : 0.0f; };
        s->setPan = [this, i, valid] (float p) { if (valid()) tracks[(size_t) i].pan = p; };
        s->getMuted = [this, i, valid] { return valid() && tracks[(size_t) i].muted; };
        s->setMuted = [this, i, valid] (bool m) { if (valid()) tracks[(size_t) i].muted = m; };
        s->getSoloed = [this, i, valid] { return valid() && tracks[(size_t) i].soloed; };
        s->setSoloed = [this, i, valid] (bool m) { if (valid()) tracks[(size_t) i].soloed = m; };
        s->meter = [this, i] (int) { return trackPeakSource ? trackPeakSource (i) : 0.0f; };
        s->onChanged = [this] { if (onMixChanged) onMixChanged(); };

        stripRail.addAndMakeVisible (*s);
        s->refresh();
        trackStrips.push_back (std::move (strip));
    }

    layoutStrips();
    repaint();
}

void MixerComponent::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (Theme::colBgMain));

    if (trackStrips.empty())
    {
        g.setColour (juce::Colour (Theme::colTextDim));
        g.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::plain)));
        g.drawText ("No tracks yet — drop samples in the Composer or capture a jam.",
                    getLocalBounds().withTrimmedLeft (2 * (stripW + stripGap) + 30),
                    juce::Justification::centred);
    }

    // divider between pinned strips and the track rail
    const int dividerX = railPad + 2 * (stripW + stripGap) + 6;
    g.setColour (juce::Colour (Theme::colHeaderDiv));
    g.fillRect (dividerX, railPad, 1, getHeight() - 2 * railPad);
}

void MixerComponent::resized()
{
    layoutStrips();
}

void MixerComponent::layoutStrips()
{
    auto area = getLocalBounds().reduced (railPad);

    masterStrip->setBounds (area.removeFromLeft (stripW));
    area.removeFromLeft (stripGap);
    eddieStrip->setBounds (area.removeFromLeft (stripW));
    area.removeFromLeft (stripGap + 13);

    viewport.setBounds (area);

    const int railH = area.getHeight();
    const int railW = juce::jmax (area.getWidth(),
                                  (int) trackStrips.size() * (stripW + stripGap));
    stripRail.setSize (railW, railH);

    int x = 0;
    for (auto& s : trackStrips)
    {
        s->setBounds (x, 0, stripW, railH - (railW > area.getWidth() ? 10 : 0));
        x += stripW + stripGap;
    }
}
