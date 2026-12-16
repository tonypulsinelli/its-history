#include "IHDebugHUD.h"

#include "ItsHistory.h"
#include "IHBuildingActor.h"
#include "IHCharacter.h"
#include "IHPlayerController.h"
#include "IHSettings.h"
#include "IHSimSubsystem.h"
#include "IHStrings.h"
#include "IHTownDirector.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"

#define LOCTEXT_NAMESPACE "ItsHistoryHUD"

namespace
{
	const FLinearColor PaperC = IHColors::Paper;
	const FLinearColor InkC = IHColors::Ink;
	const FLinearColor Shade(0.02f, 0.02f, 0.025f, 0.55f);

	FLinearColor WithA(FLinearColor C, float A) { C.A = A; return C; }

	FString AgeText(float Years)
	{
		if (Years < 1.f) return FString::Printf(TEXT("%d weeks"), FMath::Max(1, int32(Years * 52.f)));
		return FString::Printf(TEXT("%d"), int32(Years));
	}

	const TCHAR* StageName(EIHLifeStage Stage)
	{
		switch (Stage)
		{
		case EIHLifeStage::Infant: return TEXT("Infant");
		case EIHLifeStage::Child: return TEXT("Child");
		case EIHLifeStage::Adolescent: return TEXT("Teenager");
		case EIHLifeStage::Adult: return TEXT("Adult");
		case EIHLifeStage::Elder: return TEXT("Elder");
		}
		return TEXT("");
	}

	FString ClockText(float Hour)
	{
		const int32 H = int32(Hour) % 24;
		const int32 M = int32(FMath::Frac(Hour) * 60.f) / 10 * 10;
		return FString::Printf(TEXT("%d:%02d %s"), H % 12 == 0 ? 12 : H % 12, M, H < 12 ? TEXT("AM") : TEXT("PM"));
	}

	FString CausalTitle(const FString& Rule)
	{
		FString Fallback = FString::Printf(TEXT("The loop closes (%s)."), *Rule);
		if (Rule == TEXT("own_father")) Fallback = TEXT("You are your own father's son.");
		if (Rule == TEXT("own_mother")) Fallback = TEXT("You are your own mother's child.");
		if (Rule == TEXT("own_grandchild")) Fallback = TEXT("You are your own grandchild.");
		return FIHStrings::Get().Text(TEXT("loop_title_") + Rule, Fallback);
	}

	/** Narrative text for Id, with a variant that stays the same for this run and life. */
	FString Say(const UIHSimSubsystem* Sim, int32 Life, const TCHAR* Id, const FString& Fallback, const TMap<FString, FString>& Args = {})
	{
		const uint32 Pick = FIHStrings::PickFor(Sim ? Sim->GetSeed() : 0, Life, Id);
		return FIHStrings::Get().Text(Id, Fallback, Args, Pick);
	}

	FString LowerFirst(FString S)
	{
		if (S.Len() > 0) S[0] = FChar::ToLower(S[0]);
		return S;
	}

	FString FirstWord(const FString& Name)
	{
		FString First, Rest;
		return Name.Split(TEXT(" "), &First, &Rest) ? First : Name;
	}

	FString LastWord(const FString& Name)
	{
		FString Rest, Last;
		return Name.Split(TEXT(" "), &Rest, &Last, ESearchCase::IgnoreCase, ESearchDir::FromEnd) ? Last : Name;
	}
}

AIHDebugHUD::AIHDebugHUD() = default;

void AIHDebugHUD::BeginPlay()
{
	Super::BeginPlay();
	Sim = UIHSimSubsystem::Get(this);
	BigFont = GEngine->GetLargeFont();
	BodyFont = GEngine->GetMediumFont();
	SmallFont = GEngine->GetSmallFont();
	if (Sim)
	{
		Sim->OnFact.AddDynamic(this, &AIHDebugHUD::HandleFact);
		Sim->OnVerbDone.AddDynamic(this, &AIHDebugHUD::HandleVerbDone);
		Sim->OnAchievement.AddDynamic(this, &AIHDebugHUD::HandleAchievement);
	}
}

void AIHDebugHUD::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Sim)
	{
		Sim->OnFact.RemoveAll(this);
		Sim->OnVerbDone.RemoveAll(this);
		Sim->OnAchievement.RemoveAll(this);
	}
	Super::EndPlay(Reason);
}

void AIHDebugHUD::HandleFact(const FIHFactView& Fact)
{
	if (!Fact.bInvolvesPlayer && !Fact.bCausedByPlayer && Fact.Significance < 0.5f) return;
	Ticker.Add({ Fact, Now });
	if (Ticker.Num() > 7) Ticker.RemoveAt(0);
}

void AIHDebugHUD::HandleVerbDone(const FIHVerbOption& Verb, const FIHVerbResult& Result)
{
	FLinearColor Color = Result.bSuccess ? IHColors::InkBlue : IHColors::PencilGrey;
	if (Verb.bPastLife) Color = IHColors::EchoAmber;
	FString Msg = Result.Message.ToString();
	if (Result.bStoryIsWrong) Msg += TEXT("  (That isn't how it was.)");
	Toasts.Add({ Msg, Color, Now });
	if (Toasts.Num() > 3) Toasts.RemoveAt(0);
}

