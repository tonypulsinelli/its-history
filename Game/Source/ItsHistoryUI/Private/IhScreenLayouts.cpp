// The code-first layouts of every screen (see IhScreens.h). Each
// BuildCodeLayout runs once, only when the screen's widget tree is empty,
// and fills the same bound members a Widget Blueprint would.
//
// Design tokens (Docs/Studios/UI.md, section 8): dark panels at the screen's
// edges (rgba(29,27,24,0.88), radius 12-16), 24 px from the safe edge, the
// centre of the screen left to the town. Big Shoulders Display for titles,
// Inter for UI, IBM Plex Mono for records, Caveat only in the Notebook.
// Colours come from the active palette through EIhTone, so the colour-safe
// palettes, high contrast and the text scale restyle everything.

#include "Blueprint/WidgetTree.h"
#include "Components/SizeBox.h"
#include "Components/PanelWidget.h"
#include "IHSettings.h"
#include "IhButton.h"
#include "IhRadialMenu.h"
#include "IhScreens.h"
#include "IhUIStyle.h"
#include "IhUITheme.h"
#include "IhUIConverters.h"
#include "ItsHistoryUI/SettingsMenu.h"

#define LOCTEXT_NAMESPACE "ItsHistoryUI"

namespace IhLayoutImpl
{
	static const FAnchors TopLeft(0.f, 0.f);
	static const FAnchors TopRight(1.f, 0.f);
	static const FAnchors TopCenter(0.5f, 0.f);
	static const FAnchors BottomLeft(0.f, 1.f);
	static const FAnchors BottomRight(1.f, 1.f);
	static const FAnchors BottomCenter(0.5f, 1.f);
	static const FAnchors Center(0.5f, 0.5f);
	static constexpr float Edge = 24.f;

	static UTextBlock* Centered(UTextBlock* Text)
	{
		Text->SetJustification(ETextJustify::Center);
		return Text;
	}

	// A full-screen dark veil (menus over the town).
	static UBorder* Scrim(FIhLayoutBuilder& Build, UCanvasPanel* Root, float Alpha)
	{
		UBorder* Veil = Build.Box(EIhTone::Scrim, 0.f, FMargin(0.f), Alpha);
		// Swallows clicks so the town under a menu can't be clicked through.
		Veil->SetVisibility(ESlateVisibility::Visible);
		IhSlot::Fill(Root, Veil);
		return Veil;
	}

	// A label followed by a control, the label taking the spare width.
	static UHorizontalBox* Row(FIhLayoutBuilder& Build, const FText& Label, UWidget* Control)
	{
		UHorizontalBox* R = Build.HBox();
		IhSlot::H(R, Build.Text(Label, EIhFontRole::UI, 15.f, IhStyle::Medium, EIhTone::PanelText), FMargin(0.f), VAlign_Center, 1.f);
		IhSlot::H(R, Control, FMargin(12.f, 0.f, 0.f, 0.f));
		return R;
	}

	static UCanvasPanel* Root(FIhLayoutBuilder& Build)
	{
		UCanvasPanel* R = Build.Canvas(TEXT("Root"));
		Build.Tree.RootWidget = R;
		return R;
	}
}

// --- rows -------------------------------------------------------------------------------------

namespace IhRows
{
	FIhPersonRow MakePerson(FIhLayoutBuilder& Build, bool bCompact)
	{
		FIhPersonRow Row;
		UHorizontalBox* Line = Build.HBox();
		UTextBlock* Initial = Build.Text(FText::GetEmpty(), EIhFontRole::Title, bCompact ? 15.f : 18.f, IhStyle::Black, EIhTone::PanelText);
		UBorder* Disc = Build.Disc(EIhTone::Track, bCompact ? 30.f : 40.f, Initial);
		IhSlot::H(Line, Disc, FMargin(0.f, 0.f, 10.f, 0.f), VAlign_Center);

		UVerticalBox* Lines = Build.VBox();
		UTextBlock* Name = Build.Text(FText::GetEmpty(), EIhFontRole::UI, bCompact ? 14.f : 16.f, IhStyle::SemiBold, EIhTone::PanelText);
		UTextBlock* Detail = Build.Text(FText::GetEmpty(), EIhFontRole::Record, 11.f, IhStyle::Regular, EIhTone::Muted);
		UTextBlock* Echo = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 12.f, IhStyle::Medium, EIhTone::Echo);
		Echo->SetVisibility(ESlateVisibility::Collapsed);
		IhSlot::V(Lines, Name);
		IhSlot::V(Lines, Detail, FMargin(0.f, 1.f, 0.f, 0.f));
		if (!bCompact)
		{
			Row.Closeness = Build.Bar(EIhTone::InkOnDark, 180.f, 4.f);
			IhSlot::V(Lines, Row.Closeness.Root, FMargin(0.f, 6.f, 0.f, 0.f), HAlign_Left);
		}
		IhSlot::V(Lines, Echo, FMargin(0.f, 3.f, 0.f, 0.f));
		IhSlot::H(Line, Lines, FMargin(0.f), VAlign_Center, 1.f);

		UWidget* Root = Line;
		if (!bCompact)
		{
			UBorder* Card = Build.Box(EIhTone::PanelRaised, 12.f, FMargin(12.f, 10.f));
			Card->SetContent(Line);
			Root = Card;
		}
		Row.Root = Root;
		Row.Disc = Disc;
		Row.Initial = Initial;
		Row.Name = Name;
		Row.Detail = Detail;
		Row.Echo = Echo;
		return Row;
	}

	void FillPerson(UIhActivatableScreen& Screen, FIhPersonRow& Row, const FIhPersonVM& Person, bool bCompact)
	{
		const FString NameString = Person.Name.ToString();
		if (UTextBlock* T = Row.Initial.Get())
		{
			T->SetText(FText::FromString(NameString.IsEmpty() ? FString(TEXT("?")) : NameString.Left(1).ToUpper()));
		}
		if (UTextBlock* T = Row.Name.Get())
		{
			T->SetText(Person.Name);
		}
		if (UTextBlock* T = Row.Detail.Get())
		{
			const FText Relation = Person.bKnown ? Person.RelationText : LOCTEXT("PersonStranger", "Stranger");
			T->SetText(Relation.IsEmpty()
				? FText::Format(LOCTEXT("PersonAgeOnly", "Age {0}"), FText::AsNumber(Person.Age))
				: FText::Format(LOCTEXT("PersonDetail", "{0} · {1}"), Relation, FText::AsNumber(Person.Age)));
		}
		// Echoes are the player's alone: never shown as something the person feels.
		const bool bEcho = Person.bHasEcho;
		if (UTextBlock* T = Row.Echo.Get())
		{
			T->SetText(Person.EchoNote);
			T->SetVisibility(bEcho && !Person.EchoNote.IsEmpty() && !bCompact ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		}
		Screen.SetBoxTone(Row.Disc.Get(), EIhTone::Track, 1.f, bEcho ? EIhTone::Echo : EIhTone::Clear, bEcho ? 2.f : 0.f);
		IhSlot::SetBar(Row.Closeness, Person.Closeness);
	}

	FIhNoteRow MakeNote(FIhLayoutBuilder& Build, bool bInk)
	{
		FIhNoteRow Row;
		const EIhTone Tone = bInk ? EIhTone::InkOnPaper : EIhTone::PencilOnPaper;
		UVerticalBox* Box = Build.VBox();
		UTextBlock* Stamp = Build.Text(FText::GetEmpty(), EIhFontRole::Record, 10.f, IhStyle::Medium, Tone, 0.85f);
		Stamp->SetTextTransformPolicy(ETextTransformPolicy::ToUpper);
		UTextBlock* Text = Build.Para(FText::GetEmpty(), EIhFontRole::Handwriting, 23.f, IhStyle::Regular, Tone);
		UTextBlock* Hint = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 12.f, IhStyle::Regular, EIhTone::PencilOnPaper);
		IhSlot::V(Box, Stamp);
		IhSlot::V(Box, Text, FMargin(0.f, 1.f, 0.f, 0.f));
		IhSlot::V(Box, Hint, FMargin(0.f, 2.f, 0.f, 0.f));
		Row.Root = Box;
		Row.Stamp = Stamp;
		Row.Text = Text;
		Row.Hint = Hint;
		return Row;
	}

	FIhCardRow MakeCard(FIhLayoutBuilder& Build)
	{
		FIhCardRow Card;
		UBorder* Root = Build.Box(EIhTone::PanelRaised, 12.f, FMargin(16.f, 14.f));
		UVerticalBox* Box = Build.VBox();
		UTextBlock* Tag = Build.Label(FText::GetEmpty());
		UTextBlock* Title = Build.Text(FText::GetEmpty(), EIhFontRole::UI, 16.f, IhStyle::Bold, EIhTone::PanelText);
		UTextBlock* Body = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 13.f, IhStyle::Regular, EIhTone::Muted);
		IhSlot::V(Box, Tag);
		IhSlot::V(Box, Title, FMargin(0.f, 4.f, 0.f, 0.f));
		IhSlot::V(Box, Body, FMargin(0.f, 3.f, 0.f, 0.f));
		Root->SetContent(Box);
		Card.Root = Root;
		Card.Tag = Tag;
		Card.Title = Title;
		Card.Body = Body;
		return Card;
	}
}

// --- Title ------------------------------------------------------------------------------------

