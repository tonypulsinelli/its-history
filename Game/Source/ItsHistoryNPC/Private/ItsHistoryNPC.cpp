// It's History, a game by Apoth/TP. NPC life studio module.
// The hooks are set by UIHNpcLife (a game-instance subsystem, so they can reach
// the sim); the module itself only makes sure nothing dangles at shutdown.
#include "Modules/ModuleManager.h"

#include "IHWhereabouts.h"

class FItsHistoryNPCModule : public IModuleInterface
{
public:
	virtual void ShutdownModule() override
	{
		FIHWhereaboutsHooks::Provider = nullptr;
		FIHWhereaboutsHooks::ReactionProvider = nullptr;
		FIHWhereaboutsHooks::RouteProvider = nullptr;
		FIHWhereaboutsHooks::PavementNear = nullptr;
	}
};

IMPLEMENT_MODULE(FItsHistoryNPCModule, ItsHistoryNPC)
