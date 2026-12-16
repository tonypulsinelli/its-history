// The light script this run uses (Data/Lighting/lighting.json over the C++ defaults).
#pragma once

#include "Lib/IHLgtInclude.h"
IH_LGT_BEGIN
#include "ItsHistoryLighting/Lighting.h"
IH_LGT_END

/** Loaded on first use; AIHLightingAtmosphere::ReloadConfig() reads the file again. */
const ihl::Config& IHLightingConfig();
