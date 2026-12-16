#pragma once

#include "CoreMinimal.h"

/**
 * UI copy written by the narrative studio (Data/Narrative/ui_strings.json, schema its-history/narrative/ui_strings@1).
 *
 * Get("death_card_cause", {{"cause", Cause}}, Pick) returns the text for that id with {tokens} filled in.
 * Ids with several variants choose one by Pick, a number the caller derives from stable things (run seed,
 * life number, the id) so a replay shows the same lines. Variants never draw from the sim's RNG: that would
 * change the simulation itself.
 *
 * Missing file or id: the caller's Fallback is used, so the game still runs without the narrative data.
 */
class ITSHISTORYSIM_API FIHStrings
{
public:
	/** Loads (once) from the first file found: Content/ItsHistory/Core/Data/Narrative/ui_strings.json, then <repo>/Data/Narrative/ui_strings.json. */
	static const FIHStrings& Get();

	/** Reload from disk (console: ih.strings.reload). */
	static void Reload();

	FString Text(const FString& Id, const FString& Fallback, const TMap<FString, FString>& Args = {}, uint32 Pick = 0) const;

	/** A stable pick for an id within one life: same run seed + life + id gives the same variant. */
	static uint32 PickFor(int32 RunSeed, int32 LifeNumber, const FString& Id);

	bool IsLoaded() const { return Entries.Num() > 0; }
	const FString& SourcePath() const { return Path; }

	static FString Fill(const FString& Template, const TMap<FString, FString>& Args);

private:
	void Load();
	TMap<FString, TArray<FString>> Entries;
	FString Path;
};
