// MVVM view models (ModelViewViewModel plugin). Widgets bind to these in the
// UMG View Bindings panel; UIhUISubsystem owns one of each and updates them.
#pragma once

#include "CoreMinimal.h"
#include "IhUITypes.h"
#include "MVVMViewModelBase.h"

#include "IhViewModels.generated.h"

UCLASS(BlueprintType, DisplayName = "It's History HUD View Model")
class ITSHISTORYUI_API UIhHudViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	void SetFromVM(const FIhHudVM& VM);

	void SetName(const FText& In);
	void SetAgeText(const FText& In);
	void SetDateText(const FText& In);
	void SetTimeText(const FText& In);
	void SetTownText(const FText& In);
	void SetPopulation(int32 In) { UE_MVVM_SET_PROPERTY_VALUE(Population, In); }
	void SetLifeNumber(int32 In) { UE_MVVM_SET_PROPERTY_VALUE(LifeNumber, In); }
	void SetActionsLeft(int32 In) { UE_MVVM_SET_PROPERTY_VALUE(ActionsLeft, In); }
	void SetSpeed(EIHSpeed In) { UE_MVVM_SET_PROPERTY_VALUE(Speed, In); }
	void SetbEchoNearby(bool In) { UE_MVVM_SET_PROPERTY_VALUE(bEchoNearby, In); }
	void SetbAnyNeedCritical(bool In) { UE_MVVM_SET_PROPERTY_VALUE(bAnyNeedCritical, In); }
	void SetbHasOmenToast(bool In) { UE_MVVM_SET_PROPERTY_VALUE(bHasOmenToast, In); }
	void SetNeeds(const TArray<FIhNeedVM>& In);
	void SetNearby(const TArray<FIhPersonVM>& In);
	void SetOmenToast(const FIhOmenVM& In);

	const FIhHudVM& GetLast() const { return Last; }

private:
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	FText Name;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	FText AgeText;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	FText DateText;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	FText TimeText;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	FText TownText;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	int32 Population = 0;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	int32 LifeNumber = 0;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	int32 ActionsLeft = 0;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	EIHSpeed Speed = EIHSpeed::Normal;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	bool bEchoNearby = false;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	bool bAnyNeedCritical = false;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	bool bHasOmenToast = false;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	TArray<FIhNeedVM> Needs;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	TArray<FIhPersonVM> Nearby;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	FIhOmenVM OmenToast;

	FIhHudVM Last;
};

UCLASS(BlueprintType, DisplayName = "It's History Notebook View Model")
class ITSHISTORYUI_API UIhNotebookViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	void SetInk(const TArray<FIhNotebookEntryVM>& In);
	void SetPencil(const TArray<FIhNotebookEntryVM>& In);
	void SetOmens(const TArray<FIhOmenVM>& In);
	void SetInkCount(int32 In) { UE_MVVM_SET_PROPERTY_VALUE(InkCount, In); }
	void SetPencilCount(int32 In) { UE_MVVM_SET_PROPERTY_VALUE(PencilCount, In); }
	void SetFulfilledOmens(int32 In) { UE_MVVM_SET_PROPERTY_VALUE(FulfilledOmens, In); }
	void SetBirthChoiceCount(int32 In) { UE_MVVM_SET_PROPERTY_VALUE(BirthChoiceCount, In); }

	const TArray<FIhNotebookEntryVM>& GetInk() const { return Ink; }
	const TArray<FIhNotebookEntryVM>& GetPencil() const { return Pencil; }
	const TArray<FIhOmenVM>& GetOmens() const { return Omens; }

private:
	// Ink: what this character knows (newest first). Pencil: past lives only.
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	TArray<FIhNotebookEntryVM> Ink;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	TArray<FIhNotebookEntryVM> Pencil;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	TArray<FIhOmenVM> Omens;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	int32 InkCount = 0;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	int32 PencilCount = 0;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	int32 FulfilledOmens = 0;
	// How many candidate births the player may choose between next time (< 2: random).
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	int32 BirthChoiceCount = 0;
};

UCLASS(BlueprintType, DisplayName = "It's History People View Model")
class ITSHISTORYUI_API UIhPeopleViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	void SetPeople(const TArray<FIhPersonVM>& In);
	void SetCount(int32 In) { UE_MVVM_SET_PROPERTY_VALUE(Count, In); }
	const TArray<FIhPersonVM>& GetPeople() const { return People; }

private:
	// Sorted by closeness (familiarity x |affinity|), closest first.
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	TArray<FIhPersonVM> People;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	int32 Count = 0;
};

UCLASS(BlueprintType, DisplayName = "It's History Wheel View Model")
class ITSHISTORYUI_API UIhWheelViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	void SetTargetId(int32 In) { UE_MVVM_SET_PROPERTY_VALUE(TargetId, In); }
	void SetTargetName(const FText& In);
	void SetRelationText(const FText& In);
	void SetEchoNote(const FText& In);
	void SetbHasEcho(bool In) { UE_MVVM_SET_PROPERTY_VALUE(bHasEcho, In); }
	void SetActionsLeft(int32 In) { UE_MVVM_SET_PROPERTY_VALUE(ActionsLeft, In); }
	void SetVerbs(const TArray<FIhWheelVerbVM>& In);
	void SetTopics(const TArray<FIhWheelTopicVM>& In);

	const TArray<FIhWheelVerbVM>& GetVerbs() const { return Verbs; }
	const TArray<FIhWheelTopicVM>& GetTopics() const { return Topics; }
	int32 GetTargetId() const { return TargetId; }
	const FText& GetTargetName() const { return TargetName; }
	const FText& GetRelationText() const { return RelationText; }
	const FText& GetEchoNote() const { return EchoNote; }
	bool GetbHasEcho() const { return bHasEcho; }
	int32 GetActionsLeft() const { return ActionsLeft; }

private:
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	int32 TargetId = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	FText TargetName;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	FText RelationText;
	// Player-only past-life note about the target.
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	FText EchoNote;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	bool bHasEcho = false;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	int32 ActionsLeft = 0;
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	TArray<FIhWheelVerbVM> Verbs;
	// Ink topics first, then pencil ones. Gated pencil entries (only the player
	// remembers them) are shown but never selectable; the contract's one
	// past-life "slip" is pencil too but selectable, and flagged in Reason.
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "It's History", meta = (AllowPrivateAccess = "true"))
	TArray<FIhWheelTopicVM> Topics;
};
