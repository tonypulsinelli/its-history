// Console commands for build mode (Build studio, BLD-03). It's History, a game by Apoth/TP.
//
//   ih.build.begin [BuildingId]   enter build mode (default: the player's home)
//   ih.build.end                  leave build mode
//   ih.build.tool <pieceId>       pick a catalog piece for the cursor
//   ih.build.demolish             the demolish tool
//   ih.build.move                 the move tool (click picks up, click puts down)
//   ih.build.undo                 undo today's last edit in this build session (also Ctrl+Z)
//   ih.build.plan [BuildingId]    log a plan's save text (default: the building being edited, else home)
//   ih.build.camera 0|1           console variable (IHBuildPreview.cpp): 1 (default) build mode
//                                 takes the view with AIHBuildCamera, 0 keeps the player's camera
#include "IHBuildPreview.h"
#include "IHBuildSubsystem.h"
#include "IHSimSubsystem.h"
#include "ItsHistorySim.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

namespace
{
	UIHBuildSubsystem* BuildFor(UWorld* World)
	{
		UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
		UIHBuildSubsystem* Build = GI ? GI->GetSubsystem<UIHBuildSubsystem>() : nullptr;
		if (!Build)
		{
			UE_LOG(LogItsHistory, Warning, TEXT("ih.build: no game instance yet (start PIE or the game first)."));
		}
		return Build;
	}

	// The building an optional argument names, else the player's home (-1 if none).
	int32 BuildingArg(const TArray<FString>& Args, UWorld* World, int32 Fallback)
	{
		if (Args.Num() > 0 && FCString::IsNumeric(*Args[0])) return FCString::Atoi(*Args[0]);
		if (Fallback >= 0) return Fallback;
		const UIHSimSubsystem* Sim = World ? UIHSimSubsystem::Get(World) : nullptr;
		return Sim ? Sim->GetPlayerLife().Home : -1;
	}

	// The preview when in build mode; logs why not otherwise.
	AIHBuildPreview* PreviewFor(UIHBuildSubsystem* Build, const TCHAR* Command)
	{
		if (!Build) return nullptr;
		if (Build->GetBuildModeBuilding() < 0)
		{
			UE_LOG(LogItsHistory, Warning, TEXT("%s: not in build mode (ih.build.begin first)."), Command);
			return nullptr;
		}
		AIHBuildPreview* Preview = Build->GetPreview();
		if (!Preview)
		{
			UE_LOG(LogItsHistory, Warning, TEXT("%s: building %d has no actor in the town, so there is no build cursor."),
				Command, Build->GetBuildModeBuilding());
		}
		return Preview;
	}

	void BuildBegin(const TArray<FString>& Args, UWorld* World)
	{
		UIHBuildSubsystem* Build = BuildFor(World);
		if (!Build) return;
		const int32 Id = BuildingArg(Args, World, -1);
		if (Id < 0)
		{
			UE_LOG(LogItsHistory, Warning, TEXT("ih.build.begin: the player has no home; give a building id."));
			return;
		}
		const FString Refusal = Build->GetBuildModeRefusal(Id);
		if (!Refusal.IsEmpty())
		{
			UE_LOG(LogItsHistory, Warning, TEXT("ih.build.begin %d: %s"), Id, *Refusal);
			return;
		}
		if (!Build->BeginBuildMode(Id))
		{
			UE_LOG(LogItsHistory, Warning, TEXT("ih.build.begin %d: refused."), Id);
			return;
		}
		if (!Build->GetPreview())
		{
			UE_LOG(LogItsHistory, Warning, TEXT("ih.build.begin %d: in build mode, but the building has no actor in the town to draw on."), Id);
		}
		else
		{
			UE_LOG(LogItsHistory, Display,
				TEXT("ih.build.begin %d: building. Left mouse place, R rotate, PageUp/PageDown floor, Delete demolish, M move, Ctrl+Z undo, B leave. ")
				TEXT("Camera: WASD/arrows pan, wheel zoom, Q/E turn, Home re-centre, right-drag orbit."), Id);
		}
	}

	void BuildEnd(const TArray<FString>&, UWorld* World)
	{
		UIHBuildSubsystem* Build = BuildFor(World);
		if (!Build) return;
		if (Build->GetBuildModeBuilding() < 0)
		{
			UE_LOG(LogItsHistory, Display, TEXT("ih.build.end: not in build mode."));
			return;
		}
		Build->EndBuildMode();
	}

