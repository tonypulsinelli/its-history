#include "IHPlayerController.h"

#include "ItsHistory.h"
#include "IHBuildingActor.h"
#include "IHCameraPawn.h"
#include "IHCharacter.h"
#include "IHDebugHUD.h"
#include "IHGameplaySubsystem.h"
#include "IHSimSubsystem.h"
#include "IHTownDirector.h"
#include "IHSettings.h"

#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"

AIHPlayerController::AIHPlayerController()
{
	bShowMouseCursor = true;
	bEnableClickEvents = false;
	bEnableMouseOverEvents = false;
	DefaultMouseCursor = EMouseCursor::Default;
}

AIHCameraPawn* AIHPlayerController::GetCameraPawn() const
{
	return Cast<AIHCameraPawn>(GetPawn());
}

UInputAction* AIHPlayerController::MakeAction(const TCHAR* Name, uint8 ValueType)
{
	UInputAction* A = NewObject<UInputAction>(this, Name);
	A->ValueType = EInputActionValueType(ValueType);
	Actions.Add(A);
	return A;
}

void AIHPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(InputComponent);
	if (!Input)
	{
		UE_LOG(LogItsHistory, Error, TEXT("Enhanced Input is not the default input component; check Config/DefaultInput.ini."));
		return;
	}
	Context = NewObject<UInputMappingContext>(this, TEXT("IMC_ItsHistorySlice"));

	auto Negate = [this]() { return NewObject<UInputModifierNegate>(this); };
	auto Swizzle = [this]() { return NewObject<UInputModifierSwizzleAxis>(this); }; // X -> Y

	UInputAction* Pan = MakeAction(TEXT("IA_Pan"), uint8(EInputActionValueType::Axis2D));
	Context->MapKey(Pan, EKeys::D);
	Context->MapKey(Pan, EKeys::Right);
	Context->MapKey(Pan, EKeys::A).Modifiers.Add(Negate());
	Context->MapKey(Pan, EKeys::Left).Modifiers.Add(Negate());
	Context->MapKey(Pan, EKeys::W).Modifiers.Add(Swizzle());
	Context->MapKey(Pan, EKeys::Up).Modifiers.Add(Swizzle());
	{
		FEnhancedActionKeyMapping& M = Context->MapKey(Pan, EKeys::S);
		M.Modifiers.Add(Swizzle());
		M.Modifiers.Add(Negate());
		FEnhancedActionKeyMapping& M2 = Context->MapKey(Pan, EKeys::Down);
		M2.Modifiers.Add(Swizzle());
		M2.Modifiers.Add(Negate());
	}
	Input->BindAction(Pan, ETriggerEvent::Triggered, this, &AIHPlayerController::OnPan);

	UInputAction* Rotate = MakeAction(TEXT("IA_Rotate"), uint8(EInputActionValueType::Axis1D));
	Context->MapKey(Rotate, EKeys::E);
	Context->MapKey(Rotate, EKeys::Q).Modifiers.Add(Negate());
	Input->BindAction(Rotate, ETriggerEvent::Triggered, this, &AIHPlayerController::OnRotate);

	UInputAction* ZoomA = MakeAction(TEXT("IA_Zoom"), uint8(EInputActionValueType::Axis1D));
	Context->MapKey(ZoomA, EKeys::MouseWheelAxis);
	Context->MapKey(ZoomA, EKeys::Equals);
	Context->MapKey(ZoomA, EKeys::Add);
	Context->MapKey(ZoomA, EKeys::Hyphen).Modifiers.Add(Negate());
	Context->MapKey(ZoomA, EKeys::Subtract).Modifiers.Add(Negate());
	Input->BindAction(ZoomA, ETriggerEvent::Triggered, this, &AIHPlayerController::OnZoom);

	auto Button = [&](const TCHAR* Name, FKey Key, void (AIHPlayerController::*Fn)(const FInputActionValue&))
	{
		UInputAction* A = MakeAction(Name, uint8(EInputActionValueType::Boolean));
		Context->MapKey(A, Key);
		Input->BindAction(A, ETriggerEvent::Started, this, Fn);
		return A;
	};
	Button(TEXT("IA_Click"), EKeys::LeftMouseButton, &AIHPlayerController::OnClick);
	Button(TEXT("IA_Pause"), EKeys::SpaceBar, &AIHPlayerController::OnPause);
	Button(TEXT("IA_Speed1"), EKeys::One, &AIHPlayerController::OnSpeed1);
	Button(TEXT("IA_Speed2"), EKeys::Two, &AIHPlayerController::OnSpeed2);
	Button(TEXT("IA_Speed3"), EKeys::Three, &AIHPlayerController::OnSpeed3);
	Button(TEXT("IA_Speed4"), EKeys::Four, &AIHPlayerController::OnSpeed4);
	Button(TEXT("IA_Director"), EKeys::Zero, &AIHPlayerController::OnDirector);
	Button(TEXT("IA_Autopilot"), EKeys::P, &AIHPlayerController::OnAutopilot);
	Button(TEXT("IA_Follow"), EKeys::F, &AIHPlayerController::OnFollow);
	Button(TEXT("IA_Overview"), EKeys::O, &AIHPlayerController::OnOverview);
	Button(TEXT("IA_Notebook"), EKeys::N, &AIHPlayerController::OnNotebook);
	Button(TEXT("IA_Cancel"), EKeys::Escape, &AIHPlayerController::OnCancel);
	Button(TEXT("IA_Confirm"), EKeys::Enter, &AIHPlayerController::OnConfirm);
