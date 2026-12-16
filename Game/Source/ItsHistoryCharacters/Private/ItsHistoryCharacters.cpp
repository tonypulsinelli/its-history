#include "Modules/ModuleManager.h"

#include "IHCharacter.h"
#include "IHCharacterLooks.h"
#include "Engine/GameInstance.h"

// Hooks the genetics into every AIHCharacter: ItsHistorySim can't depend on this
// module, so it exposes AIHCharacter::LookProvider and we fill it here.
class FItsHistoryCharactersModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		AIHCharacter::LookProvider = [](const AIHCharacter& Character, const FIHPersonView& View, FIHCharacterLook& Out)
		{
			const UGameInstance* GI = Character.GetGameInstance();
			UIHCharacterLooks* Looks = GI ? GI->GetSubsystem<UIHCharacterLooks>() : nullptr;
			return Looks && Looks->GetLookForView(View, Out);
		};
	}

	virtual void ShutdownModule() override
	{
		AIHCharacter::LookProvider = nullptr;
	}
};

IMPLEMENT_MODULE(FItsHistoryCharactersModule, ItsHistoryCharacters)
