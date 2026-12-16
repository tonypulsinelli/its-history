// Console commands for looking at the UI without playing to the moment a
// screen appears (and for screenshots of each screen):
//
//   ih.ui.open <screen>          open a screen, staged with live or preview data
//   ih.ui.close <screen|all>     close it (all: every screen but the HUD)
//   ih.ui.shot <screen> [name]   open it, wait a moment, take a screenshot
//   ih.ui.list                   which class each screen uses (WBP or native)
//   ih.ui.moments hold|release   shot runs: keep gameplay cards queued and HUD
//                                toasts hidden (logs IH_UI_MOMENTS held|released)
//   ih.ui.hud hide|show          proof runs: collapse the whole HUD layer (name plate,
//                                needs, clock, nearby, key hints) (logs IH_UI_HUD hidden|shown)
//   ih.ui.backtest [screen ...]  open each screen (default: notebook), press Esc
//                                through Slate like a real key, log whether it closed
//
// Screens: hud, wheel, notebook, people, death, timeskip, rebirth,
// achievements, settings, title, newrun, buildbuy (build and buy panels; with
// no plan from the sim yet it stages a preview plan), card (gameplay cards:
// stages a stance card when none is up), day ("Your day": plan, Autopilot, habits).
// Shots go where Slice's -ihshots tour puts its own: -ihshotsdir=<dir>, or
// Saved/IHShots. Each logs "IH_UI_SHOT <name> <path>".
// The back test logs "IH_UI_BACKTEST <screen> PASS|FAIL ..." per screen, then
// "IH_UI_BACKTEST_DONE <passed>/<total>". It needs a game viewport (not -nullrhi
// headless commandlets); no mouse is needed.

#include "Containers/Ticker.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "IhActivatableScreen.h"
#include "IhUISubsystem.h"
#include "ItsHistoryUIModule.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UObject/UObjectGlobals.h"
#include "UnrealClient.h"

namespace IhUIConsoleImpl
{
	static const TCHAR* ScreenNames = TEXT("hud, wheel, notebook, people, death, timeskip, rebirth, achievements, settings, title, newrun, buildbuy, card, day");

	static UIhUISubsystem* GetUI(UWorld* World)
	{
		UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
		return GI ? GI->GetSubsystem<UIhUISubsystem>() : nullptr;
	}

	static bool ParseArg(const TArray<FString>& Args, EIhScreen& Out)
	{
		if (Args.Num() < 1 || !UIhUISubsystem::ParseScreen(Args[0], Out))
		{
			UE_LOG(LogItsHistoryUI, Warning, TEXT("Name a screen: %s"), ScreenNames);
			return false;
		}
		return true;
	}

