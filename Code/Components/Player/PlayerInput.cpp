#include "PluginStdAfx.h"
#include "PlayerComponent.h"
#include "PlayerTuning.h"
#include "Combat/CombatantComponent.h"
#include "Gameplay/GameplayTargeting.h"
#include "Gameplay/GameplayEntityRegistry.h"
#include "Progression/YuiProgressionComponent.h"
#include "Progression/YuiSkillTreeComponent.h"

using namespace PlayerTuning;

// Code Modification - Player Input Refactor: Device bindings are initialized independently from entity lifecycle and camera setup.
void CPlayerComponent::InitializeInput()
{
	m_pInputComponent = m_pEntity->GetOrCreateComponent<Cry::DefaultComponents::CInputComponent>();

	m_pInputComponent->RegisterAction("player", "moveleft", [this](int activationMode, float value) { HandleInputFlagChange((uint64)EInputFlag::MoveLeft, activationMode); });
	m_pInputComponent->BindAction("player", "moveleft", eAID_KeyboardMouse, EKeyId::eKI_A);

	m_pInputComponent->RegisterAction("player", "moveright", [this](int activationMode, float value) { HandleInputFlagChange((uint64)EInputFlag::MoveRight, activationMode); });
	m_pInputComponent->BindAction("player", "moveright", eAID_KeyboardMouse, EKeyId::eKI_D);

	m_pInputComponent->RegisterAction("player", "moveforward", [this](int activationMode, float value) { HandleInputFlagChange((uint64)EInputFlag::MoveForward, activationMode); });
	m_pInputComponent->BindAction("player", "moveforward", eAID_KeyboardMouse, EKeyId::eKI_W);

	m_pInputComponent->RegisterAction("player", "moveback", [this](int activationMode, float value) { HandleInputFlagChange((uint64)EInputFlag::MoveBack, activationMode); });
	m_pInputComponent->BindAction("player", "moveback", eAID_KeyboardMouse, EKeyId::eKI_S);

	m_pInputComponent->RegisterAction("player", "mouse_rotateyaw", [this](int activationMode, float value) { if (!IsGameplayInputBlocked()) m_mouseDeltaRotation.x -= value; });
	m_pInputComponent->BindAction("player", "mouse_rotateyaw", eAID_KeyboardMouse, EKeyId::eKI_MouseX);

	m_pInputComponent->RegisterAction("player", "mouse_rotatepitch", [this](int activationMode, float value) { if (!IsGameplayInputBlocked()) m_mouseDeltaRotation.y -= value; });
	m_pInputComponent->BindAction("player", "mouse_rotatepitch", eAID_KeyboardMouse, EKeyId::eKI_MouseY);

	// Code Modification - Xbox Controller Input: Analog axes remain continuous so movement magnitude and camera speed are not reduced to digital button states.
	m_pInputComponent->RegisterAction("player", "gamepad_move_x", [this](int activationMode, float value) { m_gamepadMoveInput.x = IsGameplayInputBlocked() ? 0.0f : CLAMP(value, -1.0f, 1.0f); });
	m_pInputComponent->BindAction("player", "gamepad_move_x", eAID_XboxPad, EKeyId::eKI_XI_ThumbLX);
	m_pInputComponent->RegisterAction("player", "gamepad_move_y", [this](int activationMode, float value) { m_gamepadMoveInput.y = IsGameplayInputBlocked() ? 0.0f : CLAMP(value, -1.0f, 1.0f); });
	m_pInputComponent->BindAction("player", "gamepad_move_y", eAID_XboxPad, EKeyId::eKI_XI_ThumbLY);
	m_pInputComponent->RegisterAction("player", "gamepad_look_x", [this](int activationMode, float value) { m_gamepadLookInput.x = IsGameplayInputBlocked() ? 0.0f : CLAMP(value, -1.0f, 1.0f); });
	m_pInputComponent->BindAction("player", "gamepad_look_x", eAID_XboxPad, EKeyId::eKI_XI_ThumbRX);
	m_pInputComponent->RegisterAction("player", "gamepad_look_y", [this](int activationMode, float value) { m_gamepadLookInput.y = IsGameplayInputBlocked() ? 0.0f : CLAMP(value, -1.0f, 1.0f); });
	m_pInputComponent->BindAction("player", "gamepad_look_y", eAID_XboxPad, EKeyId::eKI_XI_ThumbRY);
	// End of Code Modification - Xbox Controller Input

	// Code Modification - NieR Camera: Direct C++ actions mirror the gameplay prototype without requiring Flow Graph wiring.
	m_pInputComponent->RegisterAction("player", "aim", [this](int activationMode, float value) { HandleInputFlagChange((uint64)EInputFlag::Aim, activationMode); });
	m_pInputComponent->BindAction("player", "aim", eAID_KeyboardMouse, EKeyId::eKI_Mouse2);
	// Code Modification - Xbox Controller Input: The analog left trigger uses an explicit threshold because it has no serialized digital-button binding in this engine version.
	m_pInputComponent->RegisterAction("player", "gamepad_aim", [this](int activationMode, float value) {
		m_bGamepadAim = !IsGameplayInputBlocked() && value > 0.20f;
	});
	m_pInputComponent->BindAction("player", "gamepad_aim", eAID_XboxPad, EKeyId::eKI_XI_TriggerL);
	// End of Code Modification - Xbox Controller Input

	m_pInputComponent->RegisterAction("player", "camera_perspective", [this](int activationMode, float value) {
		if (activationMode == eIS_Pressed) QueuePlayerCommand(PlayerInput::ECommand::TogglePerspective);
	});
	m_pInputComponent->BindAction("player", "camera_perspective", eAID_KeyboardMouse, EKeyId::eKI_V);
	m_pInputComponent->BindAction("player", "camera_perspective", eAID_XboxPad, EKeyId::eKI_XI_Y);

	m_pInputComponent->RegisterAction("player", "camera_lock", [this](int activationMode, float value) {
		if (activationMode == eIS_Pressed) QueuePlayerCommand(PlayerInput::ECommand::ToggleLock);
	});
	m_pInputComponent->BindAction("player", "camera_lock", eAID_KeyboardMouse, EKeyId::eKI_Q);
	m_pInputComponent->BindAction("player", "camera_lock", eAID_XboxPad, EKeyId::eKI_XI_ThumbR);

	m_pInputComponent->RegisterAction("player", "camera_lock_cycle", [this](int activationMode, float value) {
		if (activationMode == eIS_Pressed) QueuePlayerCommand(PlayerInput::ECommand::CycleLock);
	});
	m_pInputComponent->BindAction("player", "camera_lock_cycle", eAID_KeyboardMouse, EKeyId::eKI_Tab);
	m_pInputComponent->BindAction("player", "camera_lock_cycle", eAID_XboxPad, EKeyId::eKI_XI_ShoulderL);

	m_pInputComponent->RegisterAction("player", "camera_collision", [this](int activationMode, float value) {
		if (activationMode == eIS_Pressed) QueuePlayerCommand(PlayerInput::ECommand::ToggleCameraCollision);
	});
	m_pInputComponent->BindAction("player", "camera_collision", eAID_KeyboardMouse, EKeyId::eKI_C);
	m_pInputComponent->BindAction("player", "camera_collision", eAID_XboxPad, EKeyId::eKI_XI_DPadDown);

	// End of Code Modification - NieR Camera

	m_pInputComponent->RegisterAction("player", "sprint", [this](int activationMode, float value) {
		HandleInputFlagChange((uint64)EInputFlag::Sprint, activationMode);
	});
	m_pInputComponent->BindAction("player", "sprint", eAID_KeyboardMouse, EKeyId::eKI_LShift);
	m_pInputComponent->BindAction("player", "sprint", eAID_XboxPad, EKeyId::eKI_XI_ShoulderR);

	m_pInputComponent->RegisterAction("player", "dash", [this](int activationMode, float value) {
		if (activationMode == eIS_Pressed) QueuePlayerCommand(PlayerInput::ECommand::Dash);
	});
	m_pInputComponent->BindAction("player", "dash", eAID_KeyboardMouse, EKeyId::eKI_E);
	m_pInputComponent->BindAction("player", "dash", eAID_XboxPad, EKeyId::eKI_XI_B);

	// Code Modification - Player Combat Input: Mouse/controller commands use the shared combat component and the existing camera lock when available.
	m_pInputComponent->RegisterAction("player", "combat_attack", [this](int activationMode, float value) {
		if (activationMode == eIS_Pressed) QueuePlayerCommand(PlayerInput::ECommand::Attack);
	});
	m_pInputComponent->BindAction("player", "combat_attack", eAID_KeyboardMouse, EKeyId::eKI_Mouse1);
	m_pInputComponent->BindAction("player", "combat_attack", eAID_XboxPad, EKeyId::eKI_XI_TriggerR);

	m_pInputComponent->RegisterAction("player", "combat_heavy", [this](int activationMode, float value) {
		if (activationMode == eIS_Pressed && !IsGameplayInputBlocked())
		{
			m_bHeavyAttackHeld = true;
			m_heavyAttackHoldTime = 0.0f;
		}
		else if (activationMode == eIS_Released)
		{
			if (m_bHeavyAttackHeld && !IsGameplayInputBlocked())
			{
				m_pendingHeavyChargeRatio = CLAMP(m_heavyAttackHoldTime / 1.20f, 0.0f, 1.0f);
				QueuePlayerCommand(PlayerInput::ECommand::HeavyAttack);
			}
			m_bHeavyAttackHeld = false;
			m_heavyAttackHoldTime = 0.0f;
		}
	});
	m_pInputComponent->BindAction("player", "combat_heavy", eAID_KeyboardMouse, EKeyId::eKI_R);

	m_pInputComponent->RegisterAction("player", "combat_parry", [this](int activationMode, float value) {
		if (activationMode == eIS_Pressed) QueuePlayerCommand(PlayerInput::ECommand::Parry);
	});
	m_pInputComponent->BindAction("player", "combat_parry", eAID_KeyboardMouse, EKeyId::eKI_F);
	m_pInputComponent->BindAction("player", "combat_parry", eAID_XboxPad, EKeyId::eKI_XI_ThumbL);

	m_pInputComponent->RegisterAction("player", "combat_block", [this](int activationMode, float value) {
		if (activationMode == eIS_Pressed || activationMode == eIS_Down) QueuePlayerCommand(PlayerInput::ECommand::Block);
	});
	m_pInputComponent->BindAction("player", "combat_block", eAID_KeyboardMouse, EKeyId::eKI_Z);
	m_pInputComponent->BindAction("player", "combat_block", eAID_XboxPad, EKeyId::eKI_XI_DPadLeft);

	m_pInputComponent->RegisterAction("player", "combat_grab_escape", [this](int activationMode, float value) {
		if (activationMode == eIS_Pressed) QueuePlayerCommand(PlayerInput::ECommand::GrabOrEscape);
	});
	m_pInputComponent->BindAction("player", "combat_grab_escape", eAID_KeyboardMouse, EKeyId::eKI_G);
	m_pInputComponent->BindAction("player", "combat_grab_escape", eAID_XboxPad, EKeyId::eKI_XI_DPadRight);

	// Code Modification - Weapon Loadout Input: X cycles only story-owned weapons and leaves transition animation ownership in PlayerAnimation.
	m_pInputComponent->RegisterAction("player", "combat_cycle_weapon", [this](int activationMode, float value) {
		if (activationMode == eIS_Pressed) QueuePlayerCommand(PlayerInput::ECommand::CycleWeapon);
	});
	m_pInputComponent->BindAction("player", "combat_cycle_weapon", eAID_KeyboardMouse, EKeyId::eKI_X);
	// End of Code Modification - Weapon Loadout Input
	// Code Modification - Recovery Prayer Input: Holding U locks movement during the recovery animation.
	m_pInputComponent->RegisterAction("player", "recovery_prayer", [this](int activationMode, float value) {
		HandleInputFlagChange((uint64)EInputFlag::Recover, activationMode);
	});
	m_pInputComponent->BindAction("player", "recovery_prayer", eAID_KeyboardMouse, EKeyId::eKI_U);
	// End of Code Modification - Recovery Prayer Input
	// End of Code Modification - Player Combat Input

	m_pInputComponent->RegisterAction("player", "crouch", [this](int activationMode, float value) { HandleInputFlagChange((uint64)EInputFlag::Crouch, activationMode); });
	m_pInputComponent->BindAction("player", "crouch", eAID_KeyboardMouse, EKeyId::eKI_LCtrl);
	m_pInputComponent->BindAction("player", "crouch", eAID_XboxPad, EKeyId::eKI_XI_X);

	m_pInputComponent->RegisterAction("player", "jump", [this](int activationMode, float value) {
		if (activationMode == eIS_Pressed) QueuePlayerCommand(PlayerInput::ECommand::Jump);
	});
	m_pInputComponent->BindAction("player", "jump", eAID_KeyboardMouse, EKeyId::eKI_Space);
	m_pInputComponent->BindAction("player", "jump", eAID_XboxPad, EKeyId::eKI_XI_A);

}
// End of Code Modification - Player Input Refactor