void AIHDebugHUD::HandleAchievement(const FString& Name)
{
	Toasts.Add({ FIHStrings::Get().Text(TEXT("achievement_toast"), TEXT("Achievement: {name}"), { { TEXT("name"), Name } }), IHColors::EchoAmber, Now });
}

bool AIHDebugHUD::HandleClick(const FVector2D& InMouse)
{
	if (!Sim || Sim->UIOwnsHud()) return false;
	for (int32 i = Buttons.Num() - 1; i >= 0; --i)
	{
		if (Buttons[i].Box.IsInside(InMouse))
		{
			TFunction<void()> Fn = Buttons[i].OnClick;
			if (Fn) Fn();
			return true;
		}
	}
	for (const FBox2D& B : Blockers)
	{
		if (B.IsInside(InMouse)) return true;
	}
	return false;
}

bool AIHDebugHUD::CloseTopPanel()
{
	if (bNotebook) { bNotebook = false; return true; }
	if (Sim && Sim->GetFocus().IsSet()) { Sim->SetFocus(FIHFocus()); return true; }
	return false;
}

// --- helpers ---------------------------------------------------------------

void AIHDebugHUD::Panel(float X, float Y, float W, float H, const FLinearColor& Color, bool bBlocksClicks)
{
	DrawRect(Color, X * S, Y * S, W * S, H * S);
	if (bBlocksClicks) Blockers.Add(FBox2D(FVector2D(X * S, Y * S), FVector2D((X + W) * S, (Y + H) * S)));
}

FVector2D AIHDebugHUD::Measure(const FString& Str, UFont* Font, float Scale)
{
	float W = 0.f, H = 0.f;
	GetTextSize(Str, W, H, Font, Scale * S);
	return FVector2D(W / S, H / S);
}

float AIHDebugHUD::Text(const FString& Str, float X, float Y, const FLinearColor& Color, UFont* Font, float Scale, bool bCentre)
{
	const FVector2D Size = Measure(Str, Font, Scale);
	const float Left = bCentre ? X - Size.X * 0.5f : X;
	DrawText(Str, Color, Left * S, Y * S, Font, Scale * S);
	return Size.Y;
}

TArray<FString> AIHDebugHUD::Wrap(const FString& Str, UFont* Font, float Scale, float MaxWidth)
{
	TArray<FString> Lines, Words;
	Str.ParseIntoArray(Words, TEXT(" "));
	FString Line;
	for (const FString& Word : Words)
	{
		const FString Try = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
		if (!Line.IsEmpty() && Measure(Try, Font, Scale).X > MaxWidth)
		{
			Lines.Add(Line);
			Line = Word;
		}
		else
		{
			Line = Try;
		}
	}
	if (!Line.IsEmpty()) Lines.Add(Line);
	return Lines;
}

bool AIHDebugHUD::Button(const FString& Label, float X, float Y, float W, float H, bool bActive, bool bEnabled, TFunction<void()> OnClick, const FLinearColor& Accent)
{
	const FBox2D Box(FVector2D(X * S, Y * S), FVector2D((X + W) * S, (Y + H) * S));
	const bool bHover = bEnabled && Box.IsInside(Mouse);
	FLinearColor Fill = bActive ? Accent : (bHover ? WithA(Accent, 0.25f) : WithA(PaperC, 0.0f));
	DrawRect(Fill, X * S, Y * S, W * S, H * S);
	if (!bActive) DrawRect(WithA(Accent, bEnabled ? 0.6f : 0.2f), X * S, (Y + H - 2.f) * S, W * S, 2.f * S);
	const FLinearColor TextC = bActive ? PaperC : (bEnabled ? InkC : IHColors::PencilGrey);
	const FVector2D Size = Measure(Label, BodyFont, 0.9f);
	Text(Label, X + W * 0.5f, Y + (H - Size.Y) * 0.5f, TextC, BodyFont, 0.9f, true);
	if (bEnabled && OnClick) Buttons.Add({ Box, MoveTemp(OnClick) });
	return bHover;
}

// --- frame -----------------------------------------------------------------

void AIHDebugHUD::DrawHUD()
{
	Super::DrawHUD();
	Buttons.Reset();
	Blockers.Reset();
	if (!Canvas || !Sim || Sim->UIOwnsHud()) return;
	const float Delta = GetWorld()->GetDeltaSeconds();
	Now += Delta;
	TitleTime += Delta;
	S = Canvas->ClipY / 1080.f;
	if (PlayerOwner)
	{
		float MX = 0.f, MY = 0.f;
		if (PlayerOwner->GetMousePosition(MX, MY)) Mouse = FVector2D(MX, MY);
	}

	switch (Sim->GetPhase())
	{
	case EIHPhase::Living:
		DrawTopBar();
		DrawTicker();
		DrawLifeCard();
		DrawHoverLabel();
		DrawFocusMenu();
		if (bNotebook) DrawNotebook();
		DrawToasts();
		break;
	case EIHPhase::Dying: DrawDying(); break;
	case EIHPhase::TimeSkip: DrawTimeSkip(); if (Sim->IsAwaitingBirthChoice()) DrawBirthChoice(); break;
	case EIHPhase::Reborn: DrawTopBar(); DrawReborn(); break;
	case EIHPhase::Ended: DrawEnded(); break;
	default: break;
	}
	if (TitleTime < 7.f) DrawTitle();
}

