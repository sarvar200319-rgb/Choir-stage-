#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "ChoirEngine.h"

namespace ids
{
inline const char* const groupPrefix[choir::kGroups] = { "sop", "alto", "ten", "bass" };
inline const char* const groupName[choir::kGroups] = { "Sopranos", "Altos", "Tenors", "Basses" };
inline juce::String gx (int g) { return juce::String (groupPrefix[g]) + "_x"; }
inline juce::String gy (int g) { return juce::String (groupPrefix[g]) + "_y"; }
inline juce::String gl (int g) { return juce::String (groupPrefix[g]) + "_lvl"; }
} // namespace ids

class ChoirStageProcessor : public juce::AudioProcessor
{
public:
    ChoirStageProcessor();
    ~ChoirStageProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Choir Stage"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 6.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static constexpr float defaultX[choir::kGroups] = { -0.6f, -0.2f, 0.2f, 0.6f };
    static constexpr float defaultY[choir::kGroups] = { 0.45f, 0.5f, 0.5f, 0.45f };

private:
    choir::ChoirEngine engine;
    static constexpr int kChunk = 512;
    std::array<float, kChunk> mono {}, wetL {}, wetR {};

    std::atomic<float>* pVoices = nullptr;
    std::atomic<float>* pSpread = nullptr;
    std::atomic<float>* pVibrato = nullptr;
    std::atomic<float>* pHarmony = nullptr;
    std::atomic<float>* pRevMix = nullptr;
    std::atomic<float>* pRevSize = nullptr;
    std::atomic<float>* pMix = nullptr;
    std::atomic<float>* pOut = nullptr;
    std::atomic<float>* pLead = nullptr;
    std::atomic<float>* pChoir = nullptr;
    float leadGainPrev = 1.0f, choirGainPrev = 1.0f;
    std::atomic<float>* pX[choir::kGroups] {};
    std::atomic<float>* pY[choir::kGroups] {};
    std::atomic<float>* pL[choir::kGroups] {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChoirStageProcessor)
};
