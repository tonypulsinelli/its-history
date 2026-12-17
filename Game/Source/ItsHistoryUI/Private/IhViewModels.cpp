#include "IhViewModels.h"

// FText and structs have no operator== suitable for UE_MVVM_SET_PROPERTY_VALUE,
// so those setters compare (or just assign) and broadcast by hand.
#define IH_MVVM_SET_TEXT(Member, Value)                       \
	if (!Member.EqualTo(Value))                               \
	{                                                         \
		Member = Value;                                       \
		UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Member);        \
	}

#define IH_MVVM_SET_ALWAYS(Member, Value)                     \
	Member = Value;                                           \
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Member);

// --- HUD -------------------------------------------------------------------------

void UIhHudViewModel::SetName(const FText& In) { IH_MVVM_SET_TEXT(Name, In) }
void UIhHudViewModel::SetAgeText(const FText& In) { IH_MVVM_SET_TEXT(AgeText, In) }
void UIhHudViewModel::SetDateText(const FText& In) { IH_MVVM_SET_TEXT(DateText, In) }
void UIhHudViewModel::SetTimeText(const FText& In) { IH_MVVM_SET_TEXT(TimeText, In) }
void UIhHudViewModel::SetTownText(const FText& In) { IH_MVVM_SET_TEXT(TownText, In) }
void UIhHudViewModel::SetNeeds(const TArray<FIhNeedVM>& In) { IH_MVVM_SET_ALWAYS(Needs, In) }
void UIhHudViewModel::SetNearby(const TArray<FIhPersonVM>& In) { IH_MVVM_SET_ALWAYS(Nearby, In) }
void UIhHudViewModel::SetOmenToast(const FIhOmenToastVM& In) { IH_MVVM_SET_ALWAYS(OmenToast, In) }
void UIhHudViewModel::SetOmens(const FIhOmenMeterVM& In) { IH_MVVM_SET_ALWAYS(Omens, In) }

void UIhHudViewModel::SetFromVM(const FIhHudVM& VM)
{
	Last = VM;
	SetName(VM.Name);
	SetAgeText(VM.bValid ? FText::Format(NSLOCTEXT("ItsHistoryUI", "HudAgeStage", "{0}, age {1}"), VM.StageLabel, FText::AsNumber(VM.Age))
	                     : FText::GetEmpty());
	SetDateText(VM.Date);
	SetTimeText(FText::Format(NSLOCTEXT("ItsHistoryUI", "HudTime", "{0} {1}"), VM.Weekday, VM.TimeOfDay));
	SetTownText(VM.TownName);
	SetPopulation(VM.Population);
	SetLifeNumber(VM.LifeNumber);
	SetActionsLeft(VM.ActionsLeft);
	SetSpeed(VM.Speed);
	SetbEchoNearby(VM.bEchoNearby);
	SetbAnyNeedCritical(VM.bAnyNeedCritical);
	SetNeeds(VM.Needs);
	SetNearby(VM.Nearby);
	SetOmens(VM.Omens);
	SetbHasOmenToast(VM.bHasOmenToast);
	if (VM.bHasOmenToast)
	{
		SetOmenToast(VM.OmenToast);
	}
}

// --- Notebook --------------------------------------------------------------------

void UIhNotebookViewModel::SetInk(const TArray<FIhNotebookEntryVM>& In) { IH_MVVM_SET_ALWAYS(Ink, In) }
void UIhNotebookViewModel::SetPencil(const TArray<FIhNotebookEntryVM>& In) { IH_MVVM_SET_ALWAYS(Pencil, In) }
void UIhNotebookViewModel::SetOmens(const TArray<FIhOmenVM>& In) { IH_MVVM_SET_ALWAYS(Omens, In) }
void UIhNotebookViewModel::SetOmenMeter(const FIhOmenMeterVM& In) { IH_MVVM_SET_ALWAYS(OmenMeter, In) }

// --- People ----------------------------------------------------------------------

void UIhPeopleViewModel::SetPeople(const TArray<FIhPersonVM>& In) { IH_MVVM_SET_ALWAYS(People, In) }

// --- Wheel -----------------------------------------------------------------------

void UIhWheelViewModel::SetTargetName(const FText& In) { IH_MVVM_SET_TEXT(TargetName, In) }
void UIhWheelViewModel::SetRelationText(const FText& In) { IH_MVVM_SET_TEXT(RelationText, In) }
void UIhWheelViewModel::SetEchoNote(const FText& In) { IH_MVVM_SET_TEXT(EchoNote, In) }
void UIhWheelViewModel::SetVerbs(const TArray<FIhWheelVerbVM>& In) { IH_MVVM_SET_ALWAYS(Verbs, In) }
void UIhWheelViewModel::SetTopics(const TArray<FIhWheelTopicVM>& In) { IH_MVVM_SET_ALWAYS(Topics, In) }

#undef IH_MVVM_SET_TEXT
#undef IH_MVVM_SET_ALWAYS
