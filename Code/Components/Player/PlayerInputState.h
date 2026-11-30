#pragma once

#include <CryCore/Platform/platform.h>

// Code Modification - Player Input Contracts: Typed command and block-reason masks keep device collection independent from frame-order gameplay validation.
namespace PlayerInput
{
	enum class ECommand : uint32
	{
		None = 0,
		Dash = 1u << 0,
		Attack = 1u << 1,
		HeavyAttack = 1u << 2,
		Parry = 1u << 3,
		Block = 1u << 4,
		GrabOrEscape = 1u << 5,
		Jump = 1u << 7,
		TogglePerspective = 1u << 9,
		ToggleLock = 1u << 10,
		CycleLock = 1u << 11,
		ToggleCameraCollision = 1u << 12,
		// Code Modification - Weapon Loadout Input: Selection is a discrete command so future UI/controller bindings do not mutate Player state directly.
		CycleWeapon = 1u << 13,
		// End of Code Modification - Weapon Loadout Input
	};

	enum class EBlockReason : uint32
	{
		External = 1u << 0,
		GraphicsUI = 1u << 2,
		Death = 1u << 3,
		// Code Modification - Skill Debug UI: F4 owns an independent block so closing it cannot release camera, graphics, or death locks.
		SkillDebugUI = 1u << 4,
		// Code Modification - Manual SaveGame Menu: Save/load owns an independent gameplay block while its explicit slot menu is open.
		SaveGameUI = 1u << 5
		// End of Code Modification - Manual SaveGame Menu
		// End of Code Modification - Skill Debug UI
	};

	inline uint32 ToMask(ECommand command) { return static_cast<uint32>(command); }
	inline uint32 ToMask(EBlockReason reason) { return static_cast<uint32>(reason); }
}
// End of Code Modification - Player Input Contracts
