#include "engine/effects/engineeffectchain.h"

#include <gtest/gtest.h>

#include <QSet>
#include <algorithm>
#include <memory>
#include <span>
#include <vector>

#include "control/controlobject.h"
#include "effects/backends/effectmanifest.h"
#include "effects/backends/effectprocessor.h"
#include "effects/backends/effectsbackend.h"
#include "effects/backends/effectsbackendmanager.h"
#include "engine/channelhandle.h"
#include "engine/effects/engineeffect.h"
#include "engine/effects/message.h"
#include "test/mixxxtest.h"
#include "util/messagepipe.h"
#include "util/sample.h"

namespace {

constexpr SINT kFrames = 8;
constexpr SINT kSamples = kFrames * mixxx::kEngineChannelOutputCount;
constexpr SINT kLatencyFrames = 4;
constexpr SINT kLatencySamples = kLatencyFrames * mixxx::kEngineChannelOutputCount;
constexpr auto kSampleRate = mixxx::audio::SampleRate(44100);

class SilenceEffectState final : public EffectState {
  public:
    explicit SilenceEffectState(const mixxx::EngineParameters&) {
    }
};

/// Outputs silence and reports a latency, so that in Dry+Wet mode the output of
/// the chain is the delayed dry signal.
class SilenceEffect final : public EffectProcessorImpl<SilenceEffectState> {
  public:
    void loadEngineEffectParameters(
            const QMap<QString, EngineEffectParameterPointer>&) override {
    }

    void processChannel(SilenceEffectState*,
            const CSAMPLE*,
            CSAMPLE* pOutput,
            const mixxx::EngineParameters& engineParameters,
            const EffectEnableState,
            const GroupFeatureState&) override {
        SampleUtil::clear(pOutput, engineParameters.samplesPerBuffer());
    }

    SINT getGroupDelayFrames() override {
        return kLatencyFrames;
    }
};

class FakeBackend final : public EffectsBackend {
  public:
    FakeBackend()
            : m_pManifest(new EffectManifest()) {
        m_pManifest->setId(QStringLiteral("silence"));
        m_pManifest->setBackendType(getType());
        m_pManifest->setEffectRampsFromDry(true);
    }

    EffectBackendType getType() const override {
        return EffectBackendType::Unknown;
    }
    const QList<QString> getEffectIds() const override {
        return {m_pManifest->id()};
    }
    EffectManifestPointer getManifest(const QString&) const override {
        return m_pManifest;
    }
    const QList<EffectManifestPointer> getManifests() const override {
        return {m_pManifest};
    }
    bool canInstantiateEffect(const QString&) const override {
        return true;
    }
    std::unique_ptr<EffectProcessor> createProcessor(
            const EffectManifestPointer) const override {
        return std::make_unique<SilenceEffect>();
    }