#if !UE_BUILD_SHIPPING
	// Test keys for the first playable (not in Shipping): F8 skips a season (13 weeks), F9 ends the life now.
	Button(TEXT("IA_DebugSkipSeason"), EKeys::F8, &AIHPlayerController::OnDebugSkipSeason);
	Button(TEXT("IA_DebugDie"), EKeys::F9, &AIHPlayerController::OnDebugDie);
#endif
}

void AIHPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (ULocalPlayer* LP = GetLocalPlayer())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LP))
		{
			if (Context) Sub->AddMappingContext(Context, 0);
		}
	}
	ApplyStartAutopilot();
	FInputModeGameAndUI Mode;
	Mode.SetHideCursorDuringCapture(false);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(Mode);

	if (UIHSimSubsystem* Sim = UIHSimSubsystem::Get(this))
	{
		Sim->OnPhaseChanged.AddDynamic(this, &AIHPlayerController::HandlePhaseChanged);
	}
}

void AIHPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UIHSimSubsystem* Sim = UIHSimSubsystem::Get(this)) Sim->OnPhaseChanged.RemoveAll(this);
	Super::EndPlay(Reason);
}

void AIHPlayerController::OnPan(const FInputActionValue& Value)
{
	if (AIHCameraPawn* Cam = GetCameraPawn()) Cam->Pan(Value.Get<FVector2D>(), GetWorld()->GetDeltaSeconds());
}

void AIHPlayerController::OnRotate(const FInputActionValue& Value)
{
	if (AIHCameraPawn* Cam = GetCameraPawn()) Cam->Orbit(Value.Get<float>() * 90.f * GetWorld()->GetDeltaSeconds(), 0.f);
}

void AIHPlayerController::OnZoom(const FInputActionValue& Value)
{
	const float V = Value.Get<float>();
	const bool bKeys = IsInputKeyDown(EKeys::Equals) || IsInputKeyDown(EKeys::Add) || IsInputKeyDown(EKeys::Hyphen) || IsInputKeyDown(EKeys::Subtract);
	// Wheel: one step per notch. Keys held: about three steps a second.
	if (AIHCameraPawn* Cam = GetCameraPawn()) Cam->Zoom(bKeys ? V * 3.f * GetWorld()->GetDeltaSeconds() : FMath::Sign(V));
}