void AIHDebugHUD::DrawTitle()
{
	const float W = Canvas->ClipX / S;
	const float A = FMath::Clamp(FMath::Min(TitleTime / 0.8f, (7.f - TitleTime) / 1.2f), 0.f, 1.f);
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.45f * A), 0.f, 380.f * S, Canvas->ClipX, 260.f * S);
	Text(FIHStrings::Get().Text(TEXT("title_game"), TEXT("It's History")).ToUpper(), W * 0.5f, 420.f, WithA(PaperC, A), BigFont, 3.2f, true);
	// The credit must always read "Apoth/TP": the settings value is the source of truth, the narrative line only if it agrees.
	const FString Credit = FIHStrings::Get().Text(TEXT("title_credit"), UIHSettings::Get()->CreatorCredit);
	Text(Credit.Contains(TEXT("Apoth/TP")) ? Credit : UIHSettings::Get()->CreatorCredit, W * 0.5f, 545.f, WithA(IHColors::EchoAmber, A), BodyFont, 1.4f, true);
}

void AIHDebugHUD::DrawTopBar()
{
	const float W = Canvas->ClipX / S;
	const UIHSettings* Set = UIHSettings::Get();
	Panel(0.f, 0.f, W, 58.f, WithA(PaperC, 0.92f));
	const FIHDate D = Sim->GetDate();
	Text(FString::Printf(TEXT("%s, %s"), *Set->StreetName, *Set->TownName), 24.f, 10.f, InkC, BodyFont, 1.1f);
	Text(FString::Printf(TEXT("%s, week %d   %s"), *D.YearLabel, D.Week + 1, *ClockText(D.Hour)), 24.f, 34.f, IHColors::PencilGrey, SmallFont, 1.f);

	const EIHSpeed Speed = Sim->GetSpeed();
	const EIHSpeed Effective = Sim->GetEffectiveSpeed();
	const TCHAR* Labels[] = { TEXT("II"), TEXT(">"), TEXT(">>"), TEXT(">>>"), TEXT("x120") };
	float X = W - 5 * 70.f - 24.f;
	for (int32 i = 0; i < 5; ++i)
	{
		const EIHSpeed This = EIHSpeed(i);
		UIHSimSubsystem* SimPtr = Sim;
		Button(Labels[i], X, 10.f, 62.f, 38.f, Speed == This, true, [SimPtr, This]() { SimPtr->SetSpeed(This); }, IHColors::InkBlue);
		X += 70.f;
	}
	if (Effective != Speed)
	{
		Text(TEXT("Early years pass quickly"), W - 5 * 70.f - 260.f, 22.f, IHColors::PencilGrey, SmallFont, 1.f);
	}
}

void AIHDebugHUD::DrawLifeCard()
{
	const FIHLifeView L = Sim->GetPlayerLife();
	if (L.Person < 0) return;
	const float H = Canvas->ClipY / S;
	const float X = 24.f, W = 430.f, PH = 196.f, Y = H - PH - 24.f;
	Panel(X, Y, W, PH, WithA(PaperC, 0.94f));
	DrawRect(IHColors::InkBlue, X * S, Y * S, 6.f * S, PH * S);
	Text(L.Name, X + 22.f, Y + 12.f, IHColors::InkBlue, BigFont, 1.f);
	Text(FString::Printf(TEXT("Life %d   %s   age %s   born %s%s"), L.LifeNumber, StageName(L.Stage), *AgeText(L.AgeYears), *L.BirthYearLabel,
		L.bOnMedicine ? TEXT("   on medicine") : TEXT("")),
		X + 22.f, Y + 52.f, InkC, SmallFont, 1.f);

	// Actions left this week as dots.
	Text(TEXT("This week"), X + 22.f, Y + 80.f, IHColors::PencilGrey, SmallFont, 1.f);
	for (int32 i = 0; i < 3; ++i)
	{
		const FLinearColor C = i < L.ActionsLeft ? IHColors::InkBlue : WithA(IHColors::PencilGrey, 0.4f);
		DrawRect(C, (X + 110.f + i * 22.f) * S, (Y + 84.f) * S, 14.f * S, 14.f * S);
	}
	Text(FString::Printf(TEXT("Children %d   Town %d"), L.Children, L.Population), X + 200.f, Y + 80.f, IHColors::PencilGrey, SmallFont, 1.f);

	UIHSimSubsystem* SimPtr = Sim;
	const bool bRomance = L.bOpenToRomance, bChild = L.bTryingForChild;
	Button(bRomance ? TEXT("Open to love: yes") : TEXT("Open to love: no"), X + 22.f, Y + 110.f, 190.f, 32.f, bRomance, true,
		[SimPtr, bRomance]() { SimPtr->SetOpenToRomance(!bRomance); }, IHColors::InkBlue);
	Button(bChild ? TEXT("Trying for a child") : TEXT("Not trying for a child"), X + 222.f, Y + 110.f, 190.f, 32.f, bChild, L.Partner >= 0,
		[SimPtr, bChild]() { SimPtr->SetTryingForChild(!bChild); }, IHColors::InkBlue);
	const FString Ach = L.Achievements.Num() > 0 ? FString::Printf(TEXT("Achievements: %s"), *FString::Join(L.Achievements, TEXT(", "))) : TEXT("N: notebook   O: whole town   F: follow");
	Text(Ach, X + 22.f, Y + 156.f, L.Achievements.Num() > 0 ? IHColors::EchoAmber : IHColors::PencilGrey, SmallFont, 1.f);
}