	void BuildTool(const TArray<FString>& Args, UWorld* World)
	{
		UIHBuildSubsystem* Build = BuildFor(World);
		if (!PreviewFor(Build, TEXT("ih.build.tool"))) return;
		if (Args.Num() == 0)
		{
			FString Ids;
			for (const FIHBuildCatalogItem& Item : Build->GetCatalog())
			{
				Ids += Ids.IsEmpty() ? Item.Id : TEXT(", ") + Item.Id;
			}
			UE_LOG(LogItsHistory, Warning, TEXT("ih.build.tool <pieceId>: one of %s"), *Ids);
			return;
		}
		if (Build->GetCatalogData().find(std::string(TCHAR_TO_UTF8(*Args[0]))) < 0)
		{
			UE_LOG(LogItsHistory, Warning, TEXT("ih.build.tool: no catalog piece \"%s\" (ih.build.tool alone lists them)."), *Args[0]);
			return;
		}
		Build->SetToolFromUI(Args[0]);
		UE_LOG(LogItsHistory, Display, TEXT("ih.build.tool: %s"), *Args[0]);
	}

	void BuildDemolish(const TArray<FString>&, UWorld* World)
	{
		UIHBuildSubsystem* Build = BuildFor(World);
		if (AIHBuildPreview* Preview = PreviewFor(Build, TEXT("ih.build.demolish")))
		{
			Preview->SetDemolishTool();
			UE_LOG(LogItsHistory, Display, TEXT("ih.build.demolish: demolish tool (left mouse removes the piece under the cursor)."));
		}
	}

	void BuildMove(const TArray<FString>&, UWorld* World)
	{
		UIHBuildSubsystem* Build = BuildFor(World);
		if (AIHBuildPreview* Preview = PreviewFor(Build, TEXT("ih.build.move")))
		{
			Preview->SetMoveTool();
			UE_LOG(LogItsHistory, Display, TEXT("ih.build.move: move tool (left mouse picks up furniture or a garden bed, left mouse again puts it down)."));
		}
	}

	void BuildUndo(const TArray<FString>&, UWorld* World)
	{
		UIHBuildSubsystem* Build = BuildFor(World);
		if (!Build) return;
		const FString Label = Build->GetUndoLabel();
		if (Label.IsEmpty())
		{
			UE_LOG(LogItsHistory, Display, TEXT("ih.build.undo: nothing to undo (only today's edits in this build session)."));
			return;
		}
		const bool bDone = Build->UndoLastEdit();
		UE_LOG(LogItsHistory, Display, TEXT("ih.build.undo: %s%s"), *Label, bDone ? TEXT("") : TEXT(" refused (the household can't give the refund back)"));
	}

	void BuildPlan(const TArray<FString>& Args, UWorld* World)
	{
		UIHBuildSubsystem* Build = BuildFor(World);
		if (!Build) return;
		const int32 Id = BuildingArg(Args, World, Build->GetBuildModeBuilding());
		if (Id < 0)
		{
			UE_LOG(LogItsHistory, Warning, TEXT("ih.build.plan: not building and the player has no home; give a building id."));
			return;
		}
		const UIHSimSubsystem* Sim = UIHSimSubsystem::Get(World);
		if (!Sim || !Sim->GetSimulation())
		{
			UE_LOG(LogItsHistory, Warning, TEXT("ih.build.plan %d: the sim can't be read now (no run, or the time-skip)."), Id);
			return;
		}
		TArray<FString> Lines;
		Build->GetPlanText(Id).ParseIntoArrayLines(Lines, false);
		UE_LOG(LogItsHistory, Display, TEXT("ih.build.plan %d (%d lines):"), Id, Lines.Num());
		for (const FString& Line : Lines)
		{
			UE_LOG(LogItsHistory, Display, TEXT("  %s"), *Line);
		}
	}

	FAutoConsoleCommandWithWorldAndArgs CmdBegin(TEXT("ih.build.begin"),
		TEXT("ih.build.begin [BuildingId]: enter build mode (default: the player's home)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&BuildBegin));
	FAutoConsoleCommandWithWorldAndArgs CmdEnd(TEXT("ih.build.end"), TEXT("ih.build.end: leave build mode"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&BuildEnd));
	FAutoConsoleCommandWithWorldAndArgs CmdTool(TEXT("ih.build.tool"),
		TEXT("ih.build.tool <pieceId>: pick a catalog piece for the build cursor (no id: list them)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&BuildTool));
	FAutoConsoleCommandWithWorldAndArgs CmdDemolish(TEXT("ih.build.demolish"), TEXT("ih.build.demolish: the demolish tool"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&BuildDemolish));
	FAutoConsoleCommandWithWorldAndArgs CmdMove(TEXT("ih.build.move"), TEXT("ih.build.move: the move tool"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&BuildMove));
	FAutoConsoleCommandWithWorldAndArgs CmdUndo(TEXT("ih.build.undo"), TEXT("ih.build.undo: undo today's last edit in this build session"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&BuildUndo));
	FAutoConsoleCommandWithWorldAndArgs CmdPlan(TEXT("ih.build.plan"),
		TEXT("ih.build.plan [BuildingId]: log a plan's save text (default: the building being edited, else the player's home)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&BuildPlan));
}
