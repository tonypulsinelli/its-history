// Genes to looks for every person the sim knows. Keeps an ihc::Lineage
// (Libs/Characters) in step with the sim's family tree: each person's genome
// comes from their seed and their parents' genomes, so children look like
// their parents and families stay recognisable across generations and lives.
//
// AIHCharacter gets its FIHCharacterLook through this subsystem (the module
// registers AIHCharacter::LookProvider at startup). Studios can also ask
// directly: GetLook for any person, GetSharedFeatures for "she has her
// grandmother's eyes" moments.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "IHTypes.h"
#include "IHCharacterLooks.generated.h"

namespace ihc { class Lineage; struct Genome; }
class UIHSimSubsystem;

UCLASS()
class ITSHISTORYCHARACTERS_API UIHCharacterLooks : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;

	// The look of a sim person at their current age (or age at death).
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Characters")
	bool GetLook(int32 PersonId, FIHCharacterLook& Out);

	// Same, from a view the caller already has.
	bool GetLookForView(const FIHPersonView& View, FIHCharacterLook& Out);

	// Feature groups two people share strongly enough to remark on, most striking
	// first ("Eyes", "Nose", "Mouth", "Jaw", "Hair", "Skin", "Ears", "Height").
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Characters")
	TArray<FString> GetSharedFeatures(int32 PersonA, int32 PersonB);

	// 0..1 overall family likeness of two people as adults (1 = identical twins).
	UFUNCTION(BlueprintCallable, Category = "ItsHistory|Characters")
	float GetResemblance(int32 PersonA, int32 PersonB);

	static EIHBodyBand BodyBandForAge(float AgeYears);

private:
	UIHSimSubsystem* GetSim() const;
	// Adds the person (parents first) and returns their genome, or null when the sim can't be read.
	const ihc::Genome* EnsureGenome(int32 PersonId);
	void ResetIfNewRun();

	// Shared, not unique: the deleter is bound where the type is complete (the .cpp).
	TSharedPtr<ihc::Lineage> Lineage;
	int32 LineageRun = -1;

	// Looks change slowly: re-resolve when age moves more than about four days.
	struct FCached { float AgeYears = -1.f; FIHCharacterLook Look; };
	TMap<int32, FCached> Cache;
};
