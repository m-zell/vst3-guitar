#include "TestHelpers.h"
#include "doctest.h"
#include "gtr/core/Parameter.h"
#include "gtr/core/RealtimeSlot.h"
#include "gtr/state/HostParameterMap.h"

#include <atomic>
#include <limits>
#include <thread>

using namespace gtr;

TEST_SUITE_BEGIN("core");

TEST_CASE("a parameter keeps to its range and kind")
{
    Parameter gain(ParameterInfo::continuous("gain", "Gain", -30, 12, 0, "dB"));
    gain.setValue(100);
    CHECK(gain.value() == 12);
    gain.setValue(std::numeric_limits<double>::quiet_NaN());
    CHECK(gain.value() == 12);
    CHECK(gain.info().format(-3) == "-3.0 dB");

    Parameter choice(ParameterInfo::choice("mic", "Microphone", {"A", "B", "C"}, 1));
    CHECK(choice.value() == 1);
    choice.setNormalized(0.9);
    CHECK(choice.value() == 2);
    CHECK(choice.info().format(2) == "C");

    enum class Mic
    {
        A,
        B,
        C
    };
    CHECK(ParameterRef<Mic>(choice).get() == Mic::C);
}

TEST_CASE("normalized values survive the way to the host and back")
{
    const auto frequency = ParameterInfo::continuous("f", "F", 20, 500, 100, "Hz", ParameterScale::Logarithmic);
    CHECK(frequency.fromNormalized(0) == doctest::Approx(20));
    CHECK(frequency.fromNormalized(0.5) == doctest::Approx(100));
    for (const auto value : {20.0, 33.3, 110.0, 500.0})
        CHECK(frequency.fromNormalized(frequency.toNormalized(value)) == doctest::Approx(value));
}

TEST_CASE("the registry creates modules and refuses duplicates")
{
    ModuleRegistry registry;
    registerBuiltinModules(registry);
    CHECK(registry.rejected().empty());
    CHECK_FALSE(registry.add(ModuleInfo{"effect.chorus", "Another", ModuleCategory::Effect},
                             [](const ModuleContext&) { return nullptr; }));
    CHECK(registry.rejected() == std::vector<std::string>{"effect.chorus"});

    IRLoader loader;
    CHECK(registry.create("effect.unknown", {loader}) == nullptr);
    for (const auto& info : registry.modules())
    {
        const auto module = registry.create(info.typeId, {loader});
        REQUIRE(module != nullptr);
        CHECK(module->info().typeId == info.typeId);
    }
}

TEST_CASE("module state survives saving and loading, gaps become defaults")
{
    IRLoader loader;
    const auto a = test::builtinRegistry().create("effect.overdrive", {loader});
    const auto b = test::builtinRegistry().create("effect.overdrive", {loader});
    a->parameters().find("drive")->setValue(9);
    CHECK(b->loadState(a->saveState()));
    CHECK(b->parameters().find("drive")->value() == 9);
    CHECK(b->loadState({}));
    CHECK(b->parameters().find("drive")->value() == b->parameters().find("drive")->info().defaultValue);
}

TEST_CASE("host slots stay with their parameters")
{
    HostParameterMap map;
    CHECK(map.assign({"a/x", "b/x", "c/x"}) == std::vector{0, 1, 2});
    CHECK(map.assign({"c/x", "a/x"}) == std::vector{2, 0}); // b was removed
    CHECK(map.assign({"d/x", "b/x"}) == std::vector{3, 1}); // and came back
    HostParameterMap restored;
    restored.restore(map.save());
    CHECK(restored.assign({"d/x", "a/x"}) == std::vector{3, 0});

    std::vector<std::string> many;
    for (int i = 0; i < HostParameterMap::kNumSlots + 1; ++i)
        many.push_back("n/" + std::to_string(i));
    const auto slots = map.assign(many);
    CHECK(slots.back() == -1);
    CHECK(std::count(slots.begin(), slots.end(), -1) == 1);

    HostParameterMap withPins;
    withPins.assign({"a/x", "b/x"});
    withPins.pin();
    withPins.restore({"other/x", "b/x", "a/x", "c/x"}); // only the last entry is behind the pins and new
    CHECK(withPins.assign({"a/x", "b/x", "c/x"}) == std::vector{0, 1, 3});
    const auto crowded = withPins.assign(many);
    CHECK(std::count(crowded.begin(), crowded.end(), -1) == 3);
    CHECK(withPins.assign({"a/x"}) == std::vector{0});
}

namespace
{
struct Tracked
{
    explicit Tracked(int v) : value(v) { ++alive; }
    ~Tracked()
    {
        value = -1;
        --alive;
    }
    int value;
    static inline std::atomic<int> alive{0};
};
} // namespace

TEST_CASE("a realtime slot hands objects over between threads and loses none")
{
    {
        RealtimeSlot<Tracked> slot;
        std::atomic<bool> done{false};
        std::atomic<int> newest{0};
        std::thread audio(
            [&]
            {
                Tracked* current = nullptr;
                auto last = 0;
                auto ordered = true;
                while (!done || slot.hasPending())
                {
                    if (auto* fresh = slot.acquire())
                    {
                        slot.retire(current);
                        current = fresh;
                        ordered &= fresh->value > last;
                        last = fresh->value;
                    }
                    if (done)
                        std::this_thread::yield();
                }
                newest = ordered ? last : -1;
                delete current;
            });
        for (int i = 1; i <= 20000; ++i)
            slot.publish(std::make_unique<Tracked>(i));
        done = true;
        while (slot.hasPending())
            slot.collectGarbage();
        audio.join();
        CHECK(newest == 20000);
    }
    CHECK(Tracked::alive == 0);
}

TEST_SUITE_END();