void UIhTitleScreen::BuildCodeLayout(FIhLayoutBuilder& Build)
{
	using namespace IhLayoutImpl;
	UCanvasPanel* Root = IhLayoutImpl::Root(Build);
	// The town is the backdrop: only the left side is shaded for the menu.
	UBorder* Shade = Build.Box(EIhTone::Scrim, 0.f, FMargin(0.f), 0.55f);
	IhSlot::Pin(Root, Shade, FAnchors(0.f, 0.f, 0.f, 1.f), FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D(700.f, 0.f));

	UVerticalBox* Column = Build.VBox();
	IhSlot::V(Column, Build.Text(LOCTEXT("TitleIts", "it's"), EIhFontRole::Title, 44.f, IhStyle::ExtraBold, EIhTone::Echo), FMargin(4.f, 0.f, 0.f, -18.f));
	IhSlot::V(Column, Build.Text(LOCTEXT("TitleHistory", "HISTORY"), EIhFontRole::Title, 132.f, IhStyle::Black, EIhTone::PanelText));
	// The credit sits directly under the mark, exactly as UIHSettings::CreatorCredit says.
	CreatorText = Build.Text(FText::FromString(UIHSettings::Get()->CreatorCredit), EIhFontRole::UI, 16.f, IhStyle::SemiBold, EIhTone::Muted, 1.f, TEXT("CreatorText"));
	IhSlot::V(Column, CreatorText, FMargin(4.f, 0.f, 0.f, 40.f));

	auto MenuItem = [&](const FText& Label, FName Name) -> UIhButton*
	{
		UIhButton* B = Build.Button(Label, EIhButtonLook::Menu, FText::GetEmpty(), Name);
		B->SetFixedWidth(380.f);
		IhSlot::V(Column, B, FMargin(0.f, 0.f, 0.f, 4.f), HAlign_Left);
		return B;
	};
	ContinueButton = MenuItem(LOCTEXT("TitleContinue", "Continue"), TEXT("ContinueButton"));
	NewRunButton = MenuItem(LOCTEXT("TitleNewRun", "New run"), TEXT("NewRunButton"));
	AchievementsButton = MenuItem(LOCTEXT("TitleAchievements", "Achievements"), TEXT("AchievementsButton"));
	SettingsButton = MenuItem(LOCTEXT("TitleSettings", "Settings"), TEXT("SettingsButton"));
	QuitButton = MenuItem(LOCTEXT("TitleQuit", "Quit"), TEXT("QuitButton"));
	IhSlot::Pin(Root, Column, FAnchors(0.f, 0.5f), FVector2D(0.f, 0.5f), FVector2D(96.f, 0.f));

	UTextBlock* Footer = Build.Text(LOCTEXT("TitleFooter", "Enter · Select      Esc · Back      W / S or arrows · Move focus"),
		EIhFontRole::Record, 11.f, IhStyle::Medium, EIhTone::Muted);
	IhSlot::Pin(Root, Footer, BottomLeft, FVector2D(0.f, 1.f), FVector2D(100.f, -36.f));
}

// --- New run ----------------------------------------------------------------------------------

void UIhNewRunScreen::BuildCodeLayout(FIhLayoutBuilder& Build)
{
	using namespace IhLayoutImpl;
	UCanvasPanel* Root = IhLayoutImpl::Root(Build);
	Scrim(Build, Root, 0.82f);

	UVerticalBox* Column = Build.VBox();
	IhSlot::V(Column, Centered(Build.Label(LOCTEXT("NewRunKicker", "A new run"), EIhTone::InkOnDark)), FMargin(0.f), HAlign_Center);
	IhSlot::V(Column, Centered(Build.Text(LOCTEXT("NewRunTitle", "How long is a life?"), EIhFontRole::Title, 56.f, IhStyle::Black, EIhTone::PanelText)),
		FMargin(0.f, 6.f, 0.f, 0.f), HAlign_Center);
	IhSlot::V(Column, Build.Sized(Centered(Build.Para(LOCTEXT("NewRunBody", "Every life runs from birth to old age. Choose how long one takes to play."),
		EIhFontRole::UI, 16.f, IhStyle::Regular, EIhTone::Muted)), 620.f, 0.f), FMargin(0.f, 8.f, 0.f, 28.f), HAlign_Center);

	UHorizontalBox* Cards = Build.HBox();
	auto Card = [&](const FText& Label, FName Name) -> UIhButton*
	{
		UIhButton* B = Build.Button(Label, EIhButtonLook::Card, FText::GetEmpty(), Name);
		B->SetFixedWidth(250.f);
		IhSlot::H(Cards, B, FMargin(8.f, 0.f), VAlign_Fill);
		return B;
	};
	BriskButton = Card(LOCTEXT("PresetBrisk", "Brisk"), TEXT("BriskButton"));
	StandardButton = Card(LOCTEXT("PresetStandard", "Standard"), TEXT("StandardButton"));
	UnhurriedButton = Card(LOCTEXT("PresetUnhurried", "Unhurried"), TEXT("UnhurriedButton"));
	IhSlot::V(Column, Cards, FMargin(0.f), HAlign_Center);

	LifeLengthText = Centered(Build.Text(FText::GetEmpty(), EIhFontRole::Record, 12.f, IhStyle::Medium, EIhTone::Muted, 1.f, TEXT("LifeLengthText")));
	IhSlot::V(Column, LifeLengthText, FMargin(0.f, 18.f, 0.f, 22.f), HAlign_Center);
	// UI-11: what Begin ends, after the first press while a life is under way.
	WarningText = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 15.f, IhStyle::Medium, EIhTone::Warning, 1.f, TEXT("WarningText"));
	WarningText->SetJustification(ETextJustify::Center);
	WarningText->SetVisibility(ESlateVisibility::Collapsed);
	IhSlot::V(Column, Build.Sized(WarningText, 620.f, 0.f), FMargin(0.f, 0.f, 0.f, 14.f), HAlign_Center);
	BeginButton = Build.Button(LOCTEXT("NewRunBegin", "Begin life"), EIhButtonLook::Primary, FText::GetEmpty(), TEXT("BeginButton"));
	IhSlot::V(Column, BeginButton, FMargin(0.f), HAlign_Center);
	UIhButton* Back = Build.Button(LOCTEXT("NewRunBack", "Back"), EIhButtonLook::Chip, LOCTEXT("KeyEsc", "Esc"));
	Back->OnClicked().AddWeakLambda(this, [this]() { DeactivateWidget(); });
	IhSlot::V(Column, Back, FMargin(0.f, 18.f, 0.f, 0.f), HAlign_Center);
	IhSlot::Pin(Root, Column, Center, FVector2D(0.5f, 0.5f), FVector2D::ZeroVector);
}

// --- HUD -------------------------------------------------------------------------------------

