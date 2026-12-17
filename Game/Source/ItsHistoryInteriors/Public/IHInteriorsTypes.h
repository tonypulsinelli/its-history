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

	// --- INT-07, from Lighting's room model as of the last evaluation (0 without Lighting) ---

	/**
	 * The glass seen from the street, 0..1, and its colour: the room's WindowEmissive and
	 * WindowColor. We have no glass mesh (the window is World art's kit piece): their window
	 * material reads these (OnRoomLightChanged, or a per-window dynamic material parameter).
	 */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") float GlassEmissive = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FLinearColor GlassColor = FLinearColor::Black;
	/** Daylight in through this window (x noon) and the sun's patch on the floor 0..1. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") float Daylight = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") float SunPatch = 0.f;
};

/**
 * One room's light from the Lighting studio's model (INT-07), as of the last evaluation:
 * AIHInteriorActor::GetRoomLights. A room with two windows is lit from the brighter one.
 */
USTRUCT(BlueprintType)
struct ITSHISTORYINTERIORS_API FIHInteriorRoomLight
{
	GENERATED_BODY()

	/** rooms.csv id, its kind, and the kind passed to Lighting (ihi::lightingRoomKind). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FName Room;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FName Kind;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FName LightingKind;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") int32 Floor = 0;
	/** What we told Lighting. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") bool bOccupied = false;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") bool bAsleep = false;
	/** windows.csv window it was lit through (the brighter), None for a room with no window. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FName Window;
	/** Lighting's answer for that window. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") float Daylight = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") float Lamps = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") float LampCandela = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FLinearColor LampColor = FLinearColor::White;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") float LampFlicker = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") float Tv = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FLinearColor TvColor = FLinearColor::White;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") float WindowEmissive = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FLinearColor WindowColor = FLinearColor::Black;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") float ExposureBias = 0.f;
	/** Point lights of this room's working lamps (MaxLampsPerHouse caps them per building). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") int32 LampLights = 0;
	/** The room has a TV (props.csv group tv) and so a TV glow light. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") bool bHasTv = false;
};

/**
 * One outside door of a dressed building (Data/Interiors/doors.csv, INT-08): where a visitor comes in,
 * and its porch light. AIHInteriorActor::GetDoors.
 */
USTRUCT(BlueprintType)
struct ITSHISTORYINTERIORS_API FIHInteriorDoor
{
	GENERATED_BODY()

	/** doors.csv id (front, back, door_1, ...) and kind: front (the street door, with the porch light) or back. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FName Id;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FName Kind;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") int32 Floor = 0;
	/** Centre of the threshold in the wall, actor space cm (z = that floor's top, storeys.csv). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FVector LocalPosition = FVector::ZeroVector;
	/** The same point in world space, as of the call. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FVector WorldLocation = FVector::ZeroVector;
	/** The opening, cm. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") float Width = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") float Height = 0.f;
	/** The way the door faces out, as FIHInteriorWindow::Azimuth (180 = the front, -Y). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") float Azimuth = 180.f;
	/** The same in the world (clockwise from world +Y) and as a unit vector. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") float WorldAzimuth = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FVector WorldFacing = FVector::ZeroVector;
	/** This door has a porch light (front doors, when the module builds with Lighting's EvaluateHouseWindows). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") bool bPorchLight = false;
	/** Where the porch light hangs, world space (PorchOutCm out, PorchUpCm up). */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FVector PorchWorldLocation = FVector::ZeroVector;
	/** Lighting's porch as of the last evaluation: 0..1, candela (0 = off) and colour. */
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") float Porch = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") float PorchCandela = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "ItsHistory|Interiors") FLinearColor PorchColor = FLinearColor::Black;
};
