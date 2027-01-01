#pragma once

#include "parts/MicrophoneModel.h"
#include "gtr/core/IAudioModule.h"
#include "gtr/ir/IRLoader.h"
#include "gtr/ir/StockCabinets.h"

#include <array>
#include <memory>

namespace gtr
{

/** Speaker cabinet with a microphone. Plays a stock enclosure or an impulse response from a WAV file. */
class Cabinet final : public ModuleBase
{
public:
    static const ModuleInfo& moduleInfo();
    static constexpr const char* kIrFileProperty = "ir_file";

    explicit Cabinet(const ModuleContext& context);
    ~Cabinet() override;

    void prepare(double sampleRate, int maxBlockSize) override;
    void process(AudioBuffer& buffer) noexcept override;
    void reset() noexcept override;

    [[nodiscard]] std::vector<PropertyInfo> properties() const override;
    [[nodiscard]] std::string property(std::string_view id) const override;

    /** Setting "ir_file" starts loading in the background and returns at once. The old sound stays until the new
        impulse response is ready. If loading fails, status() tells why and nothing changes. */
    Status setProperty(std::string_view id, const std::string& value) override;
    void housekeeping() override;

    [[nodiscard]] std::string status() const override;

private:
    enum class Source
    {
        Stock,
        File
    };

    void collectNewIr() noexcept;

    ParameterRef<Enclosure> enclosure;
    ParameterRef<Source> source;
    ParameterRef<bool> microphoneOn;
    ParameterRef<MicrophoneModel::Type> microphoneType;
    ParameterRef<float> position, distance, level;

    IRLoader& loader;
    std::shared_ptr<IrMailbox> mailbox = std::make_shared<IrMailbox>();
    std::string irFile;    ///< Main thread only.
    double sampleRate = 0; ///< 0 until prepare(), changes only while no audio is processed.

    std::array<std::unique_ptr<PreparedIr>, kNumEnclosures> stock;
    PreparedIr* loaded = nullptr;   ///< Owned by the audio thread, returns to the mailbox.
    PreparedIr* retiring = nullptr; ///< Replaced, but maybe still fading out.

    PartitionedConvolver convolver;
    MicrophoneModel microphone;
    LinearRamp microphoneMix, output;
    AudioBufferStorage withoutMicrophone;
};

} // namespace gtr