void UIhHudScreen::BuildCodeLayout(FIhLayoutBuilder& Build)
{
	using namespace IhLayoutImpl;
	UCanvasPanel* Root = IhLayoutImpl::Root(Build);

	// First, so every panel draws over them: townsfolk speech bubbles (UI-15),
	// placed over heads each frame by TickSpeechBubbles.
	for (int32 i = 0; i < 4; ++i)
	{
		UBorder* Bubble = Build.Box(EIhTone::Panel, 14.f, FMargin(14.f, 9.f), 0.92f);
		USizeBox* Width = Build.Tree.ConstructWidget<USizeBox>(USizeBox::StaticClass());
		Width->SetMaxDesiredWidth(300.f);
		UTextBlock* Words = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 14.f, IhStyle::Medium, EIhTone::PanelText);
		Width->SetContent(Words);
		Bubble->SetContent(Width);
		Bubble->SetVisibility(ESlateVisibility::Collapsed);
		FIhSpeechBubble& Entry = SpeechBubbles.AddDefaulted_GetRef();
		Entry.Box = Bubble;
		Entry.Text = Words;
		Entry.CanvasSlot = IhSlot::Pin(Root, Bubble, FAnchors(0.f, 0.f), FVector2D(0.5f, 1.f), FVector2D::ZeroVector);
	}

	// Top left: who you are.
	{
		UBorder* Panel = Build.Panel(FMargin(18.f, 14.f));
		UVerticalBox* Box = Build.VBox();
		NameText = Build.Text(FText::GetEmpty(), EIhFontRole::Title, 30.f, IhStyle::Black, EIhTone::PanelText, 1.f, TEXT("NameText"));
		AgeText = Build.Text(FText::GetEmpty(), EIhFontRole::Record, 12.f, IhStyle::Medium, EIhTone::Muted, 1.f, TEXT("AgeText"));
		ActionsText = Build.Text(FText::GetEmpty(), EIhFontRole::UI, 13.f, IhStyle::Medium, EIhTone::InkOnDark, 1.f, TEXT("ActionsText"));
		IhSlot::V(Box, NameText);
		IhSlot::V(Box, AgeText, FMargin(0.f, 2.f, 0.f, 0.f));
		IhSlot::V(Box, ActionsText, FMargin(0.f, 8.f, 0.f, 0.f));
		Panel->SetContent(Box);
		IhSlot::Pin(Root, Panel, TopLeft, FVector2D::ZeroVector, FVector2D(Edge, Edge));
	}

	// Top right: the date, time controls, then who is nearby and the echo.
	{
		UVerticalBox* Column = Build.VBox();
		UBorder* Clock = Build.Panel(FMargin(18.f, 14.f));
		UVerticalBox* Box = Build.VBox();
		DateText = Build.Text(FText::GetEmpty(), EIhFontRole::UI, 20.f, IhStyle::SemiBold, EIhTone::PanelText, 1.f, TEXT("DateText"));
		TimeText = Build.Text(FText::GetEmpty(), EIhFontRole::Record, 13.f, IhStyle::Medium, EIhTone::Muted, 1.f, TEXT("TimeText"));
		TownText = Build.Text(FText::GetEmpty(), EIhFontRole::UI, 13.f, IhStyle::Regular, EIhTone::Muted, 1.f, TEXT("TownText"));
		IhSlot::V(Box, DateText, FMargin(0.f), HAlign_Right);
		IhSlot::V(Box, TimeText, FMargin(0.f, 1.f, 0.f, 0.f), HAlign_Right);
		IhSlot::V(Box, TownText, FMargin(0.f, 1.f, 0.f, 10.f), HAlign_Right);
		UHorizontalBox* Speeds = Build.HBox();
		auto Speed = [&](const FText& Glyph, const FText& Key, FName Name) -> UIhButton*
		{
			UIhButton* B = Build.Button(Glyph, EIhButtonLook::Speed, Key, Name);
			IhSlot::H(Speeds, B, FMargin(2.f, 0.f));
			return B;
		};
		PauseButton = Speed(LOCTEXT("SpeedGlyphPause", "II"), LOCTEXT("KeySpace", "Space"), TEXT("PauseButton"));
		NormalSpeedButton = Speed(LOCTEXT("SpeedGlyph1", ">"), LOCTEXT("Key1", "1"), TEXT("NormalSpeedButton"));
		FastSpeedButton = Speed(LOCTEXT("SpeedGlyph2", ">>"), LOCTEXT("Key2", "2"), TEXT("FastSpeedButton"));
		FasterSpeedButton = Speed(LOCTEXT("SpeedGlyph3", ">>>"), LOCTEXT("Key3", "3"), TEXT("FasterSpeedButton"));
		UltraSpeedButton = Speed(LOCTEXT("SpeedGlyph4", ">>>>"), LOCTEXT("Key4", "4"), TEXT("UltraSpeedButton"));
		IhSlot::V(Box, Speeds, FMargin(0.f), HAlign_Right);
		SpeedText = Build.Text(FText::GetEmpty(), EIhFontRole::Record, 11.f, IhStyle::Medium, EIhTone::Muted, 1.f, TEXT("SpeedText"));
		SpeedText->SetTextTransformPolicy(ETextTransformPolicy::ToUpper);
		IhSlot::V(Box, SpeedText, FMargin(0.f, 4.f, 0.f, 0.f), HAlign_Right);
		Clock->SetContent(Box);
		IhSlot::V(Column, Clock, FMargin(0.f), HAlign_Right);

		// Nearby.
		UBorder* NearbyPanel = Build.Panel(FMargin(16.f, 12.f));
		UVerticalBox* NearbyBox = Build.VBox();
		UHorizontalBox* Header = Build.HBox();
		IhSlot::H(Header, Build.Label(LOCTEXT("HudNearby", "Nearby")), FMargin(0.f), VAlign_Center, 1.f);
		UTextBlock* Count = Build.Text(FText::AsNumber(0), EIhFontRole::Record, 11.f, IhStyle::Medium, EIhTone::Muted);
		IhSlot::H(Header, Count);
		IhSlot::V(NearbyBox, Header, FMargin(0.f, 0.f, 0.f, 6.f));
		UTextBlock* Empty = Build.Text(LOCTEXT("HudNearbyEmpty", "Nobody close by."), EIhFontRole::UI, 13.f, IhStyle::Regular, EIhTone::Muted);
		IhSlot::V(NearbyBox, Empty);
		for (int32 i = 0; i < 5; ++i)
		{
			FIhPersonRow Row = IhRows::MakePerson(Build, true);
			IhSlot::V(NearbyBox, Row.Root.Get(), FMargin(0.f, 4.f, 0.f, 0.f));
			Row.Root->SetVisibility(ESlateVisibility::Collapsed);
			NearbyRows.Add(Row);
		}
		NearbyPanel->SetContent(Build.Sized(NearbyBox, 270.f, 0.f));
		IhSlot::V(Column, NearbyPanel, FMargin(0.f, 10.f, 0.f, 0.f), HAlign_Right);
		NearbyCountText = Count;
		NearbyEmptyText = Empty;

		// Echo: amber, and only ever the player's feeling.
		UBorder* Echo = Build.Box(EIhTone::Panel, 14.f, FMargin(16.f, 12.f), 1.f, EIhTone::Echo, 1.5f, TEXT("EchoIndicator"));
		UVerticalBox* EchoBox = Build.VBox();
		IhSlot::V(EchoBox, Build.Label(LOCTEXT("HudEcho", "Echo"), EIhTone::Echo));
		UTextBlock* EchoNote = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 14.f, IhStyle::Medium, EIhTone::Echo);
		IhSlot::V(EchoBox, EchoNote, FMargin(0.f, 3.f, 0.f, 0.f));
		IhSlot::V(EchoBox, Build.Text(LOCTEXT("HudEchoOnlyYou", "Only you feel this."), EIhFontRole::UI, 12.f, IhStyle::Regular, EIhTone::Muted),
			FMargin(0.f, 2.f, 0.f, 0.f));
		Echo->SetContent(Build.Sized(EchoBox, 270.f, 0.f));
		Echo->SetVisibility(ESlateVisibility::Collapsed);
		IhSlot::V(Column, Echo, FMargin(0.f, 10.f, 0.f, 0.f), HAlign_Right);
		EchoIndicator = Echo;
		EchoNoteText = EchoNote;

		IhSlot::Pin(Root, Column, TopRight, FVector2D(1.f, 0.f), FVector2D(-Edge, Edge));
	}

	// Bottom left: needs. "—" until the game reports them.
	{
		UBorder* Panel = Build.Panel(FMargin(16.f, 12.f));
		UVerticalBox* Box = Build.VBox();
		UHorizontalBox* Header = Build.HBox();
		IhSlot::H(Header, Build.Label(LOCTEXT("HudNeeds", "Needs")), FMargin(0.f), VAlign_Center, 1.f);
		UTextBlock* Mood = Build.Text(FText::GetEmpty(), EIhFontRole::Record, 11.f, IhStyle::Regular, EIhTone::Muted);
		IhSlot::H(Header, Mood);
		IhSlot::V(Box, Header, FMargin(0.f, 0.f, 0.f, 6.f));
		// What the character is doing now (Gameplay): "Eating · about an hour left".
		ActivityText = Build.Text(FText::GetEmpty(), EIhFontRole::UI, 13.f, IhStyle::Medium, EIhTone::InkOnDark, 1.f, TEXT("ActivityText"));
		ActivityText->SetVisibility(ESlateVisibility::Collapsed);
		IhSlot::V(Box, ActivityText, FMargin(0.f, 0.f, 0.f, 6.f));
		for (int32 i = 0; i < 6; ++i)
		{
			FIhNeedRow Row;
			UHorizontalBox* Line = Build.HBox();
			UTextBlock* Label = Build.Text(FText::GetEmpty(), EIhFontRole::UI, 13.f, IhStyle::Medium, EIhTone::PanelText);
			IhSlot::H(Line, Build.Sized(Label, 76.f, 0.f));
			Row.Bar = Build.Bar(EIhTone::Good, 120.f, 6.f);
			IhSlot::H(Line, Row.Bar.Root, FMargin(0.f, 0.f, 10.f, 0.f));
			UTextBlock* State = Build.Text(FText::GetEmpty(), EIhFontRole::Record, 11.f, IhStyle::Medium, EIhTone::Muted);
			IhSlot::H(Line, Build.Sized(State, 64.f, 0.f));
			IhSlot::V(Box, Line, FMargin(0.f, 2.f));
			Row.Label = Label;
			Row.State = State;
			NeedRows.Add(Row);
		}
		// Pacing: "Skip to School" through a quiet stretch, "Live out the years" late in life.
		UHorizontalBox* Pace = Build.HBox();
		SkipAheadButton = Build.Button(LOCTEXT("HudSkipAhead", "Skip ahead"), EIhButtonLook::Pill, FText::GetEmpty(), TEXT("SkipAheadButton"));
		LiveOutButton = Build.Button(LOCTEXT("HudLiveOut", "Live out the years"), EIhButtonLook::Pill, FText::GetEmpty(), TEXT("LiveOutButton"));
		SkipAheadButton->SetVisibility(ESlateVisibility::Collapsed);
		LiveOutButton->SetVisibility(ESlateVisibility::Collapsed);
		IhSlot::H(Pace, SkipAheadButton);
		IhSlot::H(Pace, LiveOutButton, FMargin(6.f, 0.f, 0.f, 0.f));
		IhSlot::V(Box, Pace, FMargin(0.f, 8.f, 0.f, 0.f));
		Panel->SetContent(Box);
		IhSlot::Pin(Root, Panel, BottomLeft, FVector2D(0.f, 1.f), FVector2D(Edge, -Edge));
		NeedsMoodText = Mood;
	}

	// Top centre: toasts (omen, achievement, news / verb result), stacked.
	{
		UVerticalBox* Toasts = Build.VBox();

		UBorder* Omen = Build.Box(EIhTone::Panel, 14.f, FMargin(16.f, 12.f), 1.f, EIhTone::OmenOnDark, 1.5f);
		UHorizontalBox* OmenRow = Build.HBox();
		IhSlot::H(OmenRow, Build.Disc(EIhTone::OmenOnDark, 34.f,
			Build.Text(LOCTEXT("OmenGlyph", "?"), EIhFontRole::Title, 20.f, IhStyle::Black, EIhTone::White)), FMargin(0.f, 0.f, 12.f, 0.f), VAlign_Top);
		UVerticalBox* OmenBox = Build.VBox();
		IhSlot::V(OmenBox, Build.Label(LOCTEXT("HudOmen", "Omen"), EIhTone::OmenOnDark));
		UTextBlock* OmenTitle = Build.Text(FText::GetEmpty(), EIhFontRole::UI, 16.f, IhStyle::SemiBold, EIhTone::PanelText);
		UTextBlock* OmenBody = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 14.f, IhStyle::Regular, EIhTone::PanelText);
		UTextBlock* OmenHint = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 12.f, IhStyle::Regular, EIhTone::Muted);
		IhSlot::V(OmenBox, OmenTitle, FMargin(0.f, 2.f, 0.f, 0.f));
		IhSlot::V(OmenBox, OmenBody, FMargin(0.f, 2.f, 0.f, 0.f));
		IhSlot::V(OmenBox, OmenHint, FMargin(0.f, 4.f, 0.f, 0.f));
		IhSlot::H(OmenRow, Build.Sized(OmenBox, 360.f, 0.f));
		Omen->SetContent(OmenRow);
		Omen->SetVisibility(ESlateVisibility::Collapsed);
		IhSlot::V(Toasts, Omen, FMargin(0.f, 0.f, 0.f, 8.f), HAlign_Center);
		OmenToast = Omen;
		OmenTitleText = OmenTitle;
		OmenBodyText = OmenBody;
		OmenHintText = OmenHint;

		UBorder* Ach = Build.Box(EIhTone::Panel, 14.f, FMargin(16.f, 12.f), 1.f, EIhTone::Echo, 1.5f);
		UVerticalBox* AchBox = Build.VBox();
		IhSlot::V(AchBox, Build.Label(LOCTEXT("HudAchievement", "Achievement"), EIhTone::Echo));
		UTextBlock* AchName = Build.Text(FText::GetEmpty(), EIhFontRole::Title, 24.f, IhStyle::Black, EIhTone::PanelText);
		UTextBlock* AchBody = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 13.f, IhStyle::Regular, EIhTone::Muted);
		IhSlot::V(AchBox, AchName, FMargin(0.f, 2.f, 0.f, 0.f));
		IhSlot::V(AchBox, AchBody, FMargin(0.f, 2.f, 0.f, 0.f));
		Ach->SetContent(Build.Sized(AchBox, 380.f, 0.f));
		Ach->SetVisibility(ESlateVisibility::Collapsed);
		IhSlot::V(Toasts, Ach, FMargin(0.f, 0.f, 0.f, 8.f), HAlign_Center);
		AchievementToast = Ach;
		AchievementNameText = AchName;
		AchievementBodyText = AchBody;

		UBorder* News = Build.Panel(FMargin(16.f, 10.f));
		UVerticalBox* NewsBox = Build.VBox();
		UTextBlock* NewsLabel = Build.Label(FText::GetEmpty(), EIhTone::InkOnDark);
		UTextBlock* NewsBody = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 14.f, IhStyle::Regular, EIhTone::PanelText);
		IhSlot::V(NewsBox, NewsLabel);
		IhSlot::V(NewsBox, NewsBody, FMargin(0.f, 2.f, 0.f, 0.f));
		News->SetContent(Build.Sized(NewsBox, 380.f, 0.f));
		News->SetVisibility(ESlateVisibility::Collapsed);
		IhSlot::V(Toasts, News, FMargin(0.f), HAlign_Center);
		NewsToast = News;
		NewsLabelText = NewsLabel;
		NewsBodyText = NewsBody;

		IhSlot::Pin(Root, Toasts, TopCenter, FVector2D(0.5f, 0.f), FVector2D(0.f, Edge));
	}

	// Bottom centre: the one context prompt ("Click  Talk to Rosa Diaz").
	{
		UBorder* Prompt = Build.Box(EIhTone::Panel, -1.f, FMargin(10.f, 8.f, 18.f, 8.f));
		UHorizontalBox* Row = Build.HBox();
		UTextBlock* Key = Build.Text(FText::GetEmpty(), EIhFontRole::Record, 11.f, IhStyle::SemiBold, EIhTone::PaperText);
		UBorder* Cap = Build.Box(EIhTone::Paper, 6.f, FMargin(7.f, 3.f));
		Cap->SetContent(Key);
		IhSlot::H(Row, Cap, FMargin(0.f, 0.f, 10.f, 0.f));
		UTextBlock* Verb = Build.Text(FText::GetEmpty(), EIhFontRole::UI, 15.f, IhStyle::Regular, EIhTone::Muted);
		UTextBlock* Target = Build.Text(FText::GetEmpty(), EIhFontRole::UI, 15.f, IhStyle::Bold, EIhTone::PanelText);
		IhSlot::H(Row, Verb, FMargin(0.f, 0.f, 5.f, 0.f));
		IhSlot::H(Row, Target);
		Prompt->SetContent(Row);
		Prompt->SetVisibility(ESlateVisibility::Collapsed);
		IhSlot::Pin(Root, Prompt, BottomCenter, FVector2D(0.5f, 1.f), FVector2D(0.f, -Edge));
		PromptRoot = Prompt;
		PromptKeyText = Key;
		PromptVerbText = Verb;
		PromptTargetText = Target;
	}

	// Bottom right: the keys that open the Notebook and People (clickable too).
	{
		UBorder* Legend = Build.Panel(FMargin(8.f, 6.f), 12.f);
		UHorizontalBox* Row = Build.HBox();
		NotebookButton = Build.Button(LOCTEXT("HudNotebook", "Notebook"), EIhButtonLook::Chip, LOCTEXT("KeyN", "N"), TEXT("NotebookButton"));
		LifeOverviewButton = Build.Button(LOCTEXT("HudPeople", "People"), EIhButtonLook::Chip, LOCTEXT("KeyTab", "Tab"), TEXT("LifeOverviewButton"));
		IhSlot::H(Row, NotebookButton);
		IhSlot::H(Row, LifeOverviewButton, FMargin(4.f, 0.f, 0.f, 0.f));
		DayButton = Build.Button(LOCTEXT("HudDay", "Your day"), EIhButtonLook::Chip, LOCTEXT("KeyY", "Y"), TEXT("DayButton"));
		IhSlot::H(Row, DayButton, FMargin(4.f, 0.f, 0.f, 0.f));
		Legend->SetContent(Row);
		IhSlot::Pin(Root, Legend, BottomRight, FVector2D(1.f, 1.f), FVector2D(-Edge, -Edge));
	}
}