void AIHDebugHUD::DrawTicker()
{
	const float W = Canvas->ClipX / S;
	float Y = 76.f;
	for (int32 i = Ticker.Num() - 1; i >= 0; --i)
	{
		const FTicker& T = Ticker[i];
		const float Age = Now - T.Time;
		if (Age > 24.f) continue;
		const float A = FMath::Clamp((24.f - Age) / 3.f, 0.f, 1.f) * FMath::Clamp(Age / 0.3f, 0.f, 1.f);
		const FLinearColor C = T.Fact.bCausedByPlayer ? IHColors::EchoAmber : (T.Fact.bInvolvesPlayer ? IHColors::InkBlue : InkC);
		const TArray<FString> Lines = Wrap(FString::Printf(TEXT("%d  %s"), T.Fact.Year, *T.Fact.Text), SmallFont, 1.f, 380.f);
		const float PH = 12.f + Lines.Num() * 20.f;
		Panel(W - 424.f, Y, 400.f, PH, WithA(PaperC, 0.85f * A), false);
		DrawRect(WithA(C, A), (W - 424.f) * S, Y * S, 4.f * S, PH * S);
		float LY = Y + 6.f;
		for (const FString& Line : Lines) LY += Text(Line, W - 414.f, LY, WithA(C, A), SmallFont, 1.f);
		Y += PH + 8.f;
	}
}

void AIHDebugHUD::DrawHoverLabel()
{
	const AIHPlayerController* PC = Cast<AIHPlayerController>(PlayerOwner);
	if (!PC) return;
	const FIHFocus Hover = PC->GetHover();
	if (!Hover.IsSet() || Hover == Sim->GetFocus()) return;
	FString Label;
	FLinearColor C = InkC;
	if (Hover.Kind == EIHFocusKind::Person)
	{
		FIHPersonView P;
		if (!Sim->GetPerson(Hover.Id, P)) return;
		Label = P.bIsPlayer ? FString::Printf(TEXT("%s (you)"), *P.FullName()) : P.FullName();
		if (P.bIsPlayer) C = IHColors::InkBlue;
		else if (P.bRemembersPastSelf || P.bDescendantOfPastSelf) C = IHColors::EchoAmber;
	}
	else
	{
		FIHBuildingView B;
		if (!Sim->GetBuilding(Hover.Id, B)) return;
		Label = B.OccupantFamily.IsEmpty() ? B.Name : FString::Printf(TEXT("%s, the %s home"), *B.Name, *B.OccupantFamily);
		if (B.bPastLifeHome) C = IHColors::EchoAmber;
	}
	const FVector2D Size = Measure(Label, BodyFont, 0.9f);
	const float X = Mouse.X / S + 18.f, Y = Mouse.Y / S + 18.f;
	Panel(X - 8.f, Y - 4.f, Size.X + 16.f, Size.Y + 8.f, WithA(PaperC, 0.9f), false);
	Text(Label, X, Y, C, BodyFont, 0.9f);
}