// Code Modification - Player Combat Input: Prefer camera lock, then select the nearest non-player combatant in practical melee range.
EntityId CPlayerComponent::FindCombatTargetId() const
{
	if (m_lockedTargetId != INVALID_ENTITYID)
	{
		IEntity* pLockedTarget = gEnv && gEnv->pEntitySystem ? gEnv->pEntitySystem->GetEntity(m_lockedTargetId) : nullptr;
		if (pLockedTarget && GameplayTargeting::IsValidCombatTarget(*m_pEntity, *pLockedTarget, true)
			&& (pLockedTarget->GetWorldPos() - m_pEntity->GetWorldPos()).GetLengthSquared2D() <= square(4.5f))
			return m_lockedTargetId;
	}
	return GameplayTargeting::FindNearestCombatTarget(*m_pEntity, 4.5f, true);
}

// End of Code Modification - Player Combat Input

// Code Modification - Contextual Lantern Attack: A genuinely close target owns the physical action even when the camera remains locked onto a farther creature.
EntityId CPlayerComponent::FindMeleeTargetId() const
{
	if (!m_pCombatantComponent)
		return INVALID_ENTITYID;
	const float meleeSelectionRange = max(0.25f, m_pCombatantComponent->GetAttackRange()) + 0.20f;
	if (m_lockedTargetId != INVALID_ENTITYID && gEnv && gEnv->pEntitySystem)
	{
		IEntity* pLockedTarget = gEnv->pEntitySystem->GetEntity(m_lockedTargetId);
		if (pLockedTarget && GameplayTargeting::IsValidCombatTarget(*m_pEntity, *pLockedTarget, true)
			&& (pLockedTarget->GetWorldPos() - m_pEntity->GetWorldPos()).GetLengthSquared2D() <= square(meleeSelectionRange))
			return m_lockedTargetId;
	}
	return GameplayTargeting::FindNearestCombatTarget(*m_pEntity, meleeSelectionRange, true);
}
// End of Code Modification - Contextual Lantern Attack