// --- Wheel ------------------------------------------------------------------------------------

void UIhWheelScreen::BuildCodeLayout(FIhLayoutBuilder& Build)
{
	using namespace IhLayoutImpl;
	UCanvasPanel* Root = IhLayoutImpl::Root(Build);
	// A light veil: the person stays visible behind the wheel.
	UBorder* Veil = Build.Box(EIhTone::Scrim, 0.f, FMargin(0.f), 0.3f);
	IhSlot::Fill(Root, Veil);

	constexpr float Diameter = 480.f;
	UOverlay* Wheel = Build.Overlay();
	RadialMenu = Build.New<UIhRadialMenu>(TEXT("RadialMenu"));
	RadialMenu->Diameter = Diameter;
	RadialMenu->LabelFont = IhStyle::Font(this, EIhFontRole::UI, 15.f, IhStyle::SemiBold);
	IhSlot::O(Wheel, Build.Sized(RadialMenu, Diameter, Diameter), HAlign_Center, VAlign_Center);
	// The hub: who this is.
	UVerticalBox* Hub = Build.VBox();
	TargetNameText = Centered(Build.Text(FText::GetEmpty(), EIhFontRole::Title, 26.f, IhStyle::Black, EIhTone::PanelText, 1.f, TEXT("TargetNameText")));
	RelationText = Centered(Build.Text(FText::GetEmpty(), EIhFontRole::Record, 11.f, IhStyle::Medium, EIhTone::Muted, 1.f, TEXT("RelationText")));
	EchoText = Centered(Build.Para(FText::GetEmpty(), EIhFontRole::UI, 12.f, IhStyle::Medium, EIhTone::Echo, 1.f, TEXT("EchoText")));
	IhSlot::V(Hub, TargetNameText, FMargin(0.f), HAlign_Center);
	IhSlot::V(Hub, RelationText, FMargin(0.f, 2.f, 0.f, 0.f), HAlign_Center);
	IhSlot::V(Hub, Build.Sized(EchoText, 170.f, 0.f), FMargin(0.f, 6.f, 0.f, 0.f), HAlign_Center);
	IhSlot::O(Wheel, Hub, HAlign_Center, VAlign_Center);
	IhSlot::Pin(Root, Wheel, Center, FVector2D(0.5f, 0.5f), FVector2D::ZeroVector);

	ModeText = Build.Label(FText::GetEmpty(), EIhTone::InkOnDark, TEXT("ModeText"));
	ModeText->SetVisibility(ESlateVisibility::Collapsed);
	IhSlot::Pin(Root, ModeText, Center, FVector2D(0.5f, 1.f), FVector2D(0.f, -Diameter * 0.5f - 12.f));

	UVerticalBox* Info = Build.VBox();
	UBorder* ReasonPanel = Build.Panel(FMargin(16.f, 10.f));
	ReasonText = Centered(Build.Para(FText::GetEmpty(), EIhFontRole::UI, 15.f, IhStyle::Regular, EIhTone::PanelText, 1.f, TEXT("ReasonText")));
	ActionsText = Centered(Build.Text(FText::GetEmpty(), EIhFontRole::Record, 11.f, IhStyle::Medium, EIhTone::Muted, 1.f, TEXT("ActionsText")));
	UVerticalBox* ReasonBox = Build.VBox();
	IhSlot::V(ReasonBox, ReasonText, FMargin(0.f), HAlign_Center);
	IhSlot::V(ReasonBox, ActionsText, FMargin(0.f, 4.f, 0.f, 0.f), HAlign_Center);
	ReasonPanel->SetContent(Build.Sized(ReasonBox, 460.f, 0.f));
	IhSlot::V(Info, ReasonPanel, FMargin(0.f), HAlign_Center);
	UHorizontalBox* Legend = Build.HBox();
	IhSlot::H(Legend, Build.Button(LOCTEXT("WheelChoose", "Choose"), EIhButtonLook::Chip, LOCTEXT("KeyClick", "Click")));
	UIhButton* Back = Build.Button(LOCTEXT("WheelBack", "Back"), EIhButtonLook::Chip, LOCTEXT("KeyEscRmb", "Esc / RMB"));
	Back->OnClicked().AddWeakLambda(this, [this]() { Cancel(); });
	IhSlot::H(Legend, Back, FMargin(8.f, 0.f, 0.f, 0.f));
	IhSlot::V(Info, Legend, FMargin(0.f, 8.f, 0.f, 0.f), HAlign_Center);
	IhSlot::Pin(Root, Info, Center, FVector2D(0.5f, 0.f), FVector2D(0.f, Diameter * 0.5f + 12.f));
}