void AIHDebugHUD::DrawFocusMenu()
{
	const FIHFocus Focus = Sim->GetFocus();
	if (!Focus.IsSet()) return;
	AIHTownDirector* Director = AIHTownDirector::Get(this);
	AActor* Target = nullptr;
	FString Title, Sub;
	FLinearColor TitleC = InkC;
	if (Focus.Kind == EIHFocusKind::Person)
	{
		FIHPersonView P;
		if (!Sim->GetPerson(Focus.Id, P)) return;
		Target = Director ? Director->FindCharacter(Focus.Id) : nullptr;
		Title = P.bIsPlayer ? FString::Printf(TEXT("%s (you)"), *P.FullName()) : P.FullName();
		Sub = FString::Printf(TEXT("%s, %s"), StageName(P.Stage), *AgeText(P.AgeYears));
		if (P.Familiarity > 0.05f)
		{
			const TCHAR* Feel = P.AffinityToPlayer > 0.4f ? TEXT("fond of you") : P.AffinityToPlayer > 0.1f ? TEXT("friendly") :
				P.AffinityToPlayer < -0.3f ? TEXT("can't stand you") : P.AffinityToPlayer < -0.05f ? TEXT("wary of you") : TEXT("knows you");
			Sub += FString::Printf(TEXT(", %s"), Feel);
		}
		else
		{
			Sub += TEXT(", a stranger");
		}
		if (P.bRemembersPastSelf) { Sub += TEXT(". Remembers someone you were."); TitleC = IHColors::EchoAmber; }
		else if (P.bDescendantOfPastSelf) { Sub += TEXT(". Your blood, from another life."); TitleC = IHColors::EchoAmber; }
	}
	else if (Focus.Kind == EIHFocusKind::Building)
	{
		FIHBuildingView B;
		if (!Sim->GetBuilding(Focus.Id, B)) return;
		Target = Director ? Director->FindBuilding(Focus.Id) : nullptr;
		Title = B.Name;
		const TCHAR* Stages[] = { TEXT("well kept"), TEXT("worn"), TEXT("shabby"), TEXT("derelict"), TEXT("a ruin"), TEXT("an empty lot") };
		Sub = FString::Printf(TEXT("%s%s"), Stages[FMath::Clamp(int32(B.Stage), 0, 5)],
			B.OccupantFamily.IsEmpty() ? TEXT(", empty") : *FString::Printf(TEXT(", the %s family"), *B.OccupantFamily));
		if (B.bPlayerHome) Sub += TEXT(". Your home.");
		if (B.bPastLifeHome) { Sub += TEXT(" You lived here once."); TitleC = IHColors::EchoAmber; }
	}

	const TArray<FIHVerbOption> Verbs = Sim->GetVerbsFor(Focus);
	const float PW = 440.f;
	float PX = 0.f, PY = 0.f;
	if (Target)
	{
		const FVector Screen = Project(Target->GetActorLocation() + FVector(0, 0, 150.f), false);
		PX = Screen.X / S + 40.f;
		PY = Screen.Y / S - 60.f;
	}
	else
	{
		PX = Canvas->ClipX / S * 0.5f + 80.f;
		PY = 200.f;
	}
	const TArray<FString> SubLines = Wrap(Sub, SmallFont, 1.f, PW - 32.f);
	const float PH = 64.f + SubLines.Num() * 20.f + Verbs.Num() * 40.f + (Verbs.Num() == 0 ? 30.f : 0.f);
	PX = FMath::Clamp(PX, 10.f, Canvas->ClipX / S - PW - 10.f);
	PY = FMath::Clamp(PY, 70.f, Canvas->ClipY / S - PH - 10.f);
	Panel(PX, PY, PW, PH, WithA(PaperC, 0.96f));
	Text(Title, PX + 16.f, PY + 10.f, TitleC, BodyFont, 1.15f);
	float Y = PY + 44.f;
	for (const FString& Line : SubLines) Y += Text(Line, PX + 16.f, Y, IHColors::PencilGrey, SmallFont, 1.f);
	Y += 10.f;
	if (Verbs.Num() == 0) Text(TEXT("Nothing to do here now."), PX + 16.f, Y, IHColors::PencilGrey, SmallFont, 1.f);
	AIHPlayerController* PC = Cast<AIHPlayerController>(PlayerOwner);
	for (const FIHVerbOption& V : Verbs)
	{
		FString Label = V.Label.ToString();
		if (Label.Len() > 52) Label = Label.Left(50) + TEXT("...");
		if (!V.bAvailable && !V.Reason.IsEmpty()) Label += FString::Printf(TEXT("  (%s)"), *V.Reason.ToString());
		const FLinearColor Accent = V.bPastLife ? IHColors::EchoAmber : IHColors::InkBlue;
		Button(Label, PX + 12.f, Y, PW - 24.f, 34.f, false, V.bAvailable, [PC, V]() { if (PC) PC->ChooseVerb(V); }, Accent);
		Y += 40.f;
	}
}

void AIHDebugHUD::DrawToasts()
{
	const float W = Canvas->ClipX / S, H = Canvas->ClipY / S;
	float Y = H - 120.f;
	for (int32 i = Toasts.Num() - 1; i >= 0; --i)
	{
		const FToast& T = Toasts[i];
		const float Age = Now - T.Time;
		if (Age > 9.f) continue;
		const float A = FMath::Clamp((9.f - Age) / 1.5f, 0.f, 1.f);
		const TArray<FString> Lines = Wrap(T.Text, BodyFont, 1.f, 760.f);
		const float PH = 20.f + Lines.Num() * 28.f;
		Y -= PH;
		Panel(W * 0.5f - 400.f, Y, 800.f, PH, WithA(PaperC, 0.94f * A), false);
		DrawRect(WithA(T.Color, A), (W * 0.5f - 400.f) * S, Y * S, 6.f * S, PH * S);
		float LY = Y + 10.f;
		for (const FString& L : Lines) LY += Text(L, W * 0.5f, LY, WithA(InkC, A), BodyFont, 1.f, true);
		Y -= 10.f;
	}
}

