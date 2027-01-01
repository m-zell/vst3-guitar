#include "TestHelpers.h"
#include "doctest.h"
#include "gtr/ir/IRLoader.h"
#include "gtr/ir/PartitionedConvolver.h"
#include "gtr/ir/StockCabinets.h"
#include "gtr/ir/WavFile.h"

#include <fstream>

using namespace gtr;
using namespace test;

TEST_SUITE_BEGIN("ir");

namespace
{

Signal convolveDirectly(const Signal& input, const Signal& response)
{
    Signal output(input.size(), 0.0f);
    for (size_t i = 0; i < input.size(); ++i)
    {
        double sum = 0;
        for (size_t k = 0; k < std::min(response.size(), i + 1); ++k)
            sum += double(response[k]) * input[i - k];
        output[i] = float(sum);
    }
    return output;
}

/** Gain of an impulse response at one frequency, in dB. */
double responseAt(const Signal& response, double frequency, double sampleRate)
{
    double real = 0, imaginary = 0;
    for (size_t i = 0; i < response.size(); ++i)
    {
        const auto angle = 2 * 3.14159265358979 * frequency * double(i) / sampleRate;
        real += response[i] * std::cos(angle);
        imaginary += response[i] * std::sin(angle);
    }
    return toDb(std::hypot(real, imaginary));
}

} // namespace

TEST_CASE("partitioned convolution equals direct convolution without latency, for any block size")
{
    for (const auto length : {1, 40, 64, 65, 128, 700, 2048})
        for (const auto blockSize : {1, 17, 64, 480})
        {
            CAPTURE(length);
            CAPTURE(blockSize);
            const auto response = noise(0.3f, length, 5);
            const PreparedIr prepared(response);
            PartitionedConvolver convolver;
            convolver.setTarget(&prepared);
            convolver.prepare(48000, 2048);

            const auto input = noise(0.5f, 3000, 1), other = noise(0.5f, 3000, 2);
            auto left = input, right = other;
            for (int start = 0; start < 3000; start += blockSize)
            {
                AudioBuffer buffer(left.data() + start, right.data() + start, std::min(blockSize, 3000 - start));
                convolver.process(buffer);
            }
            const auto expectedLeft = convolveDirectly(input, response), expectedRight = convolveDirectly(other, response);
            float error = 0;
            for (size_t i = 0; i < left.size(); ++i)
                error = std::max({error, std::abs(left[i] - expectedLeft[i]), std::abs(right[i] - expectedRight[i])});
            CHECK(error < 1e-4f);
        }
}

TEST_CASE("changing the impulse response while playing does not click")
{
    const PreparedIr one(synthesizeCabinet(Enclosure::Open1x10, 48000)), two(synthesizeCabinet(Enclosure::Closed4x12, 48000));
    PartitionedConvolver convolver;
    convolver.setTarget(&one);
    convolver.prepare(48000, 4800);

    auto left = sine(200, 0.5, 48000, 24000), right = left;
    const auto process = [&](int start, int end)
    {
        for (; start < end; start += 48)
        {
            AudioBuffer buffer(left.data() + start, right.data() + start, 48);
            convolver.process(buffer);
        }
    };
    process(0, 9600);
    convolver.setTarget(&two);
    CHECK(convolver.isUsing(&one));
    process(9600, 24000);
    CHECK_FALSE(convolver.isUsing(&one));

    float largestStep = 0, usualStep = 0;
    for (size_t i = 4801; i < left.size(); ++i)
    {
        auto& step = i > 9500 && i < 12000 ? largestStep : usualStep;
        step = std::max(step, std::abs(left[i] - left[i - 1]));
    }
    CHECK(largestStep < usualStep * 1.1f);
}