  private:
    EffectManifestPointer m_pManifest;
};

class FakeBackendManager final : public EffectsBackendManager {
  public:
    FakeBackendManager() {
        addBackend(EffectsBackendPointer(new FakeBackend()));
    }
};

class EngineEffectChainTest : public MixxxTest {
  protected:
    EngineEffectChainTest()
            : m_pipes(makeTwoWayMessagePipe<EffectsRequest*, EffectsResponse>(64, 64)),
              m_deck1(createChannel(QStringLiteral("[Channel1]"))),
              m_deck2(createChannel(QStringLiteral("[Channel2]"))),
              m_main(createChannel(QStringLiteral("[Master]"))),
              m_headphone(createChannel(QStringLiteral("[Headphone]"))),
              m_inputs({m_deck1, m_deck2}),
              m_outputs({m_main, m_headphone}),
              m_chain(QStringLiteral("[TestChain]"), m_inputs, m_outputs) {
        const EffectsBackendManagerPointer pBackendManager(new FakeBackendManager());
        const auto pManifest = pBackendManager->getManifest(
                QStringLiteral("silence"), EffectBackendType::Unknown);
        m_pEffect = std::make_unique<EngineEffect>(
                pManifest, pBackendManager, m_inputs, m_inputs, m_outputs);

        EffectsRequest addEffect;
        addEffect.type = EffectsRequest::ADD_EFFECT_TO_CHAIN;
        addEffect.AddEffectToChain.pEffect = m_pEffect.get();
        addEffect.AddEffectToChain.iIndex = 0;
        m_chain.processEffectsRequest(addEffect, &m_pipes.second);

        // Note: EngineEffectChain reads the enabled state from SetEffectParameters
        EffectsRequest parameters;
        parameters.type = EffectsRequest::SET_EFFECT_CHAIN_PARAMETERS;
        parameters.SetEffectChainParameters.enabled = true;
        parameters.SetEffectChainParameters.mix_mode = EffectChainMixMode::DryPlusWet;
        parameters.SetEffectChainParameters.mix = 1.0;
        m_chain.processEffectsRequest(parameters, &m_pipes.second);

        setEffectEnabled(true);
        enableInput(m_deck1);
        enableInput(m_deck2);
    }

    ChannelHandleAndGroup createChannel(const QString& group) {
        return ChannelHandleAndGroup(m_handleFactory.getOrCreateHandle(group), group);
    }

    void setEffectEnabled(bool enabled) {
        EffectsRequest request;
        request.type = EffectsRequest::SET_EFFECT_PARAMETERS;
        request.SetEffectParameters.enabled = enabled;
        m_pEffect->processEffectsRequest(request, &m_pipes.second);
    }

    void enableInput(const ChannelHandleAndGroup& input) {
        EffectsRequest request;
        request.type = EffectsRequest::ENABLE_EFFECT_CHAIN_FOR_INPUT_CHANNEL;
        request.EnableInputChannelForChain.channelHandle = input.handle();
        request.pDelays = EngineEffectChain::createDelays(m_outputs);
        m_chain.processEffectsRequest(request, &m_pipes.second);
    }

    void disableInput(const ChannelHandleAndGroup& input) {
        EffectsRequest request;
        request.type = EffectsRequest::DISABLE_EFFECT_CHAIN_FOR_INPUT_CHANNEL;
        request.DisableInputChannelForChain.channelHandle = input.handle();
        m_chain.processEffectsRequest(request, &m_pipes.second);
    }

    bool process(const ChannelHandleAndGroup& input,
            const ChannelHandleAndGroup& output,
            const CSAMPLE* pIn,
            CSAMPLE* pOut,
            bool fadeout = false) {
        return m_chain.process(input.handle(),
                output.handle(),
                pIn,
                pOut,
                kSamples,
                kSampleRate,
                GroupFeatureState(),
                fadeout);
    }

    /// Processes a buffer with a constant value and returns the output.
    std::vector<CSAMPLE> processValue(const ChannelHandleAndGroup& input,
            const ChannelHandleAndGroup& output,
            CSAMPLE value) {
        const std::vector<CSAMPLE> in(kSamples, value);
        std::vector<CSAMPLE> out(kSamples);
        EXPECT_TRUE(process(input, output, in.data(), out.data()));
        // The input buffer must never be modified.
        EXPECT_EQ(in, std::vector<CSAMPLE>(kSamples, value));
        return out;
    }

    /// The value of the previous buffer, followed by the current one.
    static std::vector<CSAMPLE> delayed(CSAMPLE previous, CSAMPLE current) {
        std::vector<CSAMPLE> expected(kSamples, current);
        std::fill_n(expected.begin(), kLatencySamples, previous);
        return expected;
    }