void AIHDebugHUD::DrawNotebook()
{
	const float W = Canvas->ClipX / S, H = Canvas->ClipY / S;
	const float PW = 620.f, PH = FMath::Min(760.f, H - 160.f);
	const float PX = W * 0.5f - PW * 0.5f, PY = 90.f;
	Panel(PX, PY, PW, PH, WithA(PaperC, 0.97f));
	const FIHLifeView Me = Sim->GetPlayerLife();
	Text(TEXT("Notebook"), PX + 24.f, PY + 14.f, InkC, BigFont, 1.f);
	Text(FIHStrings::Get().Text(TEXT("notebook_ink_header"), TEXT("What {first} knows"), { { TEXT("first"), FirstWord(Me.Name) } }),
		PX + 24.f, PY + 56.f, IHColors::InkBlue, SmallFont, 1.f);
	Text(FIHStrings::Get().Text(TEXT("notebook_pencil_header"), TEXT("What only you remember")),
		PX + 300.f, PY + 56.f, IHColors::PencilGrey, SmallFont, 1.f);
	const TArray<FIHNotebookEntryView> Entries = Sim->GetNotebook();
	float Y = PY + 90.f;
	// Newest first, ink then pencil.
	for (int32 Pass = 0; Pass < 2 && Y < PY + PH - 30.f; ++Pass)
	{
		for (int32 i = Entries.Num() - 1; i >= 0 && Y < PY + PH - 30.f; --i)
		{
			const FIHNotebookEntryView& E = Entries[i];
			if (E.bInk != (Pass == 0)) continue;
			const FLinearColor C = E.bInk ? IHColors::InkBlue : IHColors::PencilGrey;
			for (const FString& Line : Wrap(E.Text, SmallFont, 1.f, PW - 60.f))
			{
				Y += Text(Line, PX + 36.f, Y, C, SmallFont, 1.f);
			}
			Y += 6.f;
		}
	}
	Button(TEXT("Close"), PX + PW - 110.f, PY + 14.f, 90.f, 34.f, false, true, [this]() { bNotebook = false; }, InkC);
}

void AIHDebugHUD::DrawDying()
{
	const FIHLifeView& L = Sim->GetLastLife();
	const float W = Canvas->ClipX / S, H = Canvas->ClipY / S;
	const float A = FMath::Clamp(Sim->GetPhaseAlpha() * 2.f, 0.f, 1.f);
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.55f * A), 0.f, (H * 0.5f - 130.f) * S, Canvas->ClipX, 260.f * S);
	FIHPersonView Me;
	const bool bHaveMe = Sim->GetPerson(L.Person, Me);
	const int32 Age = FMath::FloorToInt(L.AgeYears);
	TMap<FString, FString> Args = {
		{ TEXT("name"), L.Name }, { TEXT("first"), FirstWord(L.Name) },
		{ TEXT("born"), L.BirthYearLabel }, { TEXT("died"), L.DeathYearLabel },
		{ TEXT("cause"), LowerFirst(L.CauseOfDeath) }, { TEXT("age"), FString::FromInt(Age) },
		{ TEXT("He_She"), bHaveMe && Me.Sex == EIHSex::Female ? TEXT("She") : TEXT("He") },
	};
	Text(Say(Sim, L.LifeNumber, TEXT("death_card_name"), TEXT("{name}"), Args), W * 0.5f, H * 0.5f - 100.f, WithA(PaperC, A), BigFont, 1.8f, true);
	Text(Say(Sim, L.LifeNumber, TEXT("death_card_dates"), TEXT("{born} to {died}"), Args), W * 0.5f, H * 0.5f - 20.f, WithA(PaperC, A), BodyFont, 1.3f, true);
	FString Cause = L.CauseOfDeath.IsEmpty() ? FString() : Say(Sim, L.LifeNumber, TEXT("death_card_cause"), TEXT("Died of {cause}."), Args);
	FIHPersonView Killer;
	if (bHaveMe && Me.KilledBy >= 0 && Sim->GetPerson(Me.KilledBy, Killer))
	{
		Args.Add(TEXT("other"), Killer.FullName());
		Cause = Say(Sim, L.LifeNumber, TEXT("death_card_killed"), TEXT("Killed by {other}."), Args);
	}
	Text(Cause, W * 0.5f, H * 0.5f + 30.f, WithA(IHColors::PencilGrey, A), BodyFont, 1.1f, true);
	const FString Coda = Age < 30 ? Say(Sim, L.LifeNumber, TEXT("death_card_young"), TEXT("Not long enough."), Args)
	                   : Age >= 75 ? Say(Sim, L.LifeNumber, TEXT("death_card_old"), TEXT("A whole life."), Args)
	                   : Say(Sim, L.LifeNumber, TEXT("death_card_age"), TEXT("{age} years in Marrow Falls."), Args);
	Text(Coda, W * 0.5f, H * 0.5f + 70.f, WithA(IHColors::PencilGrey, A), SmallFont, 1.1f, true);
}

