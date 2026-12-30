#pragma once

#include <QList>
#include <QString>

#include "audio/types.h"
#include "engine/channelhandle.h"
#include "engine/effects/engineeffectsdelay.h"
#include "engine/effects/message.h"
#include "util/class.h"
#include "util/samplebuffer.h"
#include "util/types.h"

class EngineEffect;

/// EngineEffectChain is the audio thread counterpart of EffectChain.
/// The lifetime of EngineEffectChain corresponds to the lifetime of
/// its EffectChain counterpart; EngineEffectChains are neither created
/// nor destroyed apart from Mixxx startup and shutdown.
///
/// EngineEffectChain processes a list of EngineEffects in series.
/// EngineEffectChain manages the input channel routing switches,
/// the mix knob, and the chain enable switch.
class EngineEffectChain final : public EffectsRequestHandler {
  public:
    /// called from main thread
    EngineEffectChain(const QString& group,
            const QSet<ChannelHandleAndGroup>& registeredInputChannels,
            const QSet<ChannelHandleAndGroup>& registeredOutputChannels);
    /// called from main thread
    ~EngineEffectChain();

    /// called from main thread
    /// Allocates the dry signal delays of one input channel, which are passed
    /// to the engine with ENABLE_EFFECT_CHAIN_FOR_INPUT_CHANNEL.
    static std::unique_ptr<EngineEffectsDelays> createDelays(
            const QSet<ChannelHandleAndGroup>& registeredOutputChannels);

    /// called from audio thread
    bool processEffectsRequest(
            const EffectsRequest& message,
            EffectsResponsePipe* pResponsePipe) override;

    /// called from audio thread
    /// pIn is only modified if it is the same buffer as pOut.
    /// Returns false if pOut has not been written.
    bool process(const ChannelHandle& inputHandle,
            const ChannelHandle& outputHandle,
            const CSAMPLE* pIn,
            CSAMPLE* pOut,
            const std::size_t numSamples,
            const mixxx::audio::SampleRate sampleRate,
            const GroupFeatureState& groupFeatures,
            bool fadeout);

  private:
    struct ChannelStatus {
        ChannelStatus()
                : oldMixKnob(0),
                  enableState(EffectEnableState::Disabled) {
        }
        CSAMPLE oldMixKnob;
        EffectEnableState enableState;
    };

    QString debugString() const {
        return QString("EngineEffectChain(%1)").arg(m_group);
    }

    bool updateParameters(const EffectsRequest& message);
    bool addEffect(EngineEffect* pEffect, int iIndex);
    bool removeEffect(EngineEffect* pEffect, int iIndex);
    bool enableForInputChannel(ChannelHandle inputHandle,
            EngineEffectsDelays* pDelays);
    bool disableForInputChannel(ChannelHandle inputHandle);

    QString m_group;
    bool m_enableState;
    EffectChainMixMode::Type m_mixMode;
    CSAMPLE m_dMix;
    QList<EngineEffect*> m_effects;
    mixxx::SampleBuffer m_buffer1;
    mixxx::SampleBuffer m_buffer2;
    ChannelHandleMap<ChannelStatus> m_outputChannelMap;
    ChannelHandleMap<ChannelHandleMap<ChannelStatus>> m_chainStatusForChannelMatrix;
    // Each delay holds the dry signal history of one input/output route.
    ChannelHandleMap<EngineEffectsDelays> m_delaysForChannelMatrix;

    DISALLOW_COPY_AND_ASSIGN(EngineEffectChain);
};