TEST_CASE("WAV files are read in all common formats and damaged ones are refused")
{
    TemporaryFile file("test \xC3\xA4.wav"); // the path contains an umlaut and a space
    const WavData original{44100, {noise(0.9f, 1000, 1), noise(0.9f, 1000, 2)}};
    REQUIRE(writeWavFile(file.path(), original));
    WavData loaded;
    REQUIRE(readWavFile(file.path(), loaded));
    CHECK(loaded.sampleRate == 44100);
    CHECK(loaded.channels == original.channels);

    // 24 bit PCM with an extra chunk in front of the data
    const auto write = [&](const std::string& bytes, size_t length)
    {
        const auto path = file.path();
        std::ofstream stream(std::filesystem::path(std::u8string(path.begin(), path.end())), std::ios::binary);
        stream.write(bytes.data(), std::streamsize(length));
    };
    std::string bytes(
        "RIFF\x40\0\0\0WAVEfmt \x10\0\0\0\x01\0\x01\0\x80\xBB\0\0\x80\x32\x02\0\x03\0\x18\0LIST\x03\0\0\0abc\0data\x06\0\0\0",
        56);
    bytes += std::string("\0\0\x40\0\0\xC0", 6);
    write(bytes, bytes.size());
    REQUIRE(readWavFile(file.path(), loaded));
    CHECK(loaded.channels == std::vector<Signal>{{0.5f, -0.5f}});

    for (const auto length : {0, 10, 30, 56})
    {
        write(bytes, size_t(length));
        CHECK_FALSE(readWavFile(file.path(), loaded));
    }
    CHECK_FALSE(readWavFile("/does/not/exist.wav", loaded));
}

TEST_CASE("the loader converts the sample rate and evens out the loudness")
{
    const auto source = synthesizeCabinet(Enclosure::Open1x12, 96000);
    const auto expected = synthesizeCabinet(Enclosure::Open1x12, 48000);
    const auto converted = IRLoader::condition(source, 96000, 48000);
    CHECK(converted.size() == source.size() / 2);
    CHECK(rms(converted) * std::sqrt(double(converted.size())) == doctest::Approx(1));
    for (const auto frequency : {100.0, 400.0, 1000.0, 3000.0})
    {
        CAPTURE(frequency);
        CHECK(std::abs(responseAt(converted, frequency, 48000) - responseAt(expected, frequency, 48000)) < 0.7);
    }
    CHECK(IRLoader::condition(Signal(48000, 0.1f), 48000, 48000).size() == size_t(IRLoader::kMaxSeconds * 48000));
    CHECK(IRLoader::condition(Signal(100, 0.0f), 48000, 48000).empty());
}

TEST_CASE("cabinets are equally loud at every sample rate")
{
    for (int i = 0; i < kNumEnclosures; ++i)
    {
        const auto reference = synthesizeCabinet(Enclosure(i), 48000);
        for (const auto rate : {44100.0, 88200.0, 96000.0, 192000.0})
            for (const auto frequency : {100.0, 400.0, 1000.0, 2500.0})
            {
                CAPTURE(i);
                CAPTURE(rate);
                CAPTURE(frequency);
                const auto expected = responseAt(reference, frequency, 48000);
                CHECK(std::abs(responseAt(synthesizeCabinet(Enclosure(i), rate), frequency, rate) - expected) < 0.7);
                CHECK(std::abs(responseAt(IRLoader::condition(reference, 48000, rate), frequency, rate) - expected) < 0.2);
            }
    }
}

TEST_CASE("the loader works in the background and reports errors")
{
    TemporaryFile file("ir.wav");
    REQUIRE(writeWavFile(file.path(), {48000, {synthesizeCabinet(Enclosure::Open2x12, 48000)}}));
    IRLoader loader;
    const auto mailbox = std::make_shared<IrMailbox>();

    loader.loadAsync(mailbox, file.path(), 48000);
    loader.waitUntilIdle();
    CHECK(mailbox->state() == IrMailbox::State::Ready);
    CHECK(mailbox->slot.hasPending());

    loader.loadAsync(mailbox, "/does/not/exist.wav", 48000);
    loader.waitUntilIdle();
    CHECK(mailbox->state() == IrMailbox::State::Failed);
    CHECK_FALSE(mailbox->error().empty());

    for (int i = 0; i < 20; ++i) // destroying the loader with work left must not hang or crash
        loader.loadAsync(mailbox, file.path(), 96000);
}

TEST_CASE("the stock enclosures sound like guitar speakers and differ from each other")
{
    std::vector<Signal> responses;
    for (int i = 0; i < kNumEnclosures; ++i)
    {
        responses.push_back(synthesizeCabinet(Enclosure(i), 48000));
        const auto level = [&](double frequency) { return responseAt(responses.back(), frequency, 48000); };
        CAPTURE(i);
        CHECK(level(10000) < level(2500) - 25);
        CHECK(level(30) < level(120) - 12);
    }
    for (size_t i = 1; i < responses.size(); ++i)
        CHECK(responses[i] != responses[i - 1]);
}

TEST_SUITE_END();