void AIHDebugHUD::DrawTimeSkip()
{
	const FIHTimeSkipView& K = Sim->GetLastTimeSkip();
	const float W = Canvas->ClipX / S, H = Canvas->ClipY / S;
	const float A = Sim->GetPhaseAlpha();
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.35f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	if (K.ToYear == 0)
	{
		Text(TEXT("..."), W * 0.5f, H * 0.4f, PaperC, BigFont, 2.f, true);
		return;
	}
	if (!K.CausalRule.IsEmpty())
	{
		Text(CausalTitle(K.CausalRule), W * 0.5f, H * 0.36f, IHColors::EchoAmber, BigFont, 1.6f, true);
		Text(TEXT("No years pass. You are born the same day."), W * 0.5f, H * 0.36f + 80.f, PaperC, BodyFont, 1.2f, true); // TODO(NAR): causal_loops.json reveal.subtitle
		return;
	}
	const float YearT = FMath::SmoothStep(0.05f, 0.85f, A);
	const int32 Year = FMath::RoundToInt(FMath::Lerp(float(K.FromYear), float(K.ToYear), YearT));
	Text(FString::Printf(TEXT("%s%d"), *K.YearPrefix, Year), W * 0.5f, H * 0.18f, PaperC, BigFont, 4.f, true);
	const TCHAR* GapId = K.GapYears <= 5 ? TEXT("timeskip_card_short") : K.GapYears >= 60 ? TEXT("timeskip_card_long") : TEXT("timeskip_card");
	const int32 SkipLife = Sim->GetLastLife().LifeNumber;
	Text(Say(Sim, SkipLife, GapId, TEXT("{gap} years later."), { { TEXT("gap"), FString::FromInt(K.GapYears) } }),
		W * 0.5f, H * 0.18f + 150.f, IHColors::EchoAmber, BodyFont, 1.4f, true);
	if (K.Headlines.Num() > 0)
	{
		Text(Say(Sim, SkipLife, TEXT("timeskip_headlines_title"), TEXT("While you were gone")), W * 0.5f, H * 0.18f + 200.f, IHColors::PencilGrey, SmallFont, 1.1f, true);
	}
	// Headlines appear as the years go by.
	float Y = H * 0.18f + 236.f;
	const int32 Shown = FMath::Clamp(int32(YearT * K.Headlines.Num() + 0.5f), 0, K.Headlines.Num());
	for (int32 i = 0; i < Shown; ++i)
	{
		const FIHFactView& F = K.Headlines[i];
		Y += Text(FString::Printf(TEXT("%s%d   %s"), *K.YearPrefix, F.Year, *F.Text), W * 0.5f, Y, WithA(PaperC, 0.9f), SmallFont, 1.15f, true) + 6.f;
	}
	if (A > 0.85f)
	{
		const FString End = K.bReborn
			? Say(Sim, SkipLife, TEXT("timeskip_pan_caption"), TEXT("Marrow Falls. Still here."))
			: Say(Sim, SkipLife, TEXT("run_end_no_births"), TEXT("There is no one left to be born as."));
		Text(End, W * 0.5f, H - 160.f, IHColors::EchoAmber, BodyFont, 1.2f, true);
	}
}

void AIHDebugHUD::DrawBirthChoice()
{
	const TArray<FIHBirthChoiceView> Choices = Sim->GetBirthChoices();
	if (Choices.Num() == 0) return;
	const float W = Canvas->ClipX / S, H = Canvas->ClipY / S;
	const float CardW = 360.f, CardH = 230.f, Gap = 24.f;
	const float Total = Choices.Num() * CardW + (Choices.Num() - 1) * Gap;
	const float Top = H * 0.5f - 120.f;
	const int32 Life = Sim->GetLastLife().LifeNumber;

	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.55f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	Panel(0.f, 0.f, W, H, FLinearColor(0.f, 0.f, 0.f, 0.f)); // swallow clicks on the town behind
	Text(Say(Sim, Life, TEXT("rebirth_choice_prompt"), TEXT("The Almanac kept its word. Choose where you're born.")),
		W * 0.5f, Top - 90.f, IHColors::EchoAmber, BigFont, 1.2f, true);

	UIHSimSubsystem* SimPtr = Sim;
	for (int32 i = 0; i < Choices.Num(); ++i)
	{
		const FIHBirthChoiceView& C = Choices[i];
		const float X = W * 0.5f - Total * 0.5f + i * (CardW + Gap);
		const bool bEcho = C.bPastLifeHome || C.bYourBlood;
		Panel(X, Top, CardW, CardH, WithA(PaperC, 0.97f));
		DrawRect(bEcho ? IHColors::EchoAmber : IHColors::InkBlue, X * S, Top * S, CardW * S, 6.f * S);
		float Y = Top + 18.f;
		Y += Text(FString::Printf(TEXT("The %s family"), *C.Family), X + 20.f, Y, InkC, BodyFont, 1.25f) + 6.f;
		Y += Text(C.FatherName.IsEmpty() ? FString::Printf(TEXT("Mother %s"), *C.MotherName)
		                                 : FString::Printf(TEXT("%s and %s"), *C.MotherName, *C.FatherName),
			X + 20.f, Y, IHColors::PencilGrey, SmallFont, 1.f) + 4.f;
		if (!C.HomeName.IsEmpty()) Y += Text(C.HomeName, X + 20.f, Y, IHColors::PencilGrey, SmallFont, 1.f) + 4.f;
		if (C.bPastLifeHome) Y += Text(TEXT("You lived under this roof once."), X + 20.f, Y, IHColors::EchoAmber, SmallFont, 1.f) + 4.f;
		if (C.bYourBlood) Y += Text(TEXT("Your own blood, from another life."), X + 20.f, Y, IHColors::EchoAmber, SmallFont, 1.f) + 4.f;
		Button(Say(Sim, Life, TEXT("rebirth_choice_confirm"), TEXT("Be born here")), X + 20.f, Top + CardH - 54.f, CardW - 40.f, 38.f,
			true, true, [SimPtr, i]() { SimPtr->ChooseBirth(i); }, bEcho ? IHColors::EchoAmber : IHColors::InkBlue);
	}
	Button(TEXT("Leave it to fate"), W * 0.5f - 130.f, Top + CardH + 30.f, 260.f, 38.f, false, true,
		[SimPtr]() { SimPtr->ChooseBirth(-1); }, IHColors::PencilGrey);
}