FIHFocus AIHPlayerController::FocusFromActor(AActor* Actor) const
{
	FIHFocus F;
	if (const AIHCharacter* C = Cast<AIHCharacter>(Actor))
	{
		F.Kind = EIHFocusKind::Person;
		F.Id = C->GetSimId();
	}
	else if (const AIHBuildingActor* B = Cast<AIHBuildingActor>(Actor))
	{
		F.Kind = EIHFocusKind::Building;
		F.Id = B->GetSimId();
	}
	return F;
}

void AIHPlayerController::OnClick(const FInputActionValue& Value)
{
	UIHSimSubsystem* Sim = UIHSimSubsystem::Get(this);
	if (!Sim) return;
	float MX = 0.f, MY = 0.f;
	if (!GetMousePosition(MX, MY)) return;
	const FVector2D Mouse(MX, MY);

	// The HUD gets first say (buttons, menus).
	if (AIHDebugHUD* Hud = Cast<AIHDebugHUD>(GetHUD()))
	{
		if (Hud->HandleClick(Mouse)) return;
	}
	if (Sim->GetPhase() != EIHPhase::Living) return;

	FHitResult Hit;
	if (!GetHitResultAtScreenPosition(Mouse, ECC_Visibility, true, Hit)) return;
	AIHTownDirector* Director = AIHTownDirector::Get(this);
	const FIHFocus Clicked = FocusFromActor(Hit.GetActor());
	if (Clicked.Kind == EIHFocusKind::Person && Clicked.Id == Sim->GetPlayerPerson())
	{
		// Yourself: follow, and open your own menu (medicine, risks).
		FollowPlayer();
		Sim->SetFocus(Clicked);
		return;
	}
	if (Clicked.IsSet())
	{
		Sim->SetFocus(Clicked);
		return;
	}
	Sim->SetFocus(FIHFocus());
	if (Director) Director->MovePlayerTo(Hit.ImpactPoint);
}

void AIHPlayerController::ChooseVerb(const FIHVerbOption& Verb)
{
	UIHSimSubsystem* Sim = UIHSimSubsystem::Get(this);
	AIHTownDirector* Director = AIHTownDirector::Get(this);
	if (!Sim || !Director) return;
	Sim->SetFocus(FIHFocus());
	Director->RequestVerb(Verb);
}

void AIHPlayerController::OnPause(const FInputActionValue&) { if (UIHSimSubsystem* S = UIHSimSubsystem::Get(this)) S->TogglePause(); }
void AIHPlayerController::OnSpeed1(const FInputActionValue&) { SetPlayerSpeed(EIHSpeed::Normal); }
void AIHPlayerController::OnSpeed2(const FInputActionValue&) { SetPlayerSpeed(EIHSpeed::Fast); }
void AIHPlayerController::OnSpeed3(const FInputActionValue&) { SetPlayerSpeed(EIHSpeed::Faster); }
void AIHPlayerController::OnSpeed4(const FInputActionValue&) { SetPlayerSpeed(EIHSpeed::Ultra); }
void AIHPlayerController::OnDirector(const FInputActionValue&) { ReturnToDirector(); }
static UIHGameplaySubsystem* GameplayOf(const APlayerController* PC)
{
	const UGameInstance* GI = PC ? PC->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UIHGameplaySubsystem>() : nullptr;
}

void AIHPlayerController::OnAutopilot(const FInputActionValue&)
{
	if (UIHGameplaySubsystem* G = GameplayOf(this)) G->SetAutopilot(!G->IsAutopilot());
}

void AIHPlayerController::OnDebugSkipSeason(const FInputActionValue&)
{
	if (UIHSimSubsystem* S = UIHSimSubsystem::Get(this))
	{
		UE_LOG(LogTemp, Display, TEXT("IH_DEBUG skip season (F8)"));
		S->AdvanceWeeks(13);
	}
}