    ChannelHandleFactory m_handleFactory;
    std::pair<EffectsRequestPipe, EffectsResponsePipe> m_pipes;
    const ChannelHandleAndGroup m_deck1;
    const ChannelHandleAndGroup m_deck2;
    const ChannelHandleAndGroup m_main;
    const ChannelHandleAndGroup m_headphone;
    const QSet<ChannelHandleAndGroup> m_inputs;
    const QSet<ChannelHandleAndGroup> m_outputs;
    std::unique_ptr<EngineEffect> m_pEffect;
    EngineEffectChain m_chain;
};

TEST_F(EngineEffectChainTest, RoutesHaveSeparateDryDelays) {
    // The first two callbacks contain the crossfade and the faded in history.
    for (int i = 0; i < 2; ++i) {
        processValue(m_deck1, m_headphone, 1.0f);
        processValue(m_deck1, m_main, 2.0f);
        processValue(m_deck2, m_headphone, 3.0f);
        processValue(m_deck2, m_main, 4.0f);
    }

    EXPECT_EQ(processValue(m_deck1, m_headphone, 10.0f), delayed(1.0f, 10.0f));
    EXPECT_EQ(processValue(m_deck1, m_main, 20.0f), delayed(2.0f, 20.0f));
    EXPECT_EQ(processValue(m_deck2, m_headphone, 30.0f), delayed(3.0f, 30.0f));
    EXPECT_EQ(processValue(m_deck2, m_main, 40.0f), delayed(4.0f, 40.0f));
}

TEST_F(EngineEffectChainTest, ProcessInPlace) {
    std::vector<CSAMPLE> buffer(kSamples);
    for (int i = 0; i < 2; ++i) {
        std::fill(buffer.begin(), buffer.end(), 1.0f);
        EXPECT_TRUE(process(m_deck1, m_main, buffer.data(), buffer.data()));
    }

    std::fill(buffer.begin(), buffer.end(), 10.0f);
    EXPECT_TRUE(process(m_deck1, m_main, buffer.data(), buffer.data()));
    EXPECT_EQ(buffer, delayed(1.0f, 10.0f));
}

TEST_F(EngineEffectChainTest, DisabledEffectCrossfadesToUndelayedSignal) {
    for (int i = 0; i < 2; ++i) {
        processValue(m_deck1, m_main, 1.0f);
    }

    setEffectEnabled(false);
    // The effect still processes the callback in which it is disabled.
    EXPECT_EQ(processValue(m_deck1, m_main, 1.0f), delayed(1.0f, 1.0f));

    // Now only the dry signal is left, which starts with the delayed signal.
    const auto crossfade = processValue(m_deck1, m_main, 2.0f);
    EXPECT_EQ(crossfade.front(), 1.0f);
    EXPECT_EQ(crossfade.back(), 2.0f);

    // Without a delay there is nothing left to do.
    const std::vector<CSAMPLE> in(kSamples, 2.0f);
    std::vector<CSAMPLE> out(kSamples);
    EXPECT_FALSE(process(m_deck1, m_main, in.data(), out.data()));
}

TEST_F(EngineEffectChainTest, EnablingInputStartsWithEmptyHistory) {
    for (int i = 0; i < 2; ++i) {
        processValue(m_deck1, m_main, 1.0f);
    }
    disableInput(m_deck1);
    processValue(m_deck1, m_main, 1.0f);

    enableInput(m_deck1);
    // Silence in, so everything that is audible comes from the old history.
    EXPECT_EQ(processValue(m_deck1, m_main, 0.0f), delayed(0.0f, 0.0f));
}

TEST_F(EngineEffectChainTest, PausingDropsHistory) {
    for (int i = 0; i < 2; ++i) {
        processValue(m_deck1, m_main, 1.0f);
    }
    const std::vector<CSAMPLE> in(kSamples, 1.0f);
    std::vector<CSAMPLE> out(kSamples);
    EXPECT_TRUE(process(m_deck1, m_main, in.data(), out.data(), true));

    // Silence in, so everything that is audible comes from the old history.
    EXPECT_EQ(processValue(m_deck1, m_main, 0.0f), delayed(0.0f, 0.0f));
}

} // namespace
