// Console commands for the M1 demo tour (Gameplay studio, GPL-06; Slice drives the tour).
// IT'S HISTORY - a game by Apoth/TP.
//
//   ih.gpl.autopilot 0|1     force Autopilot off or on (no argument: log whether it is on)
//   ih.gpl.nextmilestone     run at Ultra until the next milestone moment fires, then the
//                            director takes the clock back (UIHGameplaySubsystem::SkipToNextMilestone)
//
// Both call the Blueprint-callable equivalents on UIHGameplaySubsystem, so a
// tour script can use either. Neither steps the sim: speed goes through the
// pacing path (UIHSimSubsystem::SetSpeed), and Slice's subsystem runs the clock.
#include "IHGameplaySubsystem.h"
#include "ItsHistorySim.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

namespace
{
	UIHGameplaySubsystem* GameplayFor(UWorld* World, const TCHAR* Command)
	{
		UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
		UIHGameplaySubsystem* Gameplay = GI ? GI->GetSubsystem<UIHGameplaySubsystem>() : nullptr;
		if (!Gameplay)
		{
			UE_LOG(LogItsHistory, Warning, TEXT("%s: no game instance yet (start PIE or the game first)."), Command);
		}
		return Gameplay;
	}

	void GplAutopilot(const TArray<FString>& Args, UWorld* World)
	{
		UIHGameplaySubsystem* Gameplay = GameplayFor(World, TEXT("ih.gpl.autopilot"));
		if (!Gameplay) return;
		if (Args.Num() == 0)
		{
			UE_LOG(LogItsHistory, Log, TEXT("ih.gpl.autopilot: Autopilot is %s (ih.gpl.autopilot 0|1 to force it)."),
				Gameplay->IsAutopilot() ? TEXT("on") : TEXT("off"));
			return;
		}
		Gameplay->SetAutopilotForced(FCString::ToBool(*Args[0]));
	}

	void GplNextMilestone(const TArray<FString>& Args, UWorld* World)
	{
		(void)Args;
		UIHGameplaySubsystem* Gameplay = GameplayFor(World, TEXT("ih.gpl.nextmilestone"));
		if (!Gameplay) return;
		if (!Gameplay->SkipToNextMilestone())
		{
			UE_LOG(LogItsHistory, Warning, TEXT("ih.gpl.nextmilestone: no life is being lived right now."));
		}
	}

	FAutoConsoleCommandWithWorldAndArgs CmdGplAutopilot(TEXT("ih.gpl.autopilot"),
		TEXT("ih.gpl.autopilot 0|1: force Autopilot off or on (no argument: log whether it is on)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&GplAutopilot));
	FAutoConsoleCommandWithWorldAndArgs CmdGplNextMilestone(TEXT("ih.gpl.nextmilestone"),
		TEXT("ih.gpl.nextmilestone: run at Ultra until the next milestone moment, then hand the clock back to the director"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&GplNextMilestone));
}