void AIHPlayerController::OnDebugDie(const FInputActionValue&)
{
	if (UIHSimSubsystem* S = UIHSimSubsystem::Get(this))
	{
		UE_LOG(LogTemp, Display, TEXT("IH_DEBUG die now (F9)"));
		S->DebugDie(TEXT("Heart failure"));
	}
}

void AIHPlayerController::SetPlayerSpeed(EIHSpeed Speed)
{
	if (UIHGameplaySubsystem* G = GameplayOf(this)) { G->SetPlayerSpeed(Speed); return; }
	if (UIHSimSubsystem* S = UIHSimSubsystem::Get(this)) S->SetSpeed(Speed);
}

void AIHPlayerController::ReturnToDirector()
{
	if (UIHGameplaySubsystem* G = GameplayOf(this)) G->ReturnToDirector();
}

bool AIHPlayerController::QueueActivity(FName Id)
{
	UIHGameplaySubsystem* G = GameplayOf(this);
	return G && G->QueueActivity(Id);
}

// SLC-37: a player's game starts with Autopilot off (Tony, 17 Dec), so they drive their own
// character. Machine runs (editor, unattended, automation, shots/smoke/proof flags) keep it on.
void AIHPlayerController::ApplyStartAutopilot()
{
	const UIHSettings* S = UIHSettings::Get();
	if (!S || S->bAutopilotAtStart) return;
	if (GIsEditor || GIsAutomationTesting || FApp::IsUnattended()) return;
	static const TCHAR* const MachineRuns[] = {
		TEXT("ihautopilot"), TEXT("ihshots"), TEXT("ihsmoke"), TEXT("ihautobirth"), TEXT("ihgapproof"),
		TEXT("ihcastproof"), TEXT("ihwearproof"), TEXT("ihlightproof"), TEXT("ihintproof") };
	for (const TCHAR* Flag : MachineRuns)
	{
		if (FParse::Param(FCommandLine::Get(), Flag)) { return; }
	}
	SetAutopilot(false);
	UE_LOG(LogTemp, Display, TEXT("IH_AUTOPILOT off at start (P turns it on)"));
}

void AIHPlayerController::SetAutopilot(bool bOn)
{
	if (UIHGameplaySubsystem* G = GameplayOf(this)) G->SetAutopilot(bOn);
}
void AIHPlayerController::OnFollow(const FInputActionValue&) { FollowPlayer(); }
void AIHPlayerController::OnOverview(const FInputActionValue&) { ShowOverview(); }

void AIHPlayerController::OnNotebook(const FInputActionValue&)
{
	if (AIHDebugHUD* Hud = Cast<AIHDebugHUD>(GetHUD())) Hud->ToggleNotebook();
}

void AIHPlayerController::OnCancel(const FInputActionValue&)
{
	if (AIHDebugHUD* Hud = Cast<AIHDebugHUD>(GetHUD()))
	{
		if (Hud->CloseTopPanel()) return;
	}
	if (UIHSimSubsystem* S = UIHSimSubsystem::Get(this)) S->SetFocus(FIHFocus());
}

void AIHPlayerController::OnConfirm(const FInputActionValue&)
{
	UIHSimSubsystem* S = UIHSimSubsystem::Get(this);
	if (S && S->GetPhase() == EIHPhase::Ended) S->StartNewRun(0);
}

void AIHPlayerController::FollowPlayer()
{
	AIHCameraPawn* Cam = GetCameraPawn();
	AIHTownDirector* Director = AIHTownDirector::Get(this);
	if (Cam && Director && Director->GetPlayerCharacter()) Cam->Follow(Director->GetPlayerCharacter());
}

