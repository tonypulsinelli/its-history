#include "IhUIConverters.h"

#include "Containers/StringConv.h"
#include "UObject/Class.h"

namespace IhUI
{
	using namespace ih::ui; // scoped to IhUI

	static_assert(uint8(EIhUINeed::Purpose) == uint8(NeedKind::Purpose), "EIhUINeed must mirror ih::ui::NeedKind");
	static_assert(uint8(EIhRelation::Acquaintance) == uint8(RelationLabel::Acquaintance), "EIhRelation must mirror RelationLabel");
	static_assert(uint8(EIHLifeStage::Elder) == uint8(ih::LifeStage::Elder), "EIHLifeStage must mirror ih::LifeStage");
	static_assert(uint8(EIhKnowledgeSource::PublicRecord) == uint8(ih::KnowledgeSource::PublicRecord), "EIhKnowledgeSource must mirror KnowledgeSource");
	static_assert(uint8(EIhOmenNews::AllMet) == uint8(OmenNews::AllMet), "EIhOmenNews must mirror ih::ui::OmenNews");
	static_assert(uint8(EIHDeathKind::Suicide) == uint8(ih::DeathKind::Suicide), "EIHDeathKind must mirror ih::DeathKind");
	static_assert(uint8(EIHLifePreset::Unhurried) == uint8(LifeLengthPreset::Unhurried), "EIHLifePreset must mirror ih::ui::LifeLengthPreset");
	static_assert(uint8(EIhAchievementCategory::TownFate) == uint8(AchievementCategory::TownFate), "EIhAchievementCategory must mirror AchievementCategory");
	static_assert(uint8(EIhBuildingChange::Built) == uint8(BuildingChangeKind::Built), "EIhBuildingChange must mirror BuildingChangeKind");
	static_assert(uint8(EIhRunEnd::Retired) == uint8(ih::RunEnd::Retired), "EIhRunEnd must mirror ih::RunEnd");
	static_assert(uint8(EIhColorSafePalette::Tritanopia) == uint8(ColorSafePalette::Tritanopia), "EIhColorSafePalette must mirror ColorSafePalette");
	static_assert(uint8(EIhFontRole::Handwriting) == uint8(FontRole::Handwriting), "EIhFontRole must mirror FontRole");

	FString ToFString(const std::string& Utf8)
	{
		if (Utf8.empty())
		{
			return FString();
		}
		const FUTF8ToTCHAR Conv(Utf8.data(), static_cast<int32>(Utf8.size()));
		return FString(Conv.Length(), Conv.Get());
	}

	FText ToText(const std::string& Utf8)
	{
		// Sim text is generated at runtime; it is not localizable yet.
		return FText::FromString(ToFString(Utf8));
	}

	std::string ToUtf8(const FString& Str)
	{
		const FTCHARToUTF8 Conv(*Str);
		return std::string(reinterpret_cast<const char*>(Conv.Get()), static_cast<size_t>(Conv.Length()));
	}

	FLinearColor ToLinear(const Rgba& C)
	{
		return FLinearColor(FColor(C.r, C.g, C.b, C.a));
	}

	bool IsIntimate(const FString& Text)
	{
		return containsIntimateWording(ToUtf8(Text));
	}

	FString SafeString(const FString& Text)
	{
		return IsIntimate(Text) ? ToFString(safeText(ToUtf8(Text))) : Text;
	}

	FText SafeText(const FString& Text)
	{
		return FText::FromString(SafeString(Text));
	}

	FIhPalette Convert(const Palette& P)
	{
		FIhPalette Out;
		Out.Paper = ToLinear(P.paper);
		Out.Ink = ToLinear(P.ink);
		Out.Panel = ToLinear(P.panel);
		Out.PanelText = ToLinear(P.panelText);
		Out.Muted = ToLinear(P.muted);
		Out.InkBlue = ToLinear(P.inkBlue);
		Out.InkBlueOnDark = ToLinear(P.inkBlueOnDark);
		Out.EchoAmber = ToLinear(P.echoAmber);
		Out.Pencil = ToLinear(P.pencil);
		Out.PencilOnDark = ToLinear(P.pencilOnDark);
		Out.Good = ToLinear(P.good);
		Out.Warning = ToLinear(P.warning);
		Out.Danger = ToLinear(P.danger);
		Out.OmenViolet = ToLinear(P.omenViolet);
		Out.OmenVioletOnDark = ToLinear(P.omenVioletOnDark);
		return Out;
	}

