#include "PluginStdAfx.h"
#include "PlayerMannequinProfile.h"

// Code Modification - Split Player Mannequin Profiles: Paths live outside PlayerAnimation so adding another authored era does not expand controller lifecycle code.
const SPlayerMannequinProfileDesc& GetPlayerMannequinProfileDesc(EPlayerMannequinProfile profile)
{
	static const SPlayerMannequinProfileDesc horrorProfile =
	{
		"Horror",
		"Animations/Mannequin/PlayerControllerDefs.xml",
		"Animations/Mannequin/ADB/Player.adb"
	};
	static const SPlayerMannequinProfileDesc combatantProfile =
	{
		"Combatant",
		"Animations/Mannequin/PlayerCombatantControllerDefs.xml",
		"Animations/Mannequin/ADB/PlayerCombatant.adb"
	};
	return profile == EPlayerMannequinProfile::Combatant ? combatantProfile : horrorProfile;
}
// End of Code Modification - Split Player Mannequin Profiles
