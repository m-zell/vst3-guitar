#include "Amplifiers.h"
#include "Cabinet.h"
#include "Chainsaw.h"
#include "Distortion.h"
#include "Modulation.h"
#include "NoiseGate.h"
#include "Overdrive.h"
#include "PathStrip.h"
#include "gtr/core/ModuleRegistry.h"

namespace gtr
{

// A new module needs one line here and nothing else in the framework.
void registerBuiltinModules(ModuleRegistry& registry)
{
    registry.add<NoiseGate>();
    registry.add<Overdrive>();
    registry.add<Distortion>();
    registry.add<Chainsaw>();
    registry.add<Chorus>();
    registry.add<Flanger>();
    registry.add<CleanPreamp>();
    registry.add<CleanPowerAmp>();
    registry.add<HighGainPreamp>();
    registry.add<HighGainPowerAmp>();
    registry.add<Cabinet>();
    registry.add<PathStrip>();
}

} // namespace gtr