// --- People -----------------------------------------------------------------------------------

void UIhPeopleScreen::BuildCodeLayout(FIhLayoutBuilder& Build)
{
	using namespace IhLayoutImpl;
	UCanvasPanel* Root = IhLayoutImpl::Root(Build);
	UBorder* Panel = Build.Panel(FMargin(22.f, 18.f), 16.f);
	Panel->SetVisibility(ESlateVisibility::Visible); // the list scrolls; clicks stay in it
	UVerticalBox* Box = Build.VBox();
	UHorizontalBox* Header = Build.HBox();
	IhSlot::H(Header, Build.Text(LOCTEXT("PeopleTitle", "People"), EIhFontRole::Title, 38.f, IhStyle::Black, EIhTone::PanelText), FMargin(0.f), VAlign_Bottom, 1.f);
	CountText = Build.Text(FText::AsNumber(0), EIhFontRole::Record, 14.f, IhStyle::Medium, EIhTone::Muted, 1.f, TEXT("CountText"));
	IhSlot::H(Header, CountText, FMargin(0.f, 0.f, 0.f, 6.f), VAlign_Bottom);
	IhSlot::V(Box, Header);
	IhSlot::V(Box, Build.Text(LOCTEXT("PeopleSub", "Everyone you know in this life."), EIhFontRole::UI, 13.f, IhStyle::Regular, EIhTone::Muted),
		FMargin(0.f, 0.f, 0.f, 12.f));
	UScrollBox* Scroll = Build.Scroll();
	PeopleList = Build.VBox(TEXT("PeopleList"));
	Scroll->AddChild(PeopleList);
	UTextBlock* Empty = Build.Para(LOCTEXT("PeopleEmpty", "You don't know anyone yet. Talk to someone."), EIhFontRole::UI, 14.f, IhStyle::Regular, EIhTone::Muted);
	Empty->SetVisibility(ESlateVisibility::Collapsed);
	IhSlot::V(Box, Empty);
	IhSlot::V(Box, Scroll, FMargin(0.f), HAlign_Fill, 1.f);
	UIhButton* Close = Build.Button(LOCTEXT("PeopleClose", "Close"), EIhButtonLook::Chip, LOCTEXT("KeyTab", "Tab"));
	Close->OnClicked().AddWeakLambda(this, [this]() { DeactivateWidget(); });
	IhSlot::V(Box, Close, FMargin(0.f, 10.f, 0.f, 0.f), HAlign_Right);
	Panel->SetContent(Box);
	// Right edge, full height: the town stays visible to the left.
	IhSlot::Pin(Root, Panel, FAnchors(1.f, 0.f, 1.f, 1.f), FVector2D(1.f, 0.f), FVector2D(-Edge, Edge), FVector2D(420.f, Edge));
	EmptyText = Empty;
}

// --- Notebook ---------------------------------------------------------------------------------

void UIhNotebookScreen::BuildCodeLayout(FIhLayoutBuilder& Build)
{
	using namespace IhLayoutImpl;
	UCanvasPanel* Root = IhLayoutImpl::Root(Build);
	Scrim(Build, Root, 0.45f);

	UBorder* Paper = Build.Box(EIhTone::Paper, 16.f, FMargin(32.f, 24.f));
	Paper->SetVisibility(ESlateVisibility::Visible);
	UVerticalBox* Box = Build.VBox();

	UHorizontalBox* Header = Build.HBox();
	IhSlot::H(Header, Build.Text(LOCTEXT("NotebookTitle", "Notebook"), EIhFontRole::Handwriting, 46.f, IhStyle::Bold, EIhTone::PaperText), FMargin(0.f), VAlign_Center, 1.f);
	InkTabButton = Build.Button(LOCTEXT("NotebookTopics", "Topics"), EIhButtonLook::Tab, FText::GetEmpty(), TEXT("InkTabButton"));
	OmensTabButton = Build.Button(LOCTEXT("NotebookOmens", "Omens"), EIhButtonLook::Tab, FText::GetEmpty(), TEXT("OmensTabButton"));
	IhSlot::H(Header, InkTabButton, FMargin(0.f, 0.f, 6.f, 0.f));
	IhSlot::H(Header, OmensTabButton, FMargin(0.f, 0.f, 6.f, 0.f));
	FindsTabButton = Build.Button(LOCTEXT("NotebookFinds", "Finds"), EIhButtonLook::Tab, FText::GetEmpty(), TEXT("FindsTabButton"));
	IhSlot::H(Header, FindsTabButton, FMargin(0.f, 0.f, 14.f, 0.f));
	UIhButton* Close = Build.Button(LOCTEXT("NotebookClose", "Close"), EIhButtonLook::Pill, LOCTEXT("KeyNEsc", "N / Esc"));
	Close->OnClicked().AddWeakLambda(this, [this]() { DeactivateWidget(); });
	IhSlot::H(Header, Close);
	IhSlot::V(Box, Header, FMargin(0.f, 0.f, 0.f, 10.f));
	IhSlot::V(Box, Build.Rule(0.f, 1.f, EIhTone::PencilOnPaper), FMargin(0.f, 0.f, 0.f, 14.f));

	UOverlay* Pages = Build.Overlay();

	// Topics: what you know in ink, what you remember in pencil.
	UHorizontalBox* Topics = Build.HBox(TEXT("TopicsPage"));
	auto Column = [&](const FText& Title, const FText& Sub, EIhTone Tone, TObjectPtr<UTextBlock>& Count, TObjectPtr<UVerticalBox>& List, FName ListName) -> UVerticalBox*
	{
		UVerticalBox* Col = Build.VBox();
		UHorizontalBox* Head = Build.HBox();
		IhSlot::H(Head, Build.Label(Title, Tone), FMargin(0.f), VAlign_Center, 1.f);
		Count = Build.Text(FText::AsNumber(0), EIhFontRole::Record, 11.f, IhStyle::Medium, Tone);
		IhSlot::H(Head, Count);
		IhSlot::V(Col, Head);
		IhSlot::V(Col, Build.Para(Sub, EIhFontRole::UI, 12.f, IhStyle::Regular, EIhTone::PencilOnPaper), FMargin(0.f, 2.f, 0.f, 12.f));
		UScrollBox* Scroll = Build.Scroll();
		List = Build.VBox(ListName);
		Scroll->AddChild(List);
		IhSlot::V(Col, Scroll, FMargin(0.f), HAlign_Fill, 1.f);
		return Col;
	};
	IhSlot::H(Topics, Column(LOCTEXT("NotebookInk", "In ink · this life"), LOCTEXT("NotebookInkSub", "Things you know. You can talk about them."),
		EIhTone::InkOnPaper, InkCountText, InkList, TEXT("InkList")), FMargin(0.f, 0.f, 18.f, 0.f), VAlign_Fill, 1.f);
	IhSlot::H(Topics, Build.Box(EIhTone::PencilOnPaper, 0.f, FMargin(0.5f, 0.f), 0.35f), FMargin(0.f), VAlign_Fill);
	IhSlot::H(Topics, Column(LOCTEXT("NotebookPencil", "In pencil · another life"), LOCTEXT("NotebookPencilSub", "Remembered from before. Saying it aloud may seem uncanny."),
		EIhTone::PencilOnPaper, PencilCountText, PencilList, TEXT("PencilList")), FMargin(18.f, 0.f, 0.f, 0.f), VAlign_Fill, 1.f);
	TopicsPage = Topics;
	IhSlot::O(Pages, Topics);

	// Omens: the signs, and what meeting them all unlocks.
	UVerticalBox* Omens = Build.VBox(TEXT("OmensPage"));
	BirthChoiceText = Build.Para(FText::GetEmpty(), EIhFontRole::Handwriting, 26.f, IhStyle::Bold, EIhTone::OmenOnPaper, 1.f, TEXT("BirthChoiceText"));
	IhSlot::V(Omens, BirthChoiceText, FMargin(0.f, 0.f, 0.f, 12.f));
	UScrollBox* OmenScroll = Build.Scroll();
	OmenList = Build.VBox(TEXT("OmenList"));
	OmenScroll->AddChild(OmenList);
	IhSlot::V(Omens, OmenScroll, FMargin(0.f), HAlign_Fill, 1.f);
	Omens->SetVisibility(ESlateVisibility::Collapsed);
	OmensPage = Omens;
	IhSlot::O(Pages, Omens);

	// Finds (UI-26): papers this life has read, in their own words; then the homes
	// a past self lived in that this life has felt (pencil: only you feel it).
	UVerticalBox* FindsBox = Build.VBox(TEXT("FindsPage"));
	IhSlot::V(FindsBox, Build.Para(LOCTEXT("NotebookFindsSub", "Papers you have read in this life. The amber ones feel like yours."),
		EIhFontRole::UI, 12.f, IhStyle::Regular, EIhTone::PencilOnPaper), FMargin(0.f, 0.f, 0.f, 10.f));
	UScrollBox* FindsScroll = Build.Scroll();
	UVerticalBox* FindsColumn = Build.VBox();
	FindsEmptyText = Build.Para(FText::GetEmpty(), EIhFontRole::Handwriting, 22.f, IhStyle::Regular, EIhTone::PencilOnPaper, 1.f, TEXT("FindsEmptyText"));
	IhSlot::V(FindsColumn, FindsEmptyText, FMargin(0.f, 0.f, 0.f, 12.f));
	FindsList = Build.VBox(TEXT("FindsList"));
	IhSlot::V(FindsColumn, FindsList);
	FindsHomesHeaderText = Build.Label(FText::GetEmpty(), EIhTone::Echo, TEXT("FindsHomesHeaderText"));
	FindsHomesHeaderText->SetVisibility(ESlateVisibility::Collapsed);
	IhSlot::V(FindsColumn, FindsHomesHeaderText, FMargin(0.f, 8.f, 0.f, 8.f));
	FoundHomesList = Build.VBox(TEXT("FoundHomesList"));
	IhSlot::V(FindsColumn, FoundHomesList);
	FindsScroll->AddChild(FindsColumn);
	IhSlot::V(FindsBox, FindsScroll, FMargin(0.f), HAlign_Fill, 1.f);
	FindsBox->SetVisibility(ESlateVisibility::Collapsed);
	FindsPage = FindsBox;
	IhSlot::O(Pages, FindsBox);

	IhSlot::V(Box, Pages, FMargin(0.f), HAlign_Fill, 1.f);
	Paper->SetContent(Box);
	IhSlot::Pin(Root, Build.Sized(Paper, 1000.f, 660.f), Center, FVector2D(0.5f, 0.5f), FVector2D::ZeroVector);
}