// Code Modification - Player Input Contracts: Input callbacks collect intent only; gameplay state is read and mutated once in the player frame pipeline.
void CPlayerComponent::QueuePlayerCommand(PlayerInput::ECommand command)
{
	m_pendingPlayerCommands |= PlayerInput::ToMask(command);
}

void CPlayerComponent::ProcessPlayerCommands(bool bDeviceCommandsBlocked)
{
	const uint32 commands = m_pendingPlayerCommands;
	m_pendingPlayerCommands = 0;
	if (commands == 0 || bDeviceCommandsBlocked)
		return;

	auto HasCommand = [commands](PlayerInput::ECommand command) { return (commands & PlayerInput::ToMask(command)) != 0; };
	if (HasCommand(PlayerInput::ECommand::TogglePerspective)) TogglePerspective();
	if (HasCommand(PlayerInput::ECommand::ToggleLock))
	{
		if (m_lockedTargetId != INVALID_ENTITYID || m_bLockedToWorldPoint) ClearLockTarget();
		else AcquireBestLockTarget();
	}
	if (HasCommand(PlayerInput::ECommand::CycleLock)) CycleLockTarget();
	if (HasCommand(PlayerInput::ECommand::ToggleCameraCollision)) g_playerCameraCollision = g_playerCameraCollision ? 0 : 1;
	if (HasCommand(PlayerInput::ECommand::CycleWeapon) && m_pProgressionComponent) m_pProgressionComponent->CycleWeapon();

	if (HasCommand(PlayerInput::ECommand::Dash)) ExecuteDash();
	if (HasCommand(PlayerInput::ECommand::Jump) && !m_bIsCrouching)
	{
		// Code Modification - Contextual Space Before Mother: Ground recovery and stomping take priority; unrestricted jump is a restored-body milestone.
		if (m_pCombatantComponent && m_pCombatantComponent->TryGroundRecovery())
		{
			// The vulnerable Supine/Prone state owns its authored get-up instead of creating vertical velocity.
		}
		else
		{
			const EntityId contextualTargetId = FindMeleeTargetId();
			IEntity* contextualTarget = gEnv && gEnv->pEntitySystem ? gEnv->pEntitySystem->GetEntity(contextualTargetId) : nullptr;
			CCombatantComponent* contextualCombat = contextualTarget ? contextualTarget->GetComponent<CCombatantComponent>() : nullptr;
			if (contextualCombat && contextualCombat->IsOnGround() && m_pCombatantComponent
				&& m_pCombatantComponent->TryAttackType(contextualTargetId, GameCombat::EAttackType::Stomp))
			{
				// A nearby fallen target consumes Space as the early contextual foot action.
			}
			else if (m_pProgressionComponent && m_pProgressionComponent->CanUseTrueJump())
			{
				if (IPhysicalEntity* pPhysics = m_pEntity->GetPhysics())
				{
					pe_status_living status;
					if (pPhysics->GetStatus(&status) && !status.bFlying)
					{
						m_groundContactGraceTimer = 0.0f;
						m_jumpGroundGraceSuppressionTimer = 0.25f;
						pe_action_move movement;
						movement.dir = Vec3(0.0f, 0.0f, m_jumpSpeed);
						movement.iJump = 2;
						pPhysics->Action(&movement);
					}
				}
			}
		}
		// End of Code Modification - Contextual Space Before Mother
	}

	if (m_pCombatantComponent)
	{
		if (HasCommand(PlayerInput::ECommand::Attack))
		{
			// Code Modification - Grabbed Shove Struggle: Repeated attack input pushes against a medium grab instead of silently rejecting combat while busy.
			if (m_pCombatantComponent->GetAction() == GameCombat::ECombatAction::Grabbed)
			{
				const bool hasKnife = m_weaponEquipment == EPlayerWeaponEquipment::Knife;
				m_pCombatantComponent->AddGrabEscapeInput(hasKnife ? 0.38f : 0.22f,
					hasKnife ? GameCombat::EGrabEscapeMethod::Knife : GameCombat::EGrabEscapeMethod::Hands);
			}
			else
			{
				// Code Modification - Contextual Lantern Attack: While aiming, close contact remains tactile combat; only clear space converts the same button into a ranged light impact.
				const EntityId meleeTargetId = FindMeleeTargetId();
				if (meleeTargetId == INVALID_ENTITYID && IsLanternAimRequested() && TryLanternPulse())
				{
					// The pulse has no generic combat action because its timing belongs to the equipped lantern.
				}
				else
				{
					const EntityId physicalTargetId = meleeTargetId != INVALID_ENTITYID ? meleeTargetId : FindCombatTargetId();
					GameCombat::EAttackType attackType = GameCombat::EAttackType::Normal;
					if (m_weaponEquipment == EPlayerWeaponEquipment::Knife) attackType = GameCombat::EAttackType::Knife;
					else if (m_weaponEquipment == EPlayerWeaponEquipment::Broom || m_weaponEquipment == EPlayerWeaponEquipment::Spear) attackType = GameCombat::EAttackType::Polearm;
					else if (m_weaponEquipment == EPlayerWeaponEquipment::Futsu)
						attackType = IsLanternAimRequested() ? GameCombat::EAttackType::FutsuPull : GameCombat::EAttackType::Futsu;
					else if (IsLanternAimRequested() && meleeTargetId != INVALID_ENTITYID) attackType = GameCombat::EAttackType::Push;
					m_pCombatantComponent->TryAttackType(physicalTargetId, attackType);
				}
				// End of Code Modification - Contextual Lantern Attack
			}
			// End of Code Modification - Grabbed Shove Struggle
		}
		if (HasCommand(PlayerInput::ECommand::HeavyAttack))
		{
			const EntityId targetId = FindCombatTargetId();
			IEntity* pTarget = gEnv && gEnv->pEntitySystem ? gEnv->pEntitySystem->GetEntity(targetId) : nullptr;
			CCombatantComponent* pTargetCombat = pTarget ? pTarget->GetComponent<CCombatantComponent>() : nullptr;
			// Code Modification - Progressive Heavy And Charge: A purchased charge consumes hold strength; ordinary knife heavy remains a close posture bash.
			const bool knifeBash = m_weaponEquipment == EPlayerWeaponEquipment::Knife
				&& m_pSkillTreeComponent && m_pSkillTreeComponent->GetKnifeLevel() > 0;
			const float chargeRatio = m_pendingHeavyChargeRatio;
			m_pendingHeavyChargeRatio = 0.0f;
			const bool chargedAttack = m_pCombatantComponent->IsChargedAttackUnlocked() && chargeRatio >= 0.35f;
			const GameCombat::EAttackType heavyType = pTargetCombat && pTargetCombat->IsOnGround()
				? GameCombat::EAttackType::Stomp
				: (chargedAttack ? GameCombat::EAttackType::Charge
					: (m_weaponEquipment == EPlayerWeaponEquipment::Futsu ? GameCombat::EAttackType::Launcher
						: (knifeBash ? GameCombat::EAttackType::Push : GameCombat::EAttackType::Heavy)));
			m_pCombatantComponent->TryAttackType(targetId, heavyType, chargedAttack ? chargeRatio : 1.0f);
			// End of Code Modification - Progressive Heavy And Charge
		}
		if (HasCommand(PlayerInput::ECommand::Parry)) m_pCombatantComponent->TryParry();
		if (HasCommand(PlayerInput::ECommand::Block)) m_pCombatantComponent->TryBlock();
		if (HasCommand(PlayerInput::ECommand::GrabOrEscape))
		{
			if (m_pCombatantComponent->GetAction() == GameCombat::ECombatAction::Grabbed)
			{
				float escapeInput = m_weaponEquipment == EPlayerWeaponEquipment::Knife ? 0.55f : 0.25f;
				if (CYuiProgressionComponent* pProgression = m_pEntity->GetComponent<CYuiProgressionComponent>())
				{
					if (pProgression->GetStage() == CYuiProgressionComponent::EStage::Awakening) escapeInput *= 1.25f;
					else if (pProgression->GetStage() == CYuiProgressionComponent::EStage::DivineHackAndSlash) escapeInput *= 1.60f;
				}
				m_pCombatantComponent->AddGrabEscapeInput(escapeInput, m_weaponEquipment == EPlayerWeaponEquipment::Knife
					? GameCombat::EGrabEscapeMethod::Knife : GameCombat::EGrabEscapeMethod::Hands);
			}
			else
				m_pCombatantComponent->TryGrab(FindCombatTargetId());
		}
	}
}