	FIhAccessibility Convert(const AccessibilitySettings& S)
	{
		FIhAccessibility Out;
		Out.TextScale = S.textScale;
		Out.UIScale = S.uiScale;
		Out.Palette = static_cast<EIhColorSafePalette>(S.palette);
		Out.bHighContrast = S.highContrast;
		Out.bReduceMotion = S.reduceMotion;
		Out.bPlainNotebookFont = S.plainNotebookFont;
		Out.bSubtitles = S.subtitles;
		Out.bHoldToToggle = S.holdToToggle;
		Out.bNarration = S.narration;
		Out.bAutoPauseOnImportant = S.autoPauseOnImportant;
		Out.bFlashingOff = S.flashingOff;
		return Out;
	}

	AccessibilitySettings ToCore(const FIhAccessibility& S)
	{
		AccessibilitySettings Out;
		Out.textScale = S.TextScale;
		Out.uiScale = S.UIScale;
		Out.palette = static_cast<ColorSafePalette>(S.Palette);
		Out.highContrast = S.bHighContrast;
		Out.reduceMotion = S.bReduceMotion;
		Out.plainNotebookFont = S.bPlainNotebookFont;
		Out.subtitles = S.bSubtitles;
		Out.holdToToggle = S.bHoldToToggle;
		Out.narration = S.bNarration;
		Out.autoPauseOnImportant = S.bAutoPauseOnImportant;
		Out.flashingOff = S.bFlashingOff;
		clampSettings(Out);
		return Out;
	}

	static FIhAchievementVM FromDef(const AchievementDef& D, bool bEarned)
	{
		FIhAchievementVM Out;
		Out.Id = ToFString(D.id);
		Out.bEarned = bEarned;
		Out.bHidden = D.bHiddenUntilEarned && !bEarned;
		Out.Name = Out.bHidden ? NSLOCTEXT("ItsHistoryUI", "AchHidden", "???") : ToText(safeText(D.displayName));
		Out.Description = Out.bHidden ? NSLOCTEXT("ItsHistoryUI", "AchHiddenDesc", "A loop you haven't closed yet.")
		                              : ToText(safeText(D.description));
		Out.Category = static_cast<EIhAchievementCategory>(D.category);
		return Out;
	}

	FIhAchievementVM MakeAchievement(const FString& Id, bool bEarned)
	{
		if (const AchievementDef* D = findAchievement(ToUtf8(Id)))
		{
			return FromDef(*D, bEarned);
		}
		FIhAchievementVM Out;
		Out.Id = Id;
		Out.Name = SafeText(Id);
		Out.bEarned = bEarned;
		Out.Category = EIhAchievementCategory::Life;
		return Out;
	}

	TArray<FIhAchievementVM> MakeAchievements(const TArray<FString>& Earned)
	{
		TArray<FIhAchievementVM> Out;
		TSet<FString> Listed;
		for (const AchievementDef& D : achievementCatalog())
		{
			const FString Id = ToFString(D.id);
			Out.Add(FromDef(D, Earned.Contains(Id)));
			Listed.Add(Id);
		}
		for (const FString& Id : Earned)
		{
			if (!Listed.Contains(Id))
			{
				Listed.Add(Id);
				Out.Add(MakeAchievement(Id, true));
			}
		}
		return Out;
	}

	FIhRadialWedge MakeWedge(const FIhWheelVerbVM& Verb)
	{
		FIhRadialWedge W;
		W.Id = FName(*StaticEnum<EIHVerb>()->GetNameStringByValue(static_cast<int64>(Verb.Option.Verb)));
		W.Label = Verb.Label;
		W.bEnabled = Verb.bEnabled;
		W.bGated = Verb.bGated || !Verb.bEnabled;
		W.bRisky = Verb.bRisky;
		W.Reason = Verb.Reason;
		return W;
	}