// --- Death ------------------------------------------------------------------------------------

void UIhDeathScreen::BuildCodeLayout(FIhLayoutBuilder& Build)
{
	using namespace IhLayoutImpl;
	UCanvasPanel* Root = IhLayoutImpl::Root(Build);
	Scrim(Build, Root, 0.92f);

	UVerticalBox* Column = Build.VBox();
	auto Add = [&](UWidget* W, float Top) { IhSlot::V(Column, W, FMargin(0.f, Top, 0.f, 0.f), HAlign_Center); };
	Add(Centered(Build.Label(LOCTEXT("DeathKicker", "In memory"))), 0.f);
	NameText = Centered(Build.Text(FText::GetEmpty(), EIhFontRole::Title, 76.f, IhStyle::Black, EIhTone::PanelText, 1.f, TEXT("NameText")));
	Add(NameText, 4.f);
	YearsText = Centered(Build.Text(FText::GetEmpty(), EIhFontRole::Record, 16.f, IhStyle::Medium, EIhTone::Muted, 1.f, TEXT("YearsText")));
	Add(YearsText, 2.f);
	CauseText = Centered(Build.Para(FText::GetEmpty(), EIhFontRole::UI, 19.f, IhStyle::Medium, EIhTone::PanelText, 1.f, TEXT("CauseText")));
	Add(Build.Sized(CauseText, 640.f, 0.f), 22.f);
	// After a suicide: the care note, plainly, no motion.
	CareText = Centered(Build.Para(FText::GetEmpty(), EIhFontRole::UI, 16.f, IhStyle::Regular, EIhTone::PanelText, 1.f, TEXT("CareText")));
	CareText->SetVisibility(ESlateVisibility::Collapsed);
	Add(Build.Sized(CareText, 640.f, 0.f), 10.f);
	EpitaphText = Centered(Build.Para(FText::GetEmpty(), EIhFontRole::UI, 17.f, IhStyle::Regular, EIhTone::Echo, 1.f, TEXT("EpitaphText")));
	Add(Build.Sized(EpitaphText, 640.f, 0.f), 14.f);
	Add(Build.Rule(140.f, 1.f, EIhTone::Track), 22.f);
	UBorder* LedgerBox = Build.Box(EIhTone::PanelRaised, 12.f, FMargin(22.f, 16.f));
	LedgerText = Build.Text(FText::GetEmpty(), EIhFontRole::Record, 14.f, IhStyle::Regular, EIhTone::PanelText, 1.f, TEXT("LedgerText"));
	LedgerBox->SetContent(LedgerText);
	Add(LedgerBox, 22.f);
	RunEndTitleText = Centered(Build.Text(FText::GetEmpty(), EIhFontRole::Title, 32.f, IhStyle::Black, EIhTone::Echo, 1.f, TEXT("RunEndTitleText")));
	RunEndTitleText->SetVisibility(ESlateVisibility::Collapsed);
	Add(RunEndTitleText, 22.f);
	RunEndText = Centered(Build.Para(FText::GetEmpty(), EIhFontRole::UI, 16.f, IhStyle::Regular, EIhTone::Muted, 1.f, TEXT("RunEndText")));
	Add(Build.Sized(RunEndText, 640.f, 0.f), 6.f);
	ContinueButton = Build.Button(LOCTEXT("DeathLetGo", "Let go"), EIhButtonLook::Primary, FText::GetEmpty(), TEXT("ContinueButton"));
	Add(ContinueButton, 28.f);
	IhSlot::Pin(Root, Column, Center, FVector2D(0.5f, 0.5f), FVector2D::ZeroVector);
}

// --- Time-skip --------------------------------------------------------------------------------

