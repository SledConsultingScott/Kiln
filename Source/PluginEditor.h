#pragma once
#include "PluginProcessor.h"

class KilnContent;
class KilnLookAndFeel;

class KilnEditor : public juce::AudioProcessorEditor
{
public:
    explicit KilnEditor (KilnProcessor&);
    ~KilnEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int designWidth = 1000;
    static constexpr int designHeight = 700;

private:
    std::unique_ptr<KilnLookAndFeel> lnf;
    std::unique_ptr<KilnContent> content;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KilnEditor)
};
