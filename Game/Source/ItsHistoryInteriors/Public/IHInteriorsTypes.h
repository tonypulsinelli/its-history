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

/**
 * One window of a dressed building (Data/Interiors/windows.csv, INT-05), for Lighting:
 * sun through the glass, lit windows at night. AIHInteriorActor::GetWindows.
 */
USTRUCT(BlueprintType)
struct ITSHISTORYINTERIORS_API FIHInteriorWindow
{
	GENERATED_BODY()

	/** windows.csv id and the room it lights (rooms.csv id). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FName Id;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FName Room;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") int32 Floor = 0;
	/** Centre of the glass in the wall, actor space cm (z = the floor's top + sill + height / 2). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FVector LocalPosition = FVector::ZeroVector;
	/** The same point in world space, as of the call. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FVector WorldLocation = FVector::ZeroVector;
	/** Sill above that floor's top, glass width and height, cm. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") float Sill = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") float Width = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") float Height = 0.f;
	/** The way the glass faces outward, degrees clockwise from +Y in the actor's frame (0 +Y, 90 +X, 180 the front -Y, 270 -X). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") float Azimuth = 0.f;
	/** The same in the world (clockwise from world +Y), from the actor's rotation: azimuth minus the lot's yaw. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") float WorldAzimuth = 0.f;
	/** Unit vector out through the glass, world space. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FVector WorldFacing = FVector::ZeroVector;
	/** Glass area / 6 m^2, 0..1 (a full shop window is 1). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") float Size = 0.f;
	/** The curtain slot hung on it (slots.csv), None if none. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FName Curtain;
};
