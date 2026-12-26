#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Analysis.h"
#include "Dsp.h"
#include "Hub.h"

struct ParamDef { const char* id; const char* name; float lo, hi, def, step, skewMid; };
extern const std::array<ParamDef, psy::NLP> laneDefs;        // uguali per KICK, BASS e SUB
enum GroupParam { gTrig = 0, gSplit, gGrid, gTarget, gClamp, gMono, gClip, gOut, gCompare, gDoPhase, gDoLevel, gDoTail, NGP };
extern const std::array<ParamDef, NGP> groupDefs;
extern const char* const lanePrefix[psy::NLANES];

class PsyPhaseProcessor : public juce::AudioProcessor, public psy::HubMember, private juce::Timer
{
public:
    PsyPhaseProcessor();
    ~PsyPhaseProcessor() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;
    using juce::AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "PsyPhase"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.05; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "PsyPhase"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    void updateTrackProperties (const TrackProperties&) override;

    // --- ruolo e collegamento
    uint32_t hubId() const override { return id; }
    int hubLink() const override { return link.load(); }
    int hubRole() const override { return role.load(); }
    void setLaneParamFromUi (int lane, int param, float value, int gesture) override;
    void setRole (int r, bool byUser);
    void setLink (int l);
    psy::LinkShared& shared() { return hub->links[(size_t) link.load()]; }
    bool isMaster() const { return role.load() == 0; }
    bool linkedToMaster() { return shared().hasMaster(); }
    bool hasSlaves() { auto& s = shared(); return s.lane[0].count + s.lane[1].count + s.lane[2].count > 0; }

    // --- valori in vigore (quelli del master, se c'e')
    float laneValue (int lane, int param);
    float groupValue (int p) const { return gp[(size_t) p]->load(); }
    void setGroupParam (int p, float value, int gesture);

    // --- AUTO
    enum class AutoState { idle, waitPlay, listening, thinking, done, failed };
    void startAuto();
    void cancelAuto();
    void undoAuto();
    bool canUndo() const { return undoValid; }
    AutoState autoState() const { return state; }
    float autoProgress() const { return progress; }
    psy::AnaResult lastResult; bool haveResult = false; int resultSerial = 0;

    // --- tempo per l'interfaccia
    std::atomic<double> curBpm { 0 }, ppqOrigin { 0 };       // ppq al campione di progetto 0
    std::atomic<bool> playing { false };
    std::atomic<float> meterIn { 0 }, meterOut { 0 }, clampGr { 0 };
    double sr = 48000;
    std::array<float, psy::NLANES> fader { 1, 1, 1 };        // fader delle tracce misurati da AUTO

    void tick();                                             // chiamata dal timer (pubblica per le prove)
    juce::AudioProcessorValueTreeState apvts;

private:
    void timerCallback() override { tick(); }
    void run (juce::AudioBuffer<float>&, bool hostBypass);
    void runSlave (float* const* io, int nch, int n, const psy::EnvCtx&, psy::LinkShared&, int lane);
    void runMaster (float* const* io, int nch, int n, const psy::EnvCtx&, psy::LinkShared&);
    void fillCtx (psy::EnvCtx&, psy::LinkShared&, int lane, const psy::LaneVals& kick);
    psy::LaneVals ownVals (int lane) const;
    static psy::LaneVals readVals (const psy::LaneShared&);
    void publish (psy::LinkShared&);
    void pushOwnLane (int lane, const psy::LaneVals&);
    void pollAuto();
    void applyResult (const psy::AnaResult&);
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();

    juce::SharedResourcePointer<psy::Hub> hub;
    uint32_t id;
    std::atomic<int> role { 0 }, link { 0 };
    bool roleChosen = false, stateRestored = false, hadMaster = false;
    std::array<std::array<std::atomic<float>*, psy::NLP>, psy::NLANES> lp {};
    std::array<std::atomic<float>*, NGP> gp {};
    std::atomic<float> phi { 0 }; std::array<std::atomic<float>, psy::NLANES> pdc {};      // millisecondi

    std::array<psy::LaneDsp, psy::NLANES> lanes;             // slave: usa solo la sua; master: K e B quando e' da solo
    psy::LaneVals neutral;
    psy::LaneDsp through;                                    // ritardo neutro del master quando ci sono gli slave
    psy::GroupDsp groupDsp;
    psy::OnsetDetector onset;
    std::vector<float> tapA, tapB, monoIn; juce::AudioBuffer<float> split;
    int64_t freeLabel = 0, expectLabel = 0; std::array<int64_t, 64> onsetTmp {};
    static constexpr int kChunk = 512;

    AutoState state = AutoState::idle; float progress = 0;
    int64_t lastHead = 0; juce::uint32 lastMove = 0, lastGrow = 0; int64_t lastLen = 0;
    struct Worker; std::unique_ptr<Worker> worker;
    std::array<psy::LaneVals, psy::NLANES> undoVals; float undoPhi = 0; std::array<float, psy::NLANES> undoPdc {}; bool undoValid = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PsyPhaseProcessor)
};