void UIhTimeSkipScreen::BuildCodeLayout(FIhLayoutBuilder& Build)
{
	using namespace IhLayoutImpl;
	UCanvasPanel* Root = IhLayoutImpl::Root(Build);
	CardVeil = Scrim(Build, Root, 0.94f);

	UVerticalBox* Column = Build.VBox();
	CardPanel = Column;
	auto Add = [&](UWidget* W, float Top) { IhSlot::V(Column, W, FMargin(0.f, Top, 0.f, 0.f), HAlign_Center); };
	Add(Centered(Build.Label(LOCTEXT("SkipKicker", "The years between"))), 0.f);
	GapTitleText = Centered(Build.Para(FText::GetEmpty(), EIhFontRole::Title, 60.f, IhStyle::Black, EIhTone::PanelText, 1.f, TEXT("GapTitleText")));
	Add(Build.Sized(GapTitleText, 760.f, 0.f), 4.f);
	YearsText = Centered(Build.Text(FText::GetEmpty(), EIhFontRole::Record, 18.f, IhStyle::Medium, EIhTone::Echo, 1.f, TEXT("YearsText")));
	Add(YearsText, 4.f);
	Progress = Build.Bar(EIhTone::InkOnDark, 520.f, 6.f);
	IhSlot::SetBar(Progress, 0.f);
	Add(Progress.Root, 20.f);
	PopulationText = Centered(Build.Text(FText::GetEmpty(), EIhFontRole::UI, 15.f, IhStyle::Regular, EIhTone::Muted, 1.f, TEXT("PopulationText")));
	Add(PopulationText, 12.f);
	UBorder* Changes = Build.Panel(FMargin(22.f, 16.f));
	ChangesText = Build.Para(FText::GetEmpty(), EIhFontRole::Record, 13.f, IhStyle::Regular, EIhTone::PanelText, 1.f, TEXT("ChangesText"));
	Changes->SetContent(Build.Sized(ChangesText, 640.f, 0.f));
	Add(Changes, 22.f);
	ChangesPanel = Changes;

	// The birth choice, when every omen came to pass.
	UVerticalBox* Choice = Build.VBox(TEXT("BirthChoicePanel"));
	IhSlot::V(Choice, Centered(Build.Label(LOCTEXT("SkipChoiceKicker", "Every sign came to pass · choose a birth"), EIhTone::OmenOnDark)), FMargin(0.f), HAlign_Center);
	IhSlot::V(Choice, Centered(Build.Text(LOCTEXT("SkipChoiceBody", "This once, who you are born to is up to you."), EIhFontRole::UI, 15.f, IhStyle::Regular, EIhTone::Muted)),
		FMargin(0.f, 4.f, 0.f, 14.f), HAlign_Center);
	UHorizontalBox* Cards = Build.HBox(TEXT("BirthChoiceList"));
	IhSlot::V(Choice, Cards, FMargin(0.f), HAlign_Center);
	UIhButton* Fate = Build.Button(LOCTEXT("SkipFate", "Leave it to fate"), EIhButtonLook::Pill, FText::GetEmpty(), TEXT("FateButton"));
	IhSlot::V(Choice, Fate, FMargin(0.f, 14.f, 0.f, 0.f), HAlign_Center);
	Choice->SetVisibility(ESlateVisibility::Collapsed);
	Add(Choice, 24.f);
	BirthChoicePanel = Choice;
	BirthChoiceList = Cards;
	FateButton = Fate;

	ContinueButton = Build.Button(LOCTEXT("SkipContinue", "Continue"), EIhButtonLook::Pill, LOCTEXT("KeyEnter", "Enter"), TEXT("ContinueButton"));
	Add(ContinueButton, 24.f);
	IhSlot::Pin(Root, Column, Center, FVector2D(0.5f, 0.5f), FVector2D::ZeroVector);

	// Over the cinematic (UI-10): no veil, just a few words on the picture.
	UCanvasPanel* Cine = Build.Canvas(TEXT("CinePanel"));
	IhSlot::Fill(Root, Cine);
	CinePanel = Cine;
	// The counter, bottom centre, on a soft dark plate so it reads over snow and sky.
	UBorder* CounterPlate = Build.Box(EIhTone::Panel, 14.f, FMargin(26.f, 10.f, 26.f, 12.f), 0.72f);
	UVerticalBox* CounterBox = Build.VBox();
	CineCounterText = Centered(Build.Text(FText::GetEmpty(), EIhFontRole::Title, 56.f, IhStyle::Black, EIhTone::PanelText, 1.f, TEXT("CineCounterText")));
	IhSlot::V(CounterBox, CineCounterText, FMargin(0.f), HAlign_Center);
	CinePopulationText = Centered(Build.Text(FText::GetEmpty(), EIhFontRole::Record, 15.f, IhStyle::Medium, EIhTone::Muted, 1.f, TEXT("CinePopulationText")));
	IhSlot::V(CounterBox, CinePopulationText, FMargin(0.f, 2.f, 0.f, 0.f), HAlign_Center);
	CounterPlate->SetContent(CounterBox);
	CounterPlate->SetVisibility(ESlateVisibility::Collapsed);
	CineCounterPlate = CounterPlate;
	IhSlot::Pin(Cine, CounterPlate, BottomCenter, FVector2D(0.5f, 1.f), FVector2D(0.f, -64.f));
	// One headline card at a time, lower left, like a clipping held up to the camera.
	UBorder* ClipBorder = Build.Box(EIhTone::Paper, 10.f, FMargin(22.f, 14.f, 22.f, 16.f), 0.96f);
	UVerticalBox* ClipBox = Build.VBox();
	CineHeadlineYearText = Build.Text(FText::GetEmpty(), EIhFontRole::Record, 13.f, IhStyle::Medium, EIhTone::PencilOnPaper, 1.f, TEXT("CineHeadlineYearText"));
	IhSlot::V(ClipBox, CineHeadlineYearText);
	CineHeadlineText = Build.Para(FText::GetEmpty(), EIhFontRole::Record, 19.f, IhStyle::SemiBold, EIhTone::PaperText, 1.f, TEXT("CineHeadlineText"));
	IhSlot::V(ClipBox, Build.Sized(CineHeadlineText, 460.f, 0.f), FMargin(0.f, 4.f, 0.f, 0.f));
	ClipBorder->SetContent(ClipBox);
	ClipBorder->SetVisibility(ESlateVisibility::Collapsed);
	IhSlot::Pin(Cine, ClipBorder, BottomLeft, FVector2D(0.f, 1.f), FVector2D(72.f, -72.f));
	CineHeadlineCard = ClipBorder;
	// "34 years later", centred over the town.
	UBorder* TitlePlate = Build.Box(EIhTone::Panel, 18.f, FMargin(36.f, 14.f, 36.f, 18.f), 0.55f);
	CineTitleText = Centered(Build.Para(FText::GetEmpty(), EIhFontRole::Title, 84.f, IhStyle::Black, EIhTone::PanelText, 1.f, TEXT("CineTitleText")));
	TitlePlate->SetContent(Build.Sized(CineTitleText, 1000.f, 0.f));
	TitlePlate->SetVisibility(ESlateVisibility::Collapsed);
	IhSlot::Pin(Cine, TitlePlate, Center, FVector2D(0.5f, 0.5f), FVector2D(0.f, -40.f));
	CineTitlePlate = TitlePlate;
	// Skip, bottom right (Enter or Esc too).
	UIhButton* Skip = Build.Button(LOCTEXT("SkipAhead", "Skip"), EIhButtonLook::Pill, LOCTEXT("KeyEnter", "Enter"), TEXT("SkipButton"));
	Skip->SetFixedWidth(160.f);
	IhSlot::Pin(Cine, Skip, BottomRight, FVector2D(1.f, 1.f), FVector2D(-48.f, -48.f));
	SkipButton = Skip;
	Cine->SetVisibility(ESlateVisibility::Collapsed);
}

// --- Rebirth ----------------------------------------------------------------------------------

void UIhRebirthScreen::BuildCodeLayout(FIhLayoutBuilder& Build)
{
	using namespace IhLayoutImpl;
	UCanvasPanel* Root = IhLayoutImpl::Root(Build);
	Scrim(Build, Root, 0.8f);

	UVerticalBox* Column = Build.VBox();
	UBorder* Certificate = Build.Box(EIhTone::Paper, 16.f, FMargin(40.f, 32.f));
	UVerticalBox* Box = Build.VBox();
	auto Add = [&](UWidget* W, float Top) { IhSlot::V(Box, W, FMargin(0.f, Top, 0.f, 0.f), HAlign_Center); };
	Add(Centered(Build.Label(LOCTEXT("RebirthKicker", "Certificate of birth"), EIhTone::PencilOnPaper)), 0.f);
	LifeText = Centered(Build.Text(FText::GetEmpty(), EIhFontRole::Record, 12.f, IhStyle::Medium, EIhTone::InkOnPaper, 1.f, TEXT("LifeText")));
	Add(LifeText, 4.f);
	NameText = Centered(Build.Para(FText::GetEmpty(), EIhFontRole::Title, 60.f, IhStyle::Black, EIhTone::PaperText, 1.f, TEXT("NameText")));
	Add(NameText, 6.f);
	BirthText = Centered(Build.Text(FText::GetEmpty(), EIhFontRole::UI, 17.f, IhStyle::SemiBold, EIhTone::PaperText, 1.f, TEXT("BirthText")));
	Add(BirthText, 2.f);
	Add(Build.Rule(160.f, 1.f, EIhTone::PencilOnPaper), 18.f);
	ParentsText = Centered(Build.Para(FText::GetEmpty(), EIhFontRole::UI, 16.f, IhStyle::Regular, EIhTone::PaperText, 1.f, TEXT("ParentsText")));
	Add(ParentsText, 18.f);
	HouseText = Centered(Build.Text(FText::GetEmpty(), EIhFontRole::UI, 15.f, IhStyle::Regular, EIhTone::PencilOnPaper, 1.f, TEXT("HouseText")));
	Add(HouseText, 4.f);
	GapTitleText = Centered(Build.Para(FText::GetEmpty(), EIhFontRole::Record, 12.f, IhStyle::Medium, EIhTone::PencilOnPaper, 1.f, TEXT("GapTitleText")));
	Add(GapTitleText, 18.f);
	CausalText = Centered(Build.Para(FText::GetEmpty(), EIhFontRole::UI, 15.f, IhStyle::SemiBold, EIhTone::Echo, 1.f, TEXT("CausalText")));
	CausalText->SetVisibility(ESlateVisibility::Collapsed);
	Add(CausalText, 8.f);
	Certificate->SetContent(Build.Sized(Box, 560.f, 0.f));
	IhSlot::V(Column, Certificate, FMargin(0.f), HAlign_Center);
	ContinueButton = Build.Button(LOCTEXT("RebirthBeBorn", "Be born"), EIhButtonLook::Primary, FText::GetEmpty(), TEXT("ContinueButton"));
	IhSlot::V(Column, ContinueButton, FMargin(0.f, 24.f, 0.f, 0.f), HAlign_Center);
	IhSlot::Pin(Root, Column, Center, FVector2D(0.5f, 0.5f), FVector2D::ZeroVector);
}

// --- Achievements -----------------------------------------------------------------------------