	FIhRadialWedge MakeWedge(const FIhWheelTopicVM& Topic)
	{
		FIhRadialWedge W;
		W.Id = FName(*FString::Printf(TEXT("Fact%d"), Topic.FactId));
		W.Label = Topic.Text;
		W.bEnabled = Topic.bSelectable;
		W.bGated = Topic.bGated;
		W.Reason = Topic.Reason;
		return W;
	}

	FText DeathKindLabel(EIHDeathKind Kind)
	{
		return ToText(deathKindLabel(static_cast<ih::DeathKind>(Kind)));
	}

	FText DeathCause(EIHDeathKind Kind, const FString& RawCause, const FString& OtherName)
	{
		return ToText(deathCauseText(static_cast<ih::DeathKind>(Kind), ToUtf8(RawCause), ToUtf8(OtherName)));
	}

	FString WithoutSuicideMethod(const FString& Text, const FString& FullName)
	{
		return ToFString(withoutSuicideMethod(ToUtf8(Text), ToUtf8(FullName)));
	}

	FString WithoutSuicideMethodOf(const FString& Text, const FString& FullName, const FString& Cause, int32 Age)
	{
		return ToFString(withoutSuicideMethodOf(ToUtf8(Text), ToUtf8(FullName), ToUtf8(Cause), Age));
	}

	FString WithoutSuicideMethodIfPresent(const FString& Text, const FString& FullName)
	{
		return ToFString(withoutSuicideMethodIfPresent(ToUtf8(Text), ToUtf8(FullName)));
	}

	FText SuicideCareNote()
	{
		return ToText(suicideCareNote());
	}

	static FIhOmenToastVM ConvertToast(const OmenToastVM& T)
	{
		FIhOmenToastVM Out;
		Out.FactId = T.fact;
		Out.News = static_cast<EIhOmenNews>(T.news);
		Out.Title = ToText(T.title);
		Out.Text = ToText(T.text);
		Out.Hint = ToText(T.hint);
		return Out;
	}

	FIhOmenToastVM MakeOmenToast(int32 FactId, const FString& FactText)
	{
		return ConvertToast(omenToastFromText(FactId, ToUtf8(FactText)));
	}

	FIhOmenToastVM MakeGatedOmenToast(int32 FactId, const FString& FactText, const std::vector<SignInput>& Signs)
	{
		return ConvertToast(gateOmenToast(omenToastFromText(FactId, ToUtf8(FactText)), Signs));
	}

	TArray<FString> AlmanacSigns(const FString& AlmanacText)
	{
		TArray<FString> Out;
		for (const std::string& Sign : almanacSigns(ToUtf8(AlmanacText)))
		{
			Out.Add(SafeString(ToFString(Sign)));
		}
		return Out;
	}

	FText AlmanacPlace()
	{
		return ToText(almanacPlace());
	}

	FText AlmanacHint(bool bRead)
	{
		return ToText(bRead ? almanacReadHint() : almanacHint());
	}

	TArray<FIhLifePresetVM> MakeLifePresets(const ih::SimConfig& Config)
	{
		TArray<FIhLifePresetVM> Out;
		for (const LifePresetVM& P : lifePresets(Config))
		{
			FIhLifePresetVM& V = Out.AddDefaulted_GetRef();
			V.Preset = static_cast<EIHLifePreset>(P.preset);
			V.Name = ToText(P.name);
			V.HoursPerLife = static_cast<float>(P.hoursPerLife);
			V.HoursText = ToText(P.hoursText);
			V.bDefault = P.isDefault;
		}
		return Out;
	}

#if IH_UI_USE_RAW_SIM
	FIhOmenVM Convert(const OmenVM& O)
	{
		FIhOmenVM Out;
		Out.Index = O.index;
		Out.OmenId = FName(*ToFString(O.id));
		Out.Kind = FName(*ToFString(O.kind));
		Out.Text = ToText(O.text);
		Out.bFulfilled = O.fulfilled;
		Out.bReadInAlmanac = O.bReadInAlmanac;
		Out.Hint = ToText(O.hint);
		return Out;
	}

	FIhOmenMeterVM Convert(const OmenMeterVM& M)
	{
		FIhOmenMeterVM Out;
		Out.bEnabled = M.enabled;
		Out.Met = M.met;
		Out.Total = M.total;
		Out.bBirthChoiceUnlocked = M.bBirthChoiceUnlocked;
		Out.BirthChoices = M.birthChoices;
		Out.Place = ToText(M.place);
		return Out;
	}