void AIHPlayerController::ShowOverview()
{
	AIHCameraPawn* Cam = GetCameraPawn();
	AIHTownDirector* Director = AIHTownDirector::Get(this);
	FVector Focus; float Pitch, Dist;
	if (Cam && Director && Director->GetOverviewView(Focus, Pitch, Dist)) Cam->SetView(Focus, -28.f, Pitch, Dist, false);
	else if (Cam && Director) Cam->SetView(Director->GetTownCentre(), -28.f, -48.f, Director->GetTownExtent() * 1.5f, false);
}

void AIHPlayerController::HandlePhaseChanged(EIHPhase NewPhase, EIHPhase OldPhase)
{
	if (NewPhase == EIHPhase::TimeSkip)
	{
		ShowOverview();
	}
	else if (NewPhase == EIHPhase::Reborn || (NewPhase == EIHPhase::Living && OldPhase == EIHPhase::Boot))
	{
		// Follow once the new body exists (next tick); see PlayerTick.
		if (AIHCameraPawn* Cam = GetCameraPawn()) Cam->Follow(nullptr);
	}
}

void AIHPlayerController::UpdateHover()
{
	FIHFocus NewHover;
	AActor* NewActor = nullptr;
	float MX = 0.f, MY = 0.f;
	if (GetMousePosition(MX, MY))
	{
		const FVector2D Mouse(MX, MY);
		FHitResult Hit;
		if (GetHitResultAtScreenPosition(Mouse, ECC_Visibility, true, Hit))
		{
			NewHover = FocusFromActor(Hit.GetActor());
			if (NewHover.IsSet()) NewActor = Hit.GetActor();
		}
	}
	if (HoverActor.Get() == NewActor) { Hover = NewHover; return; }
	const UIHSimSubsystem* Sim = UIHSimSubsystem::Get(this);
	const FIHFocus Focus = Sim ? Sim->GetFocus() : FIHFocus();
	auto SetLit = [](AActor* A, bool bOn)
	{
		if (AIHCharacter* C = Cast<AIHCharacter>(A)) C->SetHighlighted(bOn);
		else if (AIHBuildingActor* B = Cast<AIHBuildingActor>(A)) B->SetHighlighted(bOn);
	};
	if (AActor* Old = HoverActor.Get())
	{
		if (!(FocusFromActor(Old) == Focus)) SetLit(Old, false);
	}
	if (NewActor) SetLit(NewActor, true);
	HoverActor = NewActor;
	Hover = NewHover;
}

void AIHPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	AIHCameraPawn* Cam = GetCameraPawn();
	UIHSimSubsystem* Sim = UIHSimSubsystem::Get(this);

	// Right-drag orbits and tilts; middle-drag pans.
	float MX = 0.f, MY = 0.f;
	const bool bHaveMouse = GetMousePosition(MX, MY);
	const FVector2D Mouse(MX, MY);
	if (Cam && bHaveMouse && bHadLastMouse)
	{
		const FVector2D Delta = Mouse - LastMouse;
		if (IsInputKeyDown(EKeys::RightMouseButton)) Cam->Orbit(Delta.X * 0.25f, -Delta.Y * 0.15f);
		if (IsInputKeyDown(EKeys::MiddleMouseButton)) Cam->Pan(FVector2D(-Delta.X, Delta.Y) * 0.15f, DeltaTime);
	}
	LastMouse = Mouse;
	bHadLastMouse = bHaveMouse;

	// Keep following the player's current body (it changes at rebirth).
	if (Cam && Sim && (Sim->GetPhase() == EIHPhase::Living || Sim->GetPhase() == EIHPhase::Reborn))
	{
		AIHTownDirector* Director = AIHTownDirector::Get(this);
		AActor* Body = Director ? Director->GetPlayerCharacter() : nullptr;
		const bool bLost = !Cam->GetFollowTarget() && Cam->IsFollowing() == false && Body && Sim->GetPhaseTime() < 0.5f;
		if (Body && (Cam->GetFollowTarget() != Body) && (Cam->IsFollowing() || bLost))
		{
			Cam->Follow(Body);
		}
	}
	UpdateHover();
}