void UIhAchievementsScreen::BuildCodeLayout(FIhLayoutBuilder& Build)
{
	using namespace IhLayoutImpl;
	UCanvasPanel* Root = IhLayoutImpl::Root(Build);
	Scrim(Build, Root, 0.75f);

	UBorder* Panel = Build.Panel(FMargin(28.f, 24.f), 16.f);
	UVerticalBox* Box = Build.VBox();
	UHorizontalBox* Header = Build.HBox();
	IhSlot::H(Header, Build.Text(LOCTEXT("AchTitle", "Achievements"), EIhFontRole::Title, 46.f, IhStyle::Black, EIhTone::PanelText), FMargin(0.f), VAlign_Bottom, 1.f);
	CountText = Build.Text(FText::GetEmpty(), EIhFontRole::Record, 16.f, IhStyle::Medium, EIhTone::Echo, 1.f, TEXT("CountText"));
	IhSlot::H(Header, CountText, FMargin(0.f, 0.f, 0.f, 8.f), VAlign_Bottom);
	IhSlot::V(Box, Header, FMargin(0.f, 0.f, 0.f, 16.f));
	UScrollBox* Scroll = Build.Scroll();
	AchievementList = Build.VBox(TEXT("AchievementList"));
	Scroll->AddChild(AchievementList);
	IhSlot::V(Box, Scroll, FMargin(0.f), HAlign_Fill, 1.f);
	UIhButton* Close = Build.Button(LOCTEXT("AchBack", "Back"), EIhButtonLook::Pill, LOCTEXT("KeyEsc", "Esc"), TEXT("CloseButton"));
	Close->OnClicked().AddWeakLambda(this, [this]() { DeactivateWidget(); });
	CloseButton = Close;
	IhSlot::V(Box, Close, FMargin(0.f, 14.f, 0.f, 0.f), HAlign_Right);
	Panel->SetContent(Box);
	Panel->SetVisibility(ESlateVisibility::Visible);
	IhSlot::Pin(Root, Build.Sized(Panel, 960.f, 640.f), Center, FVector2D(0.5f, 0.5f), FVector2D::ZeroVector);
}

// --- Settings ---------------------------------------------------------------------------------

void UIhSettingsScreen::BuildCodeLayout(FIhLayoutBuilder& Build)
{
	using namespace IhLayoutImpl;
	UCanvasPanel* Root = IhLayoutImpl::Root(Build);
	Scrim(Build, Root, 0.75f);

	UBorder* Panel = Build.Panel(FMargin(28.f, 24.f), 16.f);
	Panel->SetVisibility(ESlateVisibility::Visible);
	UVerticalBox* Box = Build.VBox();
	IhSlot::V(Box, Build.Text(LOCTEXT("SettingsTitle", "Settings"), EIhFontRole::Title, 46.f, IhStyle::Black, EIhTone::PanelText), FMargin(0.f, 0.f, 0.f, 12.f));

	UScrollBox* Scroll = Build.Scroll();
	UVerticalBox* Rows = Build.VBox();
	Scroll->AddChild(Rows);
	auto Section = [&](const FText& Title)
	{
		IhSlot::V(Rows, Build.Label(Title, EIhTone::InkOnDark), FMargin(0.f, 14.f, 0.f, 6.f));
	};
	auto Stepper = [&](TWeakObjectPtr<UTextBlock>& Value, TFunction<void(float)> Step) -> UHorizontalBox*
	{
		UHorizontalBox* S = Build.HBox();
		UIhButton* Less = Build.Button(LOCTEXT("StepLess", "-"), EIhButtonLook::Pill);
		UIhButton* More = Build.Button(LOCTEXT("StepMore", "+"), EIhButtonLook::Pill);
		Less->OnClicked().AddWeakLambda(this, [Step]() { Step(-0.1f); });
		More->OnClicked().AddWeakLambda(this, [Step]() { Step(0.1f); });
		UTextBlock* Text = Centered(Build.Text(FText::GetEmpty(), EIhFontRole::Record, 14.f, IhStyle::Medium, EIhTone::PanelText));
		IhSlot::H(S, Less);
		IhSlot::H(S, Build.Sized(Text, 64.f, 0.f), FMargin(6.f, 0.f));
		IhSlot::H(S, More);
		Value = Text;
		return S;
	};
	// UI-11: one line under each row saying what it does (and, for settings
	// nothing acts on yet, that they come in a later build).
	auto AddHint = [&](const ih::ui::SettingHintVM& H)
	{
		UTextBlock* T = Build.Para(IhUI::ToText(H.hint), EIhFontRole::UI, 12.f, IhStyle::Regular, EIhTone::Muted, H.live ? 1.f : 0.75f);
		IhSlot::V(Rows, T, FMargin(0.f, 0.f, 84.f, 6.f));
	};
	auto AddToggle = [&](const FText& Label, int32 Field)
	{
		UIhButton* B = Build.Button(LOCTEXT("ToggleOff", "Off"), EIhButtonLook::Pill);
		B->SetFixedWidth(72.f);
		FIhToggleRow& Row = ToggleRows.AddDefaulted_GetRef();
		Row.Button = B;
		Row.Field = Field;
		Row.Label = Label;
		IhSlot::V(Rows, IhLayoutImpl::Row(Build, Label, B), FMargin(0.f, 3.f));
		AddHint(ih::ui::toggleHint(static_cast<ih::ui::SettingToggle>(Field)));
	};

	Section(LOCTEXT("SettingsReading", "Reading"));
	IhSlot::V(Rows, IhLayoutImpl::Row(Build, LOCTEXT("SettingsTextSize", "Text size"),
		Stepper(TextScaleValue, [this](float D) { StepTextScale(D); })), FMargin(0.f, 3.f));
	AddHint(ih::ui::textScaleHint());
	IhSlot::V(Rows, IhLayoutImpl::Row(Build, LOCTEXT("SettingsUISize", "Interface size"),
		Stepper(UIScaleValue, [this](float D) { StepUIScale(D); })), FMargin(0.f, 3.f));
	AddHint(ih::ui::uiScaleHint());
	AddToggle(LOCTEXT("SettingsPlainFont", "Plain Notebook font"), 2);
	AddToggle(LOCTEXT("SettingsSubtitles", "Subtitles"), 3);
	AddToggle(LOCTEXT("SettingsNarration", "Narration"), 5);

	Section(LOCTEXT("SettingsSeeing", "Colour and motion"));
	{
		UHorizontalBox* PaletteRow = Build.HBox();
		PaletteText = Build.Text(FText::GetEmpty(), EIhFontRole::UI, 14.f, IhStyle::Regular, EIhTone::Muted, 1.f, TEXT("PaletteText"));
		IhSlot::H(PaletteRow, PaletteText, FMargin(0.f, 0.f, 10.f, 0.f));
		PaletteButton = Build.Button(LOCTEXT("SettingsPaletteChange", "Change"), EIhButtonLook::Pill, FText::GetEmpty(), TEXT("PaletteButton"));
		IhSlot::H(PaletteRow, PaletteButton);
		IhSlot::V(Rows, IhLayoutImpl::Row(Build, LOCTEXT("SettingsPalette", "Colour-safe palette"), PaletteRow), FMargin(0.f, 3.f));
		AddHint(ih::ui::paletteHint());
	}
	AddToggle(LOCTEXT("SettingsContrast", "High contrast"), 0);
	AddToggle(LOCTEXT("SettingsMotion", "Reduce motion"), 1);
	AddToggle(LOCTEXT("SettingsFlashing", "No flashing"), 7);

	Section(LOCTEXT("SettingsPlaying", "Playing"));
	AddToggle(LOCTEXT("SettingsHold", "Hold-to-press becomes toggle"), 4);
	AddToggle(LOCTEXT("SettingsAutoPause", "Pause on important events"), 6);

	IhSlot::V(Box, Build.Sized(Scroll, 0.f, 520.f), FMargin(0.f));
	UHorizontalBox* Footer = Build.HBox();
	UIhButton* ResetBtn = Build.Button(LOCTEXT("SettingsReset", "Reset to defaults"), EIhButtonLook::Pill, FText::GetEmpty(), TEXT("ResetButton"));
	IhSlot::H(Footer, ResetBtn, FMargin(0.f, 0.f, 12.f, 0.f), VAlign_Center);
	// "2 changes not applied yet." / "Not applied. Press Back again to leave without applying."
	StatusText = Build.Para(FText::GetEmpty(), EIhFontRole::UI, 13.f, IhStyle::Medium, EIhTone::Warning, 1.f, TEXT("StatusText"));
	IhSlot::H(Footer, StatusText, FMargin(0.f, 0.f, 12.f, 0.f), VAlign_Center, 1.f);
	UIhButton* Close = Build.Button(LOCTEXT("SettingsBack", "Back"), EIhButtonLook::Pill, LOCTEXT("KeyEsc", "Esc"), TEXT("CloseButton"));
	UIhButton* Apply = Build.Button(LOCTEXT("SettingsApply", "Apply"), EIhButtonLook::Pill, FText::GetEmpty(), TEXT("ApplyButton"));
	IhSlot::H(Footer, Close, FMargin(0.f, 0.f, 8.f, 0.f), VAlign_Center);
	IhSlot::H(Footer, Apply, FMargin(0.f), VAlign_Center);
	CloseButton = Close;
	ApplyButton = Apply;
	ResetButton = ResetBtn;
	IhSlot::V(Box, Footer, FMargin(0.f, 16.f, 0.f, 0.f));
	Panel->SetContent(Build.Sized(Box, 680.f, 0.f));
	IhSlot::Pin(Root, Panel, Center, FVector2D(0.5f, 0.5f), FVector2D::ZeroVector);
	// Apply is dimmed until something changes, so focus starts on Back.
	SetDefaultFocus(Close);
}

#undef LOCTEXT_NAMESPACE
