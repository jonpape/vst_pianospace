#include "PluginEditor.h"

using namespace pianospace;

namespace
{
    constexpr int editorWidth = 820;
    constexpr int editorHeight = 350;
    constexpr int margin = 24;
    constexpr int panelTop = 88;
    constexpr int panelBottomSpace = 72;
}

PianospaceEditor::PianospaceEditor (PianospaceProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&lnf);

    addKnob (volume,    "volume",    "Volume");
    addKnob (tone,      "tone",      "Tone");
    addKnob (dynamics,  "dynamics",  "Dynamics");
    addKnob (release,   "release",   "Release");
    addKnob (keyNoise,  "keynoise",  "Key Noise");
    addKnob (drive,     "drive",     "Drive");
    addKnob (tremRate,  "tremrate",  "Trem Rate");
    addKnob (tremDepth, "tremdepth", "Trem Depth");
    addKnob (room,      "room",      "Room");

    instrumentBox.addItemList (instrumentNames(), 1);
    instrumentBox.setSelectedItemIndex ((int) processor.getInstrument(), juce::dontSendNotification);
    instrumentBox.onChange = [this]
    {
        processor.setInstrument ((Instrument) instrumentBox.getSelectedItemIndex());
        updateForInstrument();
    };
    addAndMakeVisible (instrumentBox);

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

    updateForInstrument();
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
    knob.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 20);
    knob.slider.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);

    knob.label.setText (name.toUpperCase(), juce::dontSendNotification);
    knob.label.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
    knob.label.setColour (juce::Label::textColourId, colours::textDim);
    knob.label.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (knob.label);

    knob.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processor.getParameters(), paramId, knob.slider);
}

std::vector<PianospaceEditor::Knob*> PianospaceEditor::visibleKnobs()
{
    if (shownInstrument == Instrument::rhodes)
        return { &volume, &tone, &dynamics, &release, &drive, &tremRate, &tremDepth, &room };

    return { &volume, &tone, &dynamics, &release, &keyNoise, &room };
}

void PianospaceEditor::updateForInstrument()
{
    shownInstrument = processor.getInstrument();
    const bool rhodes = shownInstrument == Instrument::rhodes;

    keyNoise.slider.setVisible (! rhodes);
    keyNoise.label.setVisible (! rhodes);

    for (auto* k : { &drive, &tremRate, &tremDepth })
    {
        k->slider.setVisible (rhodes);
        k->label.setVisible (rhodes);
    }

    qualityBox.setVisible (! rhodes);

    if (instrumentBox.getSelectedItemIndex() != (int) shownInstrument)
        instrumentBox.setSelectedItemIndex ((int) shownInstrument, juce::dontSendNotification);

    resized();
    repaint();
}

void PianospaceEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);

    auto header = getLocalBounds().reduced (margin, 0).withTrimmedTop (16).withHeight (52);

    g.setColour (colours::text);
    g.setFont (juce::Font (juce::FontOptions (26.0f, juce::Font::bold)));
    g.drawText ("Pianospace", header.removeFromTop (32), juce::Justification::centredLeft);

    g.setColour (colours::textDim);
    g.setFont (juce::Font (juce::FontOptions (13.0f)));
    g.drawText (shownInstrument == Instrument::rhodes ? "Rhodes Mark I Stage 73  |  jRhodes3d"
                                                      : "Yamaha C5 grand  |  Salamander Grand Piano",
                header, juce::Justification::centredLeft);

    // Knob panel
    auto panel = getLocalBounds().reduced (margin, 0).withTrimmedTop (panelTop).withTrimmedBottom (panelBottomSpace).toFloat();
    g.setColour (colours::panel);
    g.fillRoundedRectangle (panel, 10.0f);
    g.setColour (colours::outline);
    g.drawRoundedRectangle (panel.reduced (0.5f), 10.0f, 1.0f);

    // Progress bar while loading
    if (processor.getLoadState() == PianospaceProcessor::LoadState::loading)
    {
        auto bar = getLocalBounds().reduced (margin, 0).removeFromBottom (14).withTrimmedBottom (8).toFloat();
        g.setColour (colours::track);
        g.fillRoundedRectangle (bar, 3.0f);
        g.setColour (colours::accent);
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * processor.getLoadProgress()), 3.0f);
    }
}

void PianospaceEditor::resized()
{
    // Header controls: instrument, quality (grand only), folder. Positions
    // stay fixed when switching instruments so nothing jumps around.
    auto controls = getLocalBounds().reduced (margin, 0).withTrimmedTop (16).withHeight (52)
                        .removeFromRight (480).withSizeKeepingCentre (480, 30);

    instrumentBox.setBounds (controls.removeFromLeft (150));
    controls.removeFromLeft (10);
    qualityBox.setBounds (controls.removeFromLeft (170));
    controls.removeFromLeft (10);
    folderButton.setBounds (controls);

    // Knobs
    auto panel = getLocalBounds().reduced (margin, 0)
                     .withTrimmedTop (panelTop).withTrimmedBottom (panelBottomSpace)
                     .reduced (10, 14);

    const auto knobs = visibleKnobs();
    const int w = panel.getWidth() / (int) knobs.size();

    for (auto* k : knobs)
    {
        auto col = panel.removeFromLeft (w);
        k->label.setBounds (col.removeFromTop (20));
        k->slider.setBounds (col.reduced (2, 0));
    }

    // Status line, with the "Get samples" link on the right when needed
    auto status = getLocalBounds().reduced (margin, 0).removeFromBottom (62).withTrimmedBottom (22);
    helpButton.setBounds (status.removeFromRight (120).withSizeKeepingCentre (120, 28));
    statusLabel.setBounds (status);
}

void PianospaceEditor::timerCallback()
{
    using LS = PianospaceProcessor::LoadState;
    const auto state = processor.getLoadState();

    if (processor.getInstrument() != shownInstrument)
        updateForInstrument();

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

    const auto title = processor.getInstrument() == Instrument::rhodes
                           ? "Choose the jRhodes3d folder"
                           : "Choose the Salamander Grand Piano folder";

    chooser = std::make_unique<juce::FileChooser> (title, start);

    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto result = fc.getResult();
                              if (result != juce::File())
                                  processor.setSampleFolder (result);
                          });
}