	FIhOmenToastVM Convert(const OmenToastVM& T)
	{
		return ConvertToast(T);
	}

	FIhPersonVM Convert(const PersonVM& V)
	{
		FIhPersonVM Out;
		Out.PersonId = V.id;
		Out.Name = ToText(V.name);
		Out.Age = V.age;
		Out.bKnown = true;
		Out.Relation = static_cast<EIhRelation>(V.label);
		Out.RelationText = ToText(V.labelText);
		Out.Affinity = static_cast<float>(V.affinity);
		Out.Familiarity = static_cast<float>(V.familiarity);
		Out.Romance = static_cast<float>(V.romance);
		Out.Closeness = static_cast<float>(V.closeness);
		Out.bHasEcho = V.echo.present;
		Out.bEchoPlayerOnly = V.echo.bPlayerOnly;
		Out.bRemembersPastSelf = V.echo.remembersPastSelf;
		Out.EchoNote = ToText(V.echo.text);
		return Out;
	}

	FIhNotebookEntryVM Convert(const NotebookEntryVM& V, const Palette& P)
	{
		FIhNotebookEntryVM Out;
		Out.FactId = V.fact;
		Out.bInk = V.ink;
		Out.Source = static_cast<EIhKnowledgeSource>(V.source);
		Out.Stamp = ToText(V.stamp);
		Out.Text = ToText(V.text);
		Out.LearnedDate = ToText(V.learnedDate);
		Out.Hint = ToText(V.hint);
		Out.bSelectable = V.bSelectable;
		Out.Tint = ToLinear(V.ink ? P.inkBlue : P.pencil);
		return Out;
	}

	FIhWheelTopicVM Convert(const WheelTopicVM& V, const Palette& P)
	{
		FIhWheelTopicVM Out;
		Out.FactId = V.fact;
		Out.Text = ToText(V.text);
		Out.Source = static_cast<EIhKnowledgeSource>(V.source);
		Out.Stamp = ToText(V.stamp);
		Out.Lead = ToText(V.lead);
		Out.bAboutTarget = V.aboutTarget;
		Out.bGated = V.bGated;
		Out.bSelectable = V.bSelectable;
		Out.Reason = ToText(V.reason);
		Out.Tint = ToLinear(V.bGated ? P.pencilOnDark : P.inkBlueOnDark);
		return Out;
	}

	FIhDeathVM Convert(const DeathVM& V)
	{
		FIhDeathVM Out;
		Out.bValid = V.valid;
		Out.PersonId = V.person;
		Out.Name = ToText(V.name);
		Out.LifeNumber = V.lifeNumber;
		Out.BirthYear = V.birthYear;
		Out.DeathYear = V.deathYear;
		Out.Age = V.age;
		Out.BirthYearLabel = ToText(V.birthYearLabel);
		Out.DeathYearLabel = ToText(V.deathYearLabel);
		Out.DeathKind = static_cast<EIHDeathKind>(V.deathKind);
		Out.DeathKindLabel = ToText(V.deathKindLabel);
		Out.Cause = ToText(V.cause);
		Out.KilledById = V.killedBy;
		Out.KilledByName = ToText(V.killedByName);
		Out.bSuicide = V.bSuicide;
		Out.CareNote = ToText(V.careNote);
		Out.Epitaph = ToText(V.epitaph);
		Out.bHadHome = V.ledger.hadHome;
		Out.HouseName = ToText(V.ledger.houseName);
		Out.bHouseStanding = V.ledger.houseStanding;
		Out.HouseStage = ToText(V.ledger.houseStage);
		Out.ChildrenAlive = V.ledger.childrenAlive;
		Out.ChildrenTotal = V.ledger.childrenTotal;
		Out.RememberedBy = V.ledger.rememberedBy;
		Out.RecordsAuthored = V.ledger.recordsAuthored;
		Out.bHasHeadstone = V.ledger.hasHeadstone;
		Out.bHeadstoneDefaced = V.ledger.headstoneDefaced;
		for (const std::string& A : V.ledger.achievementsThisLife)
		{
			Out.AchievementsThisLife.Add(ToText(A));
		}
		Out.bRunEnded = V.bRunEnded;
		Out.bEpilogue = V.bEpilogue;
		Out.EpilogueText = ToText(V.epilogueText);
		Out.RunEnd = static_cast<EIhRunEnd>(V.runEnd);
		Out.RunEndTitle = ToText(V.runEndTitle);
		Out.RunEndText = ToText(V.runEndText);
		return Out;
	}

