// Loads the UI's string tables into Libs/UI (UI-28, Localization P0).
#pragma once

#include "CoreMinimal.h"

namespace IhUI
{
	// Reads the English tables (packaged Content/ItsHistory/Core/Data/UI/, else
	// the repo's Libs/UI/Strings) and, when the current culture has them, the
	// translations in Data/Localization/Translations/<culture>/. Safe to call
	// again after a culture change. Logs what it read.
	void LoadUiText();
}
