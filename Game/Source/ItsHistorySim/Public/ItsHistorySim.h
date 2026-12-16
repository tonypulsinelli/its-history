#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleInterface.h"

ITSHISTORYSIM_API DECLARE_LOG_CATEGORY_EXTERN(LogItsHistory, Log, All);

// Colour tokens from the art direction (see Docs/INTEGRATION.md).
namespace IHColors
{
	// Echo amber: objects from past lives. Only the player sees this.
	inline const FLinearColor EchoAmber = FLinearColor::FromSRGBColor(FColor(0xE8, 0xA3, 0x3D));
	// Ink blue: the player, and what this life knows.
	inline const FLinearColor InkBlue = FLinearColor::FromSRGBColor(FColor(0x2F, 0x7F, 0xD1));
	// Pencil grey: what only the player remembers.
	inline const FLinearColor PencilGrey = FLinearColor::FromSRGBColor(FColor(0x8B, 0x86, 0x7C));
	inline const FLinearColor Paper = FLinearColor::FromSRGBColor(FColor(0xF4, 0xEE, 0xE1));
	inline const FLinearColor Ink = FLinearColor::FromSRGBColor(FColor(0x22, 0x20, 0x1C));
}

class FItsHistorySimModule : public IModuleInterface
{
public:
	virtual void StartupModule() override {}
	virtual void ShutdownModule() override {}
};
