#include "IhUIText.h"

#include "HAL/FileManager.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "IhUIConverters.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include <string>
#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogIhUIText, Log, All);

namespace
{
	// Reads <Dir>/<Stem>.csv for every UI table; returns how many were read.
	int32 IhReadUiTables(const FString& Dir, bool bOverlay)
	{
		int32 Read = 0;
		for (const std::string& Stem : ih::ui::uiTextTables())
		{
			const FString Path = Dir / (FString(UTF8_TO_TCHAR(Stem.c_str())) + TEXT(".csv"));
			TArray<uint8> Bytes;
			if (!IFileManager::Get().FileExists(*Path) || !FFileHelper::LoadFileToArray(Bytes, *Path))
			{
				continue;
			}
			++Read;
			std::string Error;
			const std::string_view Csv(reinterpret_cast<const char*>(Bytes.GetData()), size_t(Bytes.Num()));
			if (!ih::ui::addUiTable(Csv, bOverlay, Error))
			{
				UE_LOG(LogIhUIText, Warning, TEXT("%s: %s"), *Path, UTF8_TO_TCHAR(Error.c_str()));
			}
		}
		return Read;
	}

	// First folder holding any UI table (a translation may cover only some):
	// the packaged copy, else the repo.
	FString IhFirstDirWith(const TArray<FString>& Dirs)
	{
		for (const FString& Dir : Dirs)
		{
			for (const std::string& Stem : ih::ui::uiTextTables())
			{
				if (IFileManager::Get().FileExists(*(Dir / (FString(UTF8_TO_TCHAR(Stem.c_str())) + TEXT(".csv")))))
				{
					return Dir;
				}
			}
		}
		return FString();
	}
}

void IhUI::LoadUiText()
{
	ih::ui::clearUiText();
	const FString Repo = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT(".."));
	const FString English = IhFirstDirWith({
		FPaths::ProjectContentDir() / TEXT("ItsHistory/Core/Data/UI"),
		Repo / TEXT("Libs/UI/Strings")});
	const int32 Tables = English.IsEmpty() ? 0 : IhReadUiTables(English, false);
	if (Tables == 0)
	{
		UE_LOG(LogIhUIText, Error, TEXT("No UI string tables found; the UI will show keys (ui.*)."));
	}

	// The culture: an exact translation folder, else the language alone ("de-AT" -> "de").
	const FString CultureName = FInternationalization::Get().GetCurrentCulture()->GetName();
	FString Language = CultureName;
	int32 Dash = INDEX_NONE;
	if (Language.FindChar(TEXT('-'), Dash))
	{
		Language.LeftInline(Dash);
	}
	FString Culture = TEXT("en");
	int32 Overlaid = 0;
	if (!Language.Equals(TEXT("en"), ESearchCase::IgnoreCase))
	{
		for (const FString& Candidate : {CultureName, Language})
		{
			const FString Dir = IhFirstDirWith({
				FPaths::ProjectContentDir() / TEXT("ItsHistory/Core/Data/Localization/Translations") / Candidate,
				Repo / TEXT("Data/Localization/Translations") / Candidate});
			if (!Dir.IsEmpty())
			{
				Overlaid = IhReadUiTables(Dir, true);
				Culture = Candidate;
				break;
			}
		}
	}
	ih::ui::setUiCulture(TCHAR_TO_UTF8(*Culture));
	UE_LOG(LogIhUIText, Log, TEXT("UI text: %d tables, %d rows from %s; culture %s (%d translated tables)"),
		Tables, int32(ih::ui::uiTextRows()), *English, *Culture, Overlaid);
}