void CPlayerComponent::SetGameplayInputBlocked(PlayerInput::EBlockReason reason, bool bBlocked)
{
	const uint32 reasonMask = PlayerInput::ToMask(reason);
	if (bBlocked)
		m_gameplayInputBlockReasons |= reasonMask;
	else
		m_gameplayInputBlockReasons &= ~reasonMask;

	if (bBlocked)
	{
		m_inputFlags = 0;
		m_mouseDeltaRotation = ZERO;
		// Code Modification - Complete Device Input Gate: Menus clear continuous controller samples so closing one cannot replay movement, camera, or aim from a blocked frame.
		m_gamepadMoveInput = ZERO;
		m_gamepadLookInput = ZERO;
		m_bGamepadAim = false;
		// End of Code Modification - Complete Device Input Gate
		m_pendingPlayerCommands = 0;
	}
}

void CPlayerComponent::ClearGameplayInputBlocks()
{
	m_gameplayInputBlockReasons = 0;
	m_pendingPlayerCommands = 0;
}
// End of Code Modification - Player Input Contracts

void CPlayerComponent::HandleInputFlagChange(uint64 flags, int activationMode)
{
	// Code Modification - Reusable Gameplay Input Gate: Blocked device events cannot become latent commands after an interaction returns control.
	if (IsGameplayInputBlocked())
	{
		m_inputFlags &= ~flags;
		return;
	}
	// End of Code Modification - Reusable Gameplay Input Gate
	if (activationMode == eIS_Pressed || activationMode == eIS_Down) m_inputFlags |= flags;
	else if (activationMode == eIS_Released) m_inputFlags &= ~flags;
}
