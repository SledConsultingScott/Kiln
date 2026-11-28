// Renders the Kiln editor to PNG files (software renderer, no display needed).
#include "PluginEditor.h"

static void save (juce::Component& c, const juce::String& path)
{
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
    juce::File f (path);
    f.deleteFile();
    juce::FileOutputStream out (f);
    juce::PNGImageFormat png;
    png.writeImageToStream (img, out);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::String outDir = argc > 1 ? argv[1] : ".";
    const int program = argc > 2 ? juce::String (argv[2]).getIntValue() : 5;

    KilnProcessor proc;
    proc.setPlayConfigDetails (2, 2, 48000.0, 512);
    proc.prepareToPlay (48000.0, 512);
    proc.setCurrentProgram (program);
    proc.toggleModulation (kiln::targetIndexForParam (kiln::bandId (0, "drive")), 1);

    juce::AudioBuffer<float> buf (2, 512);
    juce::Random rng (7);
    juce::MidiBuffer midi;
    for (int blk = 0; blk < 200; ++blk)
    {
        for (int i = 0; i < 512; ++i)
        {
            const double t = (blk * 512 + i) / 48000.0;
            float v = 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * 110.0 * t)
                    + 0.12f * (float) std::sin (juce::MathConstants<double>::twoPi * 1800.0 * t)
                    + 0.08f * (rng.nextFloat() * 2.0f - 1.0f);
            buf.setSample (0, i, v); buf.setSample (1, i, v);
        }
        proc.processBlock (buf, midi);
    }

    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    ed->setSize (1000, 700);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
    save (*ed, outDir + "/kiln_full.png");
    ed->setSize (700, 490);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
    save (*ed, outDir + "/kiln_small.png");
    ed = nullptr;
    return 0;
}