	FIhTimeSkipVM Convert(const TimeSkipVM& V)
	{
		FIhTimeSkipVM Out;
		Out.bValid = V.valid;
		Out.GapYears = V.gapYears;
		Out.Title = ToText(V.title);
		Out.StartYear = V.startYear;
		Out.EndYear = V.endYear;
		Out.PopulationBefore = V.populationBefore;
		Out.PopulationAfter = V.populationAfter;
		Out.BirthsInGap = V.birthsInGap;
		Out.DeathsInGap = V.deathsInGap;
		for (const BuildingChangeVM& B : V.buildingChanges)
		{
			FIhBuildingChangeVM& C = Out.BuildingChanges.AddDefaulted_GetRef();
			C.BuildingId = B.id;
			C.Kind = static_cast<EIhBuildingChange>(B.kind);
			C.bPastHome = B.pastHome;
			C.Text = ToText(B.text);
		}
		for (const KnewPersonVM& K : V.peopleYouKnew)
		{
			FIhKnewPersonVM& P = Out.PeopleYouKnew.AddDefaulted_GetRef();
			P.PersonId = K.id;
			P.Name = ToText(K.name);
			P.Relation = static_cast<EIhRelation>(K.label);
			P.bAlive = K.alive;
			P.bLeftTown = K.leftTown;
			P.BirthYear = K.birthYear;
			P.DeathYear = K.deathYear;
			P.Age = K.ageNow;
			P.Line = ToText(K.line);
		}
		for (const CultureDeltaVM& D : V.culture)
		{
			FIhCultureDeltaVM& C = Out.Culture.AddDefaulted_GetRef();
			C.Name = ToText(D.name);
			C.Before = static_cast<float>(D.before);
			C.After = static_cast<float>(D.after);
			C.Delta = static_cast<float>(D.delta);
			C.Text = ToText(D.text);
		}
		for (const HeadlineVM& H : V.headlines)
		{
			FIhHeadlineVM& C = Out.Headlines.AddDefaulted_GetRef();
			C.FactId = H.fact;
			C.Year = H.year;
			C.Text = ToText(H.text);
		}
		return Out;
	}

	FIhBirthCandidateVM Convert(const BirthCandidateVM& V)
	{
		FIhBirthCandidateVM Out;
		Out.MotherId = V.mother;
		Out.FatherId = V.father;
		Out.FamilyName = ToText(V.familyName);
		Out.MotherName = ToText(V.motherName);
		Out.FatherName = ToText(V.fatherName);
		Out.Home = ToText(V.home);
		Out.bTiedToPastLife = V.bTiedToPastLife;
		Out.TieNote = ToText(V.tieNote);
		return Out;
	}

	FIhRebirthVM Convert(const RebirthVM& V)
	{
		FIhRebirthVM Out;
		Out.bValid = V.valid;
		Out.PersonId = V.person;
		Out.Name = ToText(V.name);
		Out.BirthDate = ToText(V.birthDate);
		Out.BirthYear = V.birthYear;
		Out.MotherName = ToText(V.motherName);
		Out.FatherName = ToText(V.fatherName);
		Out.HouseName = ToText(V.houseName);
		Out.LifeNumber = V.lifeNumber;
		Out.GapYears = V.gapYears;
		Out.GapTitle = ToText(V.gapTitle);
		Out.bCausalLoop = V.bCausalLoop;
		Out.CausalRuleId = FName(*ToFString(V.causalRuleId));
		Out.CausalTitle = ToText(V.causalTitle);
		for (const BirthCandidateVM& C : V.candidates)
		{
			Out.Candidates.Add(Convert(C));
		}
		Out.bChoiceUnlocked = V.bChoiceUnlocked;
		Out.bHasChoice = V.bHasChoice;
		Out.bChosenByPlayer = V.bChosenByPlayer;
		return Out;
	}
#endif // IH_UI_USE_RAW_SIM
}
