#pragma once

#include <CryCore/Platform/platform.h>

// Code Modification - Split Player Mannequin Profiles: Horror and empowered combat authoring use independent controller, fragment, tag, and database files.
enum class EPlayerMannequinProfile : uint8
{
	Horror = 0,
	Combatant
};

struct SPlayerMannequinProfileDesc
{
	const char* name;
	const char* controllerDefinitionPath;
	const char* animationDatabasePath;
};

const SPlayerMannequinProfileDesc& GetPlayerMannequinProfileDesc(EPlayerMannequinProfile profile);
// End of Code Modification - Split Player Mannequin Profiles