void AIHDebugHUD::DrawReborn()
{
	const FIHLifeView L = Sim->GetPlayerLife();
	const float W = Canvas->ClipX / S, H = Canvas->ClipY / S;
	const float A = 1.f - Sim->GetPhaseAlpha();
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.4f * A), 0.f, (H * 0.5f - 90.f) * S, Canvas->ClipX, 180.f * S);
	Text(FString::Printf(TEXT("Life %d"), L.LifeNumber), W * 0.5f, H * 0.5f - 70.f, WithA(IHColors::EchoAmber, A), BodyFont, 1.3f, true);
	Text(L.Name, W * 0.5f, H * 0.5f - 30.f, WithA(PaperC, A), BigFont, 1.6f, true);
	FIHBuildingView Home;
	const FString House = Sim->GetBuilding(L.Home, Home) ? Home.Name : FString();
	const TMap<FString, FString> Args = { { TEXT("first"), FirstWord(L.Name) }, { TEXT("surname"), LastWord(L.Name) }, { TEXT("house"), House } };
	const TCHAR* Id = Home.bPastLifeHome ? TEXT("rebirth_line_same_house") : TEXT("rebirth_line");
	if (!House.IsEmpty())
	{
		Text(Say(Sim, L.LifeNumber, Id, TEXT("{first} {surname} was born on {house}."), Args), W * 0.5f, H * 0.5f + 40.f, WithA(IHColors::PencilGrey, A), BodyFont, 1.1f, true);
	}
}

void AIHDebugHUD::DrawEnded()
{
	const FIHLifeView L = Sim->GetPlayerLife();
	const float W = Canvas->ClipX / S, H = Canvas->ClipY / S;
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.6f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	const FIHTimeSkipView& K = Sim->GetLastTimeSkip();
	const bool bExtinct = K.PopulationAfter == 0;
	Text(bExtinct ? Say(Sim, L.LifeNumber, TEXT("run_end_extinction_title"), TEXT("Extinction")) : FString(TEXT("It's history.")),
		W * 0.5f, H * 0.3f, PaperC, BigFont, 2.4f, true);
	const FString Why = bExtinct ? Say(Sim, L.LifeNumber, TEXT("run_end_extinction_body"), TEXT("The town is gone."))
	                             : Say(Sim, L.LifeNumber, TEXT("run_end_no_births"), TEXT("No child was born for you to return as."));
	Text(Why, W * 0.5f, H * 0.3f + 110.f, IHColors::PencilGrey, BodyFont, 1.3f, true);
	if (L.Achievements.Num() > 0)
	{
		Text(FString::Join(L.Achievements, TEXT("   ")), W * 0.5f, H * 0.3f + 170.f, IHColors::EchoAmber, BodyFont, 1.2f, true);
	}
	UIHSimSubsystem* SimPtr = Sim;
	const FString EndCredit = Say(Sim, L.LifeNumber, TEXT("run_end_credit"), TEXT("It's History. A game by Apoth/TP."));
	Text(EndCredit.Contains(TEXT("Apoth/TP")) ? EndCredit : FString(TEXT("It's History. A game by Apoth/TP.")), W * 0.5f, H - 80.f, IHColors::PencilGrey, SmallFont, 1.f, true);
	Button(Say(Sim, L.LifeNumber, TEXT("menu_new_run"), TEXT("A new town")) + TEXT(" (Enter)"), W * 0.5f - 150.f, H * 0.3f + 250.f, 300.f, 48.f, true, true, [SimPtr]() { SimPtr->StartNewRun(0); }, IHColors::InkBlue);
}

#undef LOCTEXT_NAMESPACE
