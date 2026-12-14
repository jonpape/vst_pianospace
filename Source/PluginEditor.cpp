#include "PluginEditor.h"

using namespace pianospace;

namespace
{
    constexpr int editorWidth = 760;
    constexpr int editorHeight = 330;
}

PianospaceEditor::PianospaceEditor (PianospaceProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&lnf);

    addKnob (volume,   "volume",   "Volume");
    addKnob (tone,     "tone",     "Tone");
    addKnob (dynamics, "dynamics", "Dynamics");
    addKnob (release,  "release",  "Release");
    addKnob (keyNoise, "keynoise", "Key Noise");
    addKnob (room,     "room",     "Room");

    qualityBox.addItemList (qualityNames(), 1);
    qualityBox.setSelectedItemIndex ((int) processor.getQuality(), juce::dontSendNotification);
    qualityBox.setTooltip ("Velocity layers to load. More layers sound smoother but use more memory.");
    qualityBox.onChange = [this] { processor.setQuality ((Quality) qualityBox.getSelectedItemIndex()); };
    addAndMakeVisible (qualityBox);

    folderButton.onClick = [this] { chooseFolder(); };
    addAndMakeVisible (folderButton);

    helpButton.onClick = []
    {
        juce::URL ("https://github.com/jonpape/vst_pianospace#getting-the-samples").launchInDefaultBrowser();
    };
    addAndMakeVisible (helpButton);

    statusLabel.setFont (juce::Font (juce::FontOptions (13.0f)));
    statusLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (statusLabel);

    setSize (editorWidth, editorHeight);

    // Opening the editor counts as wanting to play, so make sure the
    // samples are on their way even if the host hasn't started audio yet.
    processor.ensureSamplesRequested();

    timerCallback();
    startTimerHz (10);
}

PianospaceEditor::~PianospaceEditor()
{
    setLookAndFeel (nullptr);
}

void PianospaceEditor::addKnob (Knob& knob, const juce::String& paramId, const juce::String& name)
{
    // Parent the slider first so its text box is built with our look and feel.
    addAndMakeVisible (knob.slider);
    knob.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    knob.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 110, 20);
    knob.slider.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);

    knob.label.setText (name.toUpperCase(), juce::dontSendNotification);
    knob.label.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
    knob.label.setColour (juce::Label::textColourId, colours::textDim);
    knob.label.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (knob.label);

    knob.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processor.getParameters(), paramId, knob.slider);
}

void PianospaceEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);

    auto area = getLocalBounds().reduced (24, 18);
    auto header = area.removeFromTop (44);

    g.setColour (colours::text);
    g.setFont (juce::Font (juce::FontOptions (26.0f, juce::Font::bold)));
    g.drawText ("Pianospace", header.removeFromLeft (190), juce::Justification::centredLeft);

    g.setColour (colours::textDim);
    g.setFont (juce::Font (juce::FontOptions (13.0f)));
    g.drawText ("Salamander Grand  |  Yamaha C5", header.withTrimmedRight (320), juce::Justification::centredLeft);

    // Knob panel
    auto panel = getLocalBounds().reduced (24, 0).withTrimmedTop (74).withTrimmedBottom (72).toFloat();
    g.setColour (colours::panel);
    g.fillRoundedRectangle (panel, 10.0f);
    g.setColour (colours::outline);
    g.drawRoundedRectangle (panel.reduced (0.5f), 10.0f, 1.0f);

    // Progress bar while loading
    if (processor.getLoadState() == PianospaceProcessor::LoadState::loading)
    {
        auto bar = getLocalBounds().reduced (24, 0).removeFromBottom (14).withTrimmedBottom (8).toFloat();
        g.setColour (colours::track);
        g.fillRoundedRectangle (bar, 3.0f);
        g.setColour (colours::accent);
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * processor.getLoadProgress()), 3.0f);
    }
}

void PianospaceEditor::resized()
{
    auto area = getLocalBounds().reduced (24, 18);

    // Header controls, right-aligned
    auto header = area.removeFromTop (44);
    auto controls = header.removeFromRight (310).withSizeKeepingCentre (310, 30);
    qualityBox.setBounds (controls.removeFromLeft (170));
    controls.removeFromLeft (10);
    folderButton.setBounds (controls);

    // Knobs
    auto panel = getLocalBounds().reduced (24, 0).withTrimmedTop (74).withTrimmedBottom (72).reduced (12, 14);
    Knob* knobs[] = { &volume, &tone, &dynamics, &release, &keyNoise, &room };
    const int w = panel.getWidth() / 6;

    for (auto* k : knobs)
    {
        auto col = panel.removeFromLeft (w);
        k->label.setBounds (col.removeFromTop (20));
        k->slider.setBounds (col.reduced (4, 0));
    }

    // Status line, with the "Get samples" link on the right when needed
    auto status = getLocalBounds().reduced (24, 0).removeFromBottom (62).withTrimmedBottom (22);
    helpButton.setBounds (status.removeFromRight (120).withSizeKeepingCentre (120, 28));
    statusLabel.setBounds (status);
}

void PianospaceEditor::timerCallback()
{
    using LS = PianospaceProcessor::LoadState;
    const auto state = processor.getLoadState();

    juce::String text = processor.getStatusText();
    if (state == LS::loading)
        text = "Loading samples...  " + juce::String (juce::roundToInt (processor.getLoadProgress() * 100.0f)) + "%";

    statusLabel.setText (text, juce::dontSendNotification);
    statusLabel.setColour (juce::Label::textColourId,
                           state == LS::missing ? colours::warning
                                                : state == LS::ready ? colours::textDim : colours::text);

    helpButton.setVisible (state == LS::missing);

    if (qualityBox.getSelectedItemIndex() != (int) processor.getQuality())
        qualityBox.setSelectedItemIndex ((int) processor.getQuality(), juce::dontSendNotification);

    if (state == LS::loading || state != lastState)
        repaint();

    lastState = state;
}

void PianospaceEditor::chooseFolder()
{
    auto start = processor.getSampleFolder();
    if (! start.isDirectory())
        start = juce::File::getSpecialLocation (juce::File::userMusicDirectory);

    chooser = std::make_unique<juce::FileChooser> ("Choose the Salamander Grand Piano folder", start);

    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto result = fc.getResult();
                              if (result != juce::File())
                                  processor.setSampleFolder (result);
                          });
}