	static FString ShotDir()
	{
		FString Dir;
		if (!FParse::Value(FCommandLine::Get(), TEXT("-ihshotsdir="), Dir))
		{
			Dir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("IHShots"));
		}
		Dir = FPaths::ConvertRelativePathToFull(Dir);
		IFileManager::Get().MakeDirectory(*Dir, true);
		return Dir;
	}

	static void Open(const TArray<FString>& Args, UWorld* World)
	{
		EIhScreen Screen;
		UIhUISubsystem* UI = GetUI(World);
		if (!UI || !ParseArg(Args, Screen))
		{
			return;
		}
		UIhActivatableScreen* Opened = UI->StageScreen(Screen);
		UE_LOG(LogItsHistoryUI, Display, TEXT("ih.ui.open %s -> %s"), *Args[0], Opened ? *Opened->GetClass()->GetPathName() : TEXT("(not opened: no layout or no sim yet)"));
	}

	static void Close(const TArray<FString>& Args, UWorld* World)
	{
		UIhUISubsystem* UI = GetUI(World);
		if (!UI)
		{
			return;
		}
		if (Args.Num() > 0 && Args[0].Equals(TEXT("all"), ESearchCase::IgnoreCase))
		{
			for (uint8 i = static_cast<uint8>(EIhScreen::Wheel); i <= static_cast<uint8>(EIhScreen::Day); ++i)
			{
				UI->CloseScreen(static_cast<EIhScreen>(i));
			}
			return;
		}
		EIhScreen Screen;
		if (ParseArg(Args, Screen))
		{
			UI->CloseScreen(Screen);
		}
	}

	static void Shot(const TArray<FString>& Args, UWorld* World)
	{
		EIhScreen Screen;
		UIhUISubsystem* UI = GetUI(World);
		if (!UI || !ParseArg(Args, Screen))
		{
			return;
		}
		const FString Name = Args.Num() > 1 ? Args[1] : FString::Printf(TEXT("ui_%s"), *Args[0].ToLower());
		if (Screen != EIhScreen::Hud)
		{
			UI->StageScreen(Screen);
		}
		// Let the screen build, lay out and paint (and fonts load) first.
		const FString Path = FPaths::Combine(ShotDir(), Name + TEXT(".png"));
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Path, Name](float) -> bool
		{
			FScreenshotRequest::RequestScreenshot(Path, true, false);
			UE_LOG(LogItsHistoryUI, Display, TEXT("IH_UI_SHOT %s %s"), *Name, *Path);
			return false; // once
		}), 0.75f);
	}

	// --- back test: Esc closes the screen ---------------------------------------------------

	struct FBackTestRun
	{
		TWeakObjectPtr<UIhUISubsystem> UI;
		TArray<EIhScreen> Screens;
		TArray<FString> Names;
		int32 Index = 0;
		int32 Passed = 0;
	};

	// Delay helper: runs Fn once after Seconds on the core ticker.
	static void After(float Seconds, TFunction<void()> Fn)
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Once = MoveTemp(Fn)](float) -> bool
		{
			Once();
			return false;
		}), Seconds);
	}

	// Esc the way a keyboard sends it: down then up through FSlateApplication,
	// so it takes the real route (focused widget, CommonUI action router, the
	// game viewport, Enhanced Input), not a shortcut into the UI subsystem.
	static void PressEscape(TFunction<void()> Then)
	{
		if (!FSlateApplication::IsInitialized())
		{
			Then();
			return;
		}
		const FKeyEvent Down(EKeys::Escape, FSlateApplication::Get().GetModifierKeys(), 0, false, 0, 0);
		FSlateApplication::Get().ProcessKeyDownEvent(Down);
		After(0.05f, [Next = MoveTemp(Then)]()
		{
			if (FSlateApplication::IsInitialized())
			{
				const FKeyEvent Up(EKeys::Escape, FSlateApplication::Get().GetModifierKeys(), 0, false, 0, 0);
				FSlateApplication::Get().ProcessKeyUpEvent(Up);
			}
			Next();
		});
	}

	static void BackTestStep(TSharedRef<FBackTestRun> Run)
	{
		UIhUISubsystem* UI = Run->UI.Get();
		if (!UI || Run->Index >= Run->Screens.Num())
		{
			UE_LOG(LogItsHistoryUI, Display, TEXT("IH_UI_BACKTEST_DONE %d/%d"), Run->Passed, Run->Screens.Num());
			return;
		}
		const EIhScreen Screen = Run->Screens[Run->Index];
		const FString Name = Run->Names[Run->Index];
		const FString Route = UIhUISubsystem::UsesCommonUIBack(UI) ? TEXT("commonui")
			: UIhUISubsystem::IsCommonUIInputRouted(UI) ? TEXT("commonui-viewport+ia_ui_back") : TEXT("fallback+ia_ui_back");
		UIhActivatableScreen* Opened = UI->StageScreen(Screen);
		if (!Opened)
		{
			UE_LOG(LogItsHistoryUI, Warning, TEXT("IH_UI_BACKTEST %s FAIL not-opened route=%s"), *Name, *Route);
			++Run->Index;
			BackTestStep(Run);
			return;
		}
		// Let it activate, take focus and bind its back action first.
		After(0.5f, [Run, Screen, Name, Route]()
		{
			UIhUISubsystem* Live = Run->UI.Get();
			const UIhActivatableScreen* Before = Live ? Live->GetOpenScreen(Screen) : nullptr;
			if (!Before || !Before->IsActivated())
			{
				UE_LOG(LogItsHistoryUI, Warning, TEXT("IH_UI_BACKTEST %s FAIL not-active-before-esc route=%s"), *Name, *Route);
				if (Live)
				{
					Live->CloseScreen(Screen);
				}
				++Run->Index;
				BackTestStep(Run);
				return;
			}
			PressEscape([Run, Screen, Name, Route]()
			{
				// Enhanced Input acts on the next player tick: give it a few frames.
				After(0.4f, [Run, Screen, Name, Route]()
				{
					UIhUISubsystem* Now = Run->UI.Get();
					const UIhActivatableScreen* Still = Now ? Now->GetOpenScreen(Screen) : nullptr;
					const bool bClosed = !Still || !Still->IsActivated();
					if (bClosed)
					{
						++Run->Passed;
						UE_LOG(LogItsHistoryUI, Display, TEXT("IH_UI_BACKTEST %s PASS route=%s"), *Name, *Route);
					}
					else
					{
						UE_LOG(LogItsHistoryUI, Warning, TEXT("IH_UI_BACKTEST %s FAIL still-open route=%s"), *Name, *Route);
						if (Now)
						{
							Now->CloseScreen(Screen); // leave the next screen a clean stack
						}
					}
					++Run->Index;
					After(0.2f, [Run]() { BackTestStep(Run); });
				});
			});
		});
	}

	static void BackTest(const TArray<FString>& Args, UWorld* World)
	{
		UIhUISubsystem* UI = GetUI(World);
		if (!UI)
		{
			UE_LOG(LogItsHistoryUI, Warning, TEXT("IH_UI_BACKTEST_DONE 0/0 (no UI subsystem)"));
			return;
		}
		TSharedRef<FBackTestRun> Run = MakeShared<FBackTestRun>();
		Run->UI = UI;
		TArray<FString> Names = Args;
		if (Names.Num() == 0)
		{
			Names.Add(TEXT("notebook"));
		}
		for (const FString& N : Names)
		{
			EIhScreen Screen;
			if (!UIhUISubsystem::ParseScreen(N, Screen) || Screen == EIhScreen::Hud)
			{
				UE_LOG(LogItsHistoryUI, Warning, TEXT("ih.ui.backtest: '%s' is not a screen that closes on back (%s)"), *N, ScreenNames);
				continue;
			}
			Run->Screens.Add(Screen);
			Run->Names.Add(N.ToLower());
		}
		BackTestStep(Run);
	}

	static void Moments(const TArray<FString>& Args, UWorld* World)
	{
		UIhUISubsystem* UI = GetUI(World);
		if (!UI)
		{
			return;
		}
		const FString Arg = Args.Num() > 0 ? Args[0].ToLower() : FString();
		if (Arg == TEXT("hold"))
		{
			UI->SetMomentsHeld(true);
		}
		else if (Arg == TEXT("release"))
		{
			UI->SetMomentsHeld(false);
		}
		else
		{
			UE_LOG(LogItsHistoryUI, Display, TEXT("ih.ui.moments hold|release (now %s)"), UI->AreMomentsHeld() ? TEXT("held") : TEXT("released"));
		}
	}

	static void Hud(const TArray<FString>& Args, UWorld* World)
	{
		UIhUISubsystem* UI = GetUI(World);
		if (!UI)
		{
			return;
		}
		const FString Arg = Args.Num() > 0 ? Args[0].ToLower() : FString();
		if (Arg == TEXT("hide"))
		{
			UI->SetHudHidden(true);
		}
		else if (Arg == TEXT("show"))
		{
			UI->SetHudHidden(false);
		}
		else
		{
			UE_LOG(LogItsHistoryUI, Display, TEXT("ih.ui.hud hide|show (now %s)"), UI->IsHudHidden() ? TEXT("hidden") : TEXT("shown"));
		}
	}

	static void List(const TArray<FString>& Args, UWorld* World)
	{
		UIhUISubsystem* UI = GetUI(World);
		UE_LOG(LogItsHistoryUI, Display, TEXT("CommonUI input routing: %s"),
			UIhUISubsystem::IsCommonUIInputRouted(World) ? TEXT("yes (CommonGameViewportClient)") : TEXT("no (fallback input)"));
		for (uint8 i = 0; i <= static_cast<uint8>(EIhScreen::Day); ++i)
		{
			const EIhScreen Screen = static_cast<EIhScreen>(i);
			const TSubclassOf<UIhActivatableScreen> Class = UI ? UI->ScreenClass(Screen) : UIhUISubsystem::NativeScreenClass(Screen);
			const UIhActivatableScreen* Open = UI ? UI->GetOpenScreen(Screen) : nullptr;
			UE_LOG(LogItsHistoryUI, Display, TEXT("  %-13s %s%s%s"), *StaticEnum<EIhScreen>()->GetNameStringByValue(i),
				Class ? *Class->GetPathName() : TEXT("(none)"), Open ? TEXT("  [open]") : TEXT(""),
				Open && Open->HasCodeLayout() ? TEXT(" [code layout]") : TEXT(""));
		}
	}
}

