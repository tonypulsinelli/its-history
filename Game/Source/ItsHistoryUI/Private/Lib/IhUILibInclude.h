// Brackets Libs/UI code compiled inside Unreal. Libs/UI (and the Sim/ headers
// it includes) is plain C++17 that was not written against UE's warning set
// (shadowing etc.), so it is compiled as third-party code, exactly like
// ItsHistorySim's Private/Sim/IHSimInclude.h does for Sim/.
#pragma once
#include "HAL/Platform.h"

#define IH_UI_LIB_BEGIN THIRD_PARTY_INCLUDES_START
#define IH_UI_LIB_END THIRD_PARTY_INCLUDES_END
