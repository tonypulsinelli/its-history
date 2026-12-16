// Compile-only check, MSVC: include the public headers the way another Unreal
// module sees them (IH_API = dllimport) with C4273 as an error, so an export
// declaration that disagrees with another (C4273) fails CI, not the PC build.
#include "ItsHistory/Simulation.h"

int ihApiLinkageCheck() { return 0; }
