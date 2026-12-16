// Blueprint views of a dressed interior (Interiors studio, INT-03). It's History, a game by Apoth/TP.
#pragma once

#include "CoreMinimal.h"
#include "IHInteriorsTypes.generated.h"

/** A readable sim Record the dresser put in a home (Data/Interiors/records.csv). */
USTRUCT(BlueprintType)
struct ITSHISTORYINTERIORS_API FIHInteriorRecord
{
	GENERATED_BODY()

	/** The sim's RecordId: pass to UIHSimSubsystem::GetRecord / a ReadRecord verb. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") int32 RecordId = -1;
	/** Where it lies, world space (the prop's base). Hidden records: where it is tucked away. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FVector WorldLocation = FVector::ZeroVector;
	/** Tucked away (drawer, under the mattress): not drawn. Gameplay decides how it is found. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") bool bHidden = false;
	/** One of the player's past lives kept it (Echo amber). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") bool bEcho = false;
	/** props.csv id (record_diary, record_letters, ...) and the room it is in (rooms.csv id). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FName Prop;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FName Room;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") int32 Floor = 0;
};

/** One material/light parameter of a dressed home (Data/Interiors/params.csv). */
USTRUCT(BlueprintType)
struct ITSHISTORYINTERIORS_API FIHInteriorParam
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FName Name;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") float Value = 0.f;
};