static FAutoConsoleCommandWithWorldAndArgs GIhUIOpen(
	TEXT("ih.ui.open"),
	TEXT("Open a UI screen with live or preview data. ih.ui.open <hud|wheel|notebook|people|death|timeskip|rebirth|achievements|settings|title|newrun|buildbuy|card|day>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&IhUIConsoleImpl::Open));

static FAutoConsoleCommandWithWorldAndArgs GIhUIClose(
	TEXT("ih.ui.close"),
	TEXT("Close a UI screen. ih.ui.close <screen|all>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&IhUIConsoleImpl::Close));

static FAutoConsoleCommandWithWorldAndArgs GIhUIShot(
	TEXT("ih.ui.shot"),
	TEXT("Open a UI screen and screenshot it to -ihshotsdir (or Saved/IHShots). ih.ui.shot <screen> [name]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&IhUIConsoleImpl::Shot));

static FAutoConsoleCommandWithWorldAndArgs GIhUIBackTest(
	TEXT("ih.ui.backtest"),
	TEXT("Open each screen (default notebook), press Esc through Slate and log IH_UI_BACKTEST <screen> PASS|FAIL, then IH_UI_BACKTEST_DONE <passed>/<total>. ih.ui.backtest [screen ...]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&IhUIConsoleImpl::BackTest));

static FAutoConsoleCommandWithWorldAndArgs GIhUIMoments(
	TEXT("ih.ui.moments"),
	TEXT("Shot runs: hold keeps gameplay cards queued and HUD toasts hidden; release shows them again. ih.ui.moments hold|release"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&IhUIConsoleImpl::Moments));

static FAutoConsoleCommandWithWorldAndArgs GIhUIHud(
	TEXT("ih.ui.hud"),
	TEXT("Proof runs: hide collapses the whole HUD layer (name plate, needs, clock, nearby, key hints); show brings it back. ih.ui.hud hide|show"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&IhUIConsoleImpl::Hud));

static FAutoConsoleCommandWithWorldAndArgs GIhUIList(
	TEXT("ih.ui.list"),
	TEXT("List each UI screen's class (Widget Blueprint or native code layout) and whether it is open."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&IhUIConsoleImpl::List));
