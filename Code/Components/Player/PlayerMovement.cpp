#include "PluginStdAfx.h"
#include "PlayerComponent.h"
#include "PlayerTuning.h"
#include "Progression/YuiProgressionComponent.h"
#include "GameConfig.h"
#include "PlayerCollisionQueries.h"
#include "Combat/CombatantComponent.h"
#include "World/PlayerSpawnPointComponent.h"

using namespace PlayerTuning;

#include <CryPhysics/physinterface.h>
#include <IGameObject.h>

// Code Modification - Unified Movement Input: All movement consumers share the same keyboard merge, radial deadzone, and magnitude clamp.
Vec2 CPlayerComponent::GetMovementInput() const
{
	Vec2 movementInput = ApplyRadialDeadzone(m_gamepadMoveInput, g_playerGamepadMoveDeadzone);
	if (m_inputFlags & (TInputFlags)EInputFlag::MoveForward) movementInput.y += 1.0f;
	if (m_inputFlags & (TInputFlags)EInputFlag::MoveBack)    movementInput.y -= 1.0f;
	if (m_inputFlags & (TInputFlags)EInputFlag::MoveLeft)    movementInput.x -= 1.0f;
	if (m_inputFlags & (TInputFlags)EInputFlag::MoveRight)   movementInput.x += 1.0f;
	if (movementInput.GetLengthSquared() > 1.0f)
		movementInput.Normalize();
	return movementInput;
}
// End of Code Modification - Unified Movement Input

void CPlayerComponent::ProcessEvent(const SEntityEvent& event)
{
	// Code Modification - Editor Game Mode Lifecycle: Sandbox reuses the local entity between runs, so transient gameplay owners must be released on exit and rebuilt on entry.
	if (event.event == ENTITY_EVENT_RESET && gEnv && gEnv->IsEditor())
	{
		if (event.nParam[0] == 0)
		{
			m_inputFlags = 0;
			m_gamepadMoveInput = ZERO;
			m_gamepadLookInput = ZERO;
			m_mouseDeltaRotation = ZERO;
			ClearGameplayInputBlocks();
			if (m_pPlayerAnimation)
				m_pPlayerAnimation->ResetForEditorGameMode();
			m_bPlayerAnimationInitializationPending = false;
			UpdateLanternLight();
		}
		else
		{
			Revive();
			m_bPlayerAnimationInitializationPending = g_playerAnimatedCharacter != 0 && !m_pPlayerAnimation;
			if (m_pPlayerAnimation)
				m_pPlayerAnimation->ResetForEditorGameMode();
		}
		return;
	}
	// The editor continues ticking retained entities after leaving Game Mode; gameplay updates there would freeze Mannequin poses.
	if (event.event != ENTITY_EVENT_UPDATE || (gEnv && gEnv->IsEditor() && !gEnv->IsEditorGameMode()))
		return;
	if (m_bPlayerAnimationInitializationPending)
	{
		m_bPlayerAnimationInitializationPending = false;
		InitializePlayerAnimation();
	}
	// End of Code Modification - Editor Game Mode Lifecycle

	UpdatePlayer(event.fParam[0]);
}

// Code Modification - Player Update Phases: Each helper preserves one contiguous phase from the original frame pipeline.
bool CPlayerComponent::UpdateGroundState(float frameTime)
{
	bool bJustLanded = false;
	const bool bHadAnimationGroundSupport = m_bAnimationGrounded;
	m_jumpGroundGraceSuppressionTimer = max(0.0f, m_jumpGroundGraceSuppressionTimer - max(0.0f, frameTime));

	if (IPhysicalEntity* pPhysEnt = m_pEntity->GetPhysics()) {
		pe_status_living livingStatus;
		if (pPhysEnt->GetStatus(&livingStatus)) {
			// Code Modification - Ramp Ground Contact Hysteresis: Preserve animation through single-frame PE_LIVING support gaps while explicit jump input bypasses the grace immediately.
			const bool bPhysicsGrounded = !livingStatus.bFlying;
			if (bPhysicsGrounded)
				m_groundContactGraceTimer = max(0.0f, g_playerGroundContactGrace);
			else
				m_groundContactGraceTimer = max(0.0f, m_groundContactGraceTimer - max(0.0f, frameTime));
			const bool bUseContactGrace = !bPhysicsGrounded && m_bIsGrounded
				&& m_jumpGroundGraceSuppressionTimer <= 0.0f && m_groundContactGraceTimer > 0.0f;
			const bool bStableGrounded = bPhysicsGrounded || bUseContactGrace;
			bJustLanded = !m_bIsGrounded && bStableGrounded;
			m_bIsGrounded = bStableGrounded;
			// End of Code Modification - Ramp Ground Contact Hysteresis
			// Code Modification - Visual Ground Support: High-speed crouched ramp traversal may report short flying intervals even though the capsule is still following nearby terrain.
			// Explicit jump suppression remains authoritative, while timeFlying bounds the visual grace so real ledge falls transition normally.
			const bool bHasHorizontalMotion = livingStatus.vel.GetLengthSquared2D() > square(0.10f)
				|| GetMovementInput().GetLengthSquared() > 0.01f;
			const float visualRampGrace = max(max(0.0f, g_playerGroundContactGrace), m_bIsCrouching ? 0.32f : 0.24f);
			const bool bTransientRampGap = !bStableGrounded && bHasHorizontalMotion
				&& m_jumpGroundGraceSuppressionTimer <= 0.0f
				&& livingStatus.timeFlying >= 0.0f && livingStatus.timeFlying <= visualRampGrace;
			m_bAnimationGrounded = bStableGrounded || bTransientRampGap;
			if (bJustLanded && bHadAnimationGroundSupport)
				bJustLanded = false;
			// End of Code Modification - Visual Ground Support
			if (m_bAnimationGrounded)
			{
				if (bPhysicsGrounded)
					m_groundNormal = livingStatus.groundSlope;
			}
			else
				m_groundNormal = Vec3(0.0f, 0.0f, 1.0f);

			// Code Modification - Landing Slide: Build a slope-aligned landing velocity from the last jump or dash momentum.
			if (!m_bAnimationGrounded && m_bDashAwaitingAirborne)
			{
				m_bDashWasAirborne = true;
			}

			if (bJustLanded)
			{
				Vec3 sourceVelocity = m_lastAirborneMoveVelocity;
				float retention = m_jumpLandingSlideRetention;
				m_landingSlideDuration = m_jumpLandingSlideDuration;

				if (m_bDashWasAirborne)
				{
					Vec3 horizontalDash(m_dashDirection.x, m_dashDirection.y, 0.0f);
					horizontalDash *= m_activeDashSpeed;
					if (horizontalDash.GetLengthSquared2D() > sourceVelocity.GetLengthSquared2D())
						sourceVelocity = horizontalDash;

					retention = m_dashLandingSlideRetention;
					m_landingSlideDuration = m_dashLandingSlideDuration;
				}

				m_landingSlideVelocity = sourceVelocity - m_groundNormal * sourceVelocity.dot(m_groundNormal);
				m_landingSlideVelocity *= max(0.0f, retention);
				m_landingSlideDuration = max(0.0f, m_landingSlideDuration);
				m_landingSlideTimer = m_landingSlideDuration;
				m_bDashAwaitingAirborne = false;
				m_bDashWasAirborne = false;
			}
			// End of Code Modification - Landing Slide
		}
	}

	return bJustLanded;
}

void CPlayerComponent::UpdateCrouchState(bool bGameplayInputBlocked)
{
	bool bWantsCrouch = !bGameplayInputBlocked && (m_inputFlags & (TInputFlags)EInputFlag::Crouch) != 0;
	if (!bWantsCrouch && m_bIsCrouching && !CanStandUp())
		bWantsCrouch = true;
	if (bWantsCrouch != m_bIsCrouching)
	{
		m_bIsCrouching = bWantsCrouch;
		if (IPhysicalEntity* pPhysEnt = m_pEntity->GetPhysics())
		{
			pe_player_dimensions playerDim;
			playerDim.bUseCapsule = 1;
			if (m_bIsCrouching) {
				playerDim.heightCollider = kPlayerCrouchingColliderHeight;
				playerDim.sizeCollider = Vec3(kPlayerCapsuleRadius, kPlayerCapsuleRadius, kPlayerCrouchingColliderHalfHeight);
				m_baseCameraHeight = 0.9f;
			} else {
				playerDim.heightCollider = kPlayerStandingColliderHeight;
				playerDim.sizeCollider = Vec3(kPlayerCapsuleRadius, kPlayerCapsuleRadius, kPlayerStandingColliderHalfHeight);
				m_baseCameraHeight = 1.75f;
			}
			pPhysEnt->SetParams(&playerDim);
		}
	}

}

// Code Modification - Crouch Headroom Safety: Test only the volume added above the crouched capsule, avoiding floor contacts while preventing stand-up interpenetration.
bool CPlayerComponent::CanStandUp() const
{
	if (!m_pEntity)
		return false;

	const float crouchingTop = kPlayerCrouchingColliderHeight + kPlayerCrouchingColliderHalfHeight + kPlayerCapsuleRadius;
	const float standingTop = kPlayerStandingColliderHeight + kPlayerStandingColliderHalfHeight + kPlayerCapsuleRadius;
	return PlayerCollisionQueries::HasVerticalExpansionSpace(*m_pEntity, kPlayerCapsuleRadius, crouchingTop, standingTop);
}
// End of Code Modification - Crouch Headroom Safety

void CPlayerComponent::UpdateDashState(float frameTime)
{
	m_humanEvadeCooldownTimer = max(0.0f, m_humanEvadeCooldownTimer - max(0.0f, frameTime));
	if (m_dashDurationTimer > 0.0f)
	{
		m_dashDurationTimer = max(0.0f, m_dashDurationTimer - frameTime);
		if (m_dashDurationTimer <= 0.0f)
		{
			// Code Modification - Neutral Camera Evade: Finish at the exact press-frame camera heading instead of leaving a partial capsule turn.
			if (m_bNeutralCameraEvade && !m_bSpinCameraEvade)
			{
				m_bodyYaw = DirectionToYaw(-m_dashDirection);
				m_pEntity->SetRotation(Quat::CreateRotationZ(m_bodyYaw));
			}
			m_bNeutralCameraEvade = false;
			m_bHumanEvadeActive = false;
			m_activeDashSpeed = m_dashSpeed;
			if (!m_bSpinCameraEvade)
				m_spinEvadeElapsed = 0.0f;
			// End of Code Modification - Neutral Camera Evade
		}
	}
	m_timeSinceLastDash += frameTime;

	// Code Modification - Independent Dash Charges: Advance both cooldowns concurrently so using one slot never pauses the other.
	m_dashCharges = 0;
	m_dashRechargeTimer = 0.0f;
	for (int dashSlot = 0; dashSlot < 2; ++dashSlot)
	{
		m_dashSlotRechargeTimers[dashSlot] = max(0.0f, m_dashSlotRechargeTimers[dashSlot] - frameTime);
		if (m_dashSlotRechargeTimers[dashSlot] <= 0.0f)
			++m_dashCharges;
		else if (m_dashRechargeTimer <= 0.0f)
			m_dashRechargeTimer = m_dashSlotRechargeTimers[dashSlot];
	}
	// End of Code Modification - Independent Dash Charges
}

// Code Modification - Double-Tap Spin Evade: Rotate the physical root through one full turn plus final camera-heading alignment.
void CPlayerComponent::UpdateSpinEvadeRotation(float frameTime)
{
	if (!m_bSpinCameraEvade)
		return;

	m_spinEvadeElapsed = min(m_spinEvadeDuration, m_spinEvadeElapsed + max(0.0f, frameTime));
	const float normalizedTime = CLAMP(m_spinEvadeElapsed / max(0.001f, m_spinEvadeDuration), 0.0f, 1.0f);
	const float easedTime = normalizedTime * normalizedTime * (3.0f - 2.0f * normalizedTime);
	m_bodyYaw = m_spinEvadeStartYaw + m_spinEvadeYawDelta * easedTime;
	m_pEntity->SetRotation(Quat::CreateRotationZ(m_bodyYaw));

	if (normalizedTime >= 1.0f)
	{
		m_bodyYaw = m_spinEvadeTargetYaw;
		m_pEntity->SetRotation(Quat::CreateRotationZ(m_bodyYaw));
		m_bSpinCameraEvade = false;
		// Future Combat Integration: Completing this double-tap 360 evade should open a special-attack follow-up window once the combat system exists.
	}
}
// End of Code Modification - Double-Tap Spin Evade

bool CPlayerComponent::UpdateStaminaState(float frameTime, bool bGameplayInputBlocked, const Vec3& inputDir)
{
	// Code Modification - Player Stamina: Sprint drains only while it produces movement and requires partial recovery after exhaustion.
	const bool bSprintRequested = !bGameplayInputBlocked && !m_bIsCrouching
		&& (m_inputFlags & (TInputFlags)EInputFlag::Sprint) != 0 && !inputDir.IsZero(0.01f);
	if (m_bSprintExhausted && m_stamina >= max(1.0f, m_maxStamina * 0.20f))
		m_bSprintExhausted = false;
	const bool bIsSprinting = bSprintRequested && !m_bSprintExhausted && m_stamina > 0.0f;
	if (bIsSprinting)
	{
		m_stamina = max(0.0f, m_stamina - max(0.0f, m_sprintStaminaDrain) * frameTime);
		m_staminaRecoveryTimer = max(0.0f, m_staminaRecoveryDelay);
		if (m_stamina <= 0.0f)
			m_bSprintExhausted = true;
	}
	else if (m_staminaRecoveryTimer > 0.0f)
		m_staminaRecoveryTimer = max(0.0f, m_staminaRecoveryTimer - frameTime);
	else
		m_stamina = min(max(1.0f, m_maxStamina), m_stamina + max(0.0f, m_staminaRecovery) * frameTime);
	// End of Code Modification - Player Stamina
	return bIsSprinting;
}

void CPlayerComponent::SubmitMovement(const Vec3& velocity)
{
	if (IPhysicalEntity* pPhysEnt = m_pEntity->GetPhysics())
	{
		// Code Modification - Player Ragdoll Safety: Locomotion commands must never drive articulated death physics.
		if (pPhysEnt->GetType() != PE_LIVING)
			return;
		// End of Code Modification - Player Ragdoll Safety
		pe_action_move actionMove;

		// Code Modification - GameSDK Living Movement: Normal locomotion never forces flying or replaces physics gravity.
		// PE_LIVING keeps its vertical velocity, detects support, follows slopes, and starts free fall from the actual contact state.
		actionMove.dir = Vec3(velocity.x, velocity.y, 0.0f);
		actionMove.iJump = 0;
		// End of Code Modification - GameSDK Living Movement

		pPhysEnt->Action(&actionMove);
	}
}

// Code Modification - Creature Push Interaction: Clamp incoming horizontal momentum so authored creature tuning cannot launch the player uncontrollably.
void CPlayerComponent::AddExternalPushVelocity(const Vec3& velocity)
{
	Vec3 horizontalVelocity(velocity.x, velocity.y, 0.0f);
	const float maxExternalSpeed = 6.0f;
	if (horizontalVelocity.GetLengthSquared2D() > square(maxExternalSpeed))
		horizontalVelocity = horizontalVelocity.GetNormalizedSafe() * maxExternalSpeed;

	m_externalPushVelocity += horizontalVelocity;
	if (m_externalPushVelocity.GetLengthSquared2D() > square(maxExternalSpeed))
		m_externalPushVelocity = m_externalPushVelocity.GetNormalizedSafe() * maxExternalSpeed;
}
// End of Code Modification - Creature Push Interaction
// End of Code Modification - Player Update Phases

// Code Modification - Player Update Refactor: Keep the established physics, movement, camera, and debug order in one explicit frame pipeline.
void CPlayerComponent::UpdatePlayer(float frameTime)
{
	const bool bJustLanded = UpdateGroundState(frameTime);
	// Code Modification - Contextual Lantern Pulse: Advance the beam envelope before commands so a same-frame attack can become a pulse reliably.
	UpdateLanternState(frameTime);
	// End of Code Modification - Contextual Lantern Pulse
	// Code Modification - Player Ragdoll Ownership: Articulated physics owns position and rotation completely; gameplay may still update the spectator camera.
	if (m_pCombatantComponent)
	{
		const GameCombat::ECombatAction combatAction = m_pCombatantComponent->GetAction();
		if (combatAction == GameCombat::ECombatAction::Ragdoll || combatAction == GameCombat::ECombatAction::Defeated)
		{
			m_inputFlags = 0;
			m_gamepadMoveInput = ZERO;
			m_smoothedMoveVelocity = ZERO;
			m_externalPushVelocity = ZERO;
			UpdateCamera(frameTime, 0.0f, true);
			UpdateLanternLight();
			m_mouseDeltaRotation = ZERO;
			return;
		}
	}
	// End of Code Modification - Player Ragdoll Ownership

	bool bConsoleOpen = (gEnv->pConsole && gEnv->pConsole->IsOpened());
	const bool bDeathReaction = m_pCombatantComponent
		&& m_pCombatantComponent->GetAction() == GameCombat::ECombatAction::DeathReaction;
	const bool bDeviceCommandsBlocked = bConsoleOpen || IsGameplayInputBlocked() || bDeathReaction;
	// Code Modification - Charged Attack Input: Accumulate only while gameplay owns input; interruption discards a latent release command.
	if (m_bHeavyAttackHeld && !bDeviceCommandsBlocked)
		m_heavyAttackHoldTime = min(1.20f, m_heavyAttackHoldTime + max(0.0f, frameTime));
	else if (bDeviceCommandsBlocked)
	{
		m_bHeavyAttackHeld = false;
		m_heavyAttackHoldTime = 0.0f;
		m_pendingHeavyChargeRatio = 0.0f;
	}
	// End of Code Modification - Charged Attack Input
	ProcessPlayerCommands(bDeviceCommandsBlocked);
	// Code Modification - Combat Locomotion Ownership: Full-body reactions consume locomotion locally while grab-escape input remains available through its dedicated action.
	const GameCombat::ECombatAction combatAction = m_pCombatantComponent ? m_pCombatantComponent->GetAction() : GameCombat::ECombatAction::None;
	const bool bCombatMovementLocked = GameCombat::BlocksPlayerLocomotion(combatAction);
	const bool bGameplayInputBlocked = bDeviceCommandsBlocked || bCombatMovementLocked;
	// End of Code Modification - Combat Locomotion Ownership

	UpdateCrouchState(bGameplayInputBlocked);

	// Code Modification - Xbox Controller Input: Merge keyboard and radial analog input before converting it through the rendered camera basis.
	const Vec2 movementInput = bGameplayInputBlocked ? Vec2(0.0f, 0.0f) : GetMovementInput();
	const float movementInputMagnitude = min(1.0f, movementInput.GetLength());
	Vec3 inputDir = m_cameraBasis.movementForward * movementInput.y + m_cameraBasis.movementRight * movementInput.x;
	// End of Code Modification - Xbox Controller Input
	if (!inputDir.IsZero(0.01f))
	{
		// Code Modification - Reference Debug Arrows: Smooth only the visual direction so staggered key-release events cannot create a one-frame snap.
		const Vec3 targetDebugDirection = inputDir.GetNormalizedSafe(m_lastRequestedMovementDirection);
		const float smoothedDebugYaw = SmoothYaw(DirectionToYaw(m_lastRequestedMovementDirection),
			DirectionToYaw(targetDebugDirection), 14.0f, frameTime);
		m_lastRequestedMovementDirection = Vec3(-sinf(smoothedDebugYaw), cosf(smoothedDebugYaw), 0.0f);
		// End of Code Modification - Reference Debug Arrows
	}

	const bool bAimRequested = !bGameplayInputBlocked
		&& (((m_inputFlags & (TInputFlags)EInputFlag::Aim) != 0) || m_bGamepadAim);
	Vec3 desiredFacingDirection = inputDir;
	// Code Modification - Lock-Orbit Body Facing: A locked target owns body orientation while movement remains camera-relative, producing true lateral orbiting with A and D.
	Vec3 facingLockPosition;
	if (GetLockTargetPosition(facingLockPosition))
		desiredFacingDirection = facingLockPosition - m_pEntity->GetWorldPos();
	// Code Modification - First-Person Body Facing: First person is permanent camera-facing strafe even when the explicit aim input is not held.
	else if (m_bFirstPerson || bAimRequested)
		desiredFacingDirection = m_cameraBasis.movementForward;
	// End of Code Modification - First-Person Body Facing
	// End of Code Modification - Lock-Orbit Body Facing
	// Code Modification - Neutral Camera Evade: Turn toward the captured camera heading while the locked evade moves backward from it.
	if (m_bNeutralCameraEvade && m_dashDurationTimer > 0.0f
		&& m_lockedTargetId == INVALID_ENTITYID && !m_bLockedToWorldPoint)
	{
		desiredFacingDirection = -m_dashDirection;
	}
	// End of Code Modification - Neutral Camera Evade

	// Code Modification - Player MotionTurn: Preserve the requested angular error before code-driven facing consumes it so Mannequin can select and parameterize the authored step turn.
	float requestedTurnAngle = 0.0f;
	const bool bAllowTurnInPlace = (bAimRequested || m_bFirstPerson
		|| m_lockedTargetId != INVALID_ENTITYID || m_bLockedToWorldPoint)
		&& m_dashDurationTimer <= 0.0f;
	if (!desiredFacingDirection.IsZero(0.01f))
	{
		desiredFacingDirection.z = 0.0f;
		desiredFacingDirection.NormalizeSafe();
		const float desiredBodyYaw = DirectionToYaw(desiredFacingDirection);
		requestedTurnAngle = desiredBodyYaw - m_bodyYaw;
		while (requestedTurnAngle > gf_PI) requestedTurnAngle -= gf_PI2;
		while (requestedTurnAngle < -gf_PI) requestedTurnAngle += gf_PI2;
		// Code Modification - MotionTurn Direction Lock: Crossing the rear hemisphere must not flip an active right turn into a left turn, or vice versa, for one frame.
		if (m_motionTurnDirection != 0.0f && requestedTurnAngle * m_motionTurnDirection < 0.0f
			&& fabs_tpl(requestedTurnAngle) > gf_PI * 0.5f)
		{
			requestedTurnAngle = m_motionTurnDirection * gf_PI;
		}
		// End of Code Modification - MotionTurn Direction Lock

		// Stationary aiming must accumulate angular error instead of continuously consuming it with code yaw; MotionTurn then owns the authored step and its root rotation.
		const bool bAnimationOwnsStationaryTurn = bAllowTurnInPlace && m_bAnimationGrounded
			&& inputDir.IsZero(0.01f);
		// Code Modification - Recovery Prayer Facing Lock: Camera-relative input may request Leave, but it must not rotate the entity before the configured movement-release point hands control back to locomotion.
		const bool bRecoveryPrayerOwnsFacing = IsRecoveryPrayerMovementLocked();
		if (!bAnimationOwnsStationaryTurn && !bRecoveryPrayerOwnsFacing)
		{
			m_bodyYaw = SmoothYaw(m_bodyYaw, desiredBodyYaw, m_characterTurnSpeed, frameTime);
			m_pEntity->SetRotation(Quat::CreateRotationZ(m_bodyYaw));
		}
		// End of Code Modification - Recovery Prayer Facing Lock
	}
	// End of Code Modification - Player MotionTurn
	UpdateSpinEvadeRotation(frameTime);
	// End of Code Modification - NieR Camera

	Vec3 desiredVelocity = ZERO;
	if (!inputDir.IsZero(0.01f))
	{
		// Code Modification - GameSDK Living Movement: Submit horizontal intent and let PE_LIVING resolve ramps and ledges.
		// Pre-projecting onto the slope injected upward/downward requested velocity, which could force flying at ramp crests.
		desiredVelocity = Vec3(inputDir.x, inputDir.y, 0.0f).GetNormalizedSafe() * movementInputMagnitude;
		// End of Code Modification - GameSDK Living Movement
	}

	UpdateDashState(frameTime);

	const bool bIsSprinting = UpdateStaminaState(frameTime, bGameplayInputBlocked, inputDir)
		&& m_recoverySprintLockTimer <= 0.0f;

	float speedMultiplier = 1.0f;
	if (m_bIsCrouching) speedMultiplier = CLAMP(g_playerCrouchSpeedMultiplier, 0.0f, 1.5f);
	else if (bIsSprinting) speedMultiplier = m_sprintMultiplier;

	// Code Modification - Lantern Movement Burden: Yui remains mobile while aiming, but the penalty degrades smoothly from 45 to 60 percent between 95 and 20 percent HP.
	if (bAimRequested && m_lightEquipment != EPlayerLightEquipment::NoLantern
		&& m_lightEquipment != EPlayerLightEquipment::EmanatingLight)
	{
		const float healthRatio = m_pCombatantComponent ? m_pCombatantComponent->GetHealthRatio() : 1.0f;
		const float lowHealthAlpha = CLAMP((0.95f - healthRatio) / 0.75f, 0.0f, 1.0f);
		const float penalty = PlayerTuning::g_playerLanternMovePenaltyHealthy
			+ lowHealthAlpha * (PlayerTuning::g_playerLanternMovePenaltyLowHealth - PlayerTuning::g_playerLanternMovePenaltyHealthy);
		speedMultiplier *= 1.0f - CLAMP(penalty, 0.0f, 0.9f);
	}
	// End of Code Modification - Lantern Movement Burden

	// Code Modification - Reference Movement Feel: Port the prototype's exponential acceleration and deceleration instead of applying full speed instantly.
	// Code Modification - Global Movement Speed: Apply the shared scale after the state multiplier so crouch remains slower and sprint remains faster at every tested global value.
	// Code Modification - Movement Speed Skill: Earned mobility multiplies the current developer-tuned baseline rather than replacing it.
	desiredVelocity *= m_moveSpeed * speedMultiplier * CLAMP(g_playerMovementSpeedScale, 0.0f, 1.10f)
		* m_movementSpeedSkillMultiplier;
	// End of Code Modification - Movement Speed Skill
	// End of Code Modification - Global Movement Speed
	const bool bHasMovementInput = desiredVelocity.GetLengthSquared2D() > 0.01f;
	UpdateRecoveryPrayer(frameTime, bGameplayInputBlocked, bHasMovementInput);
	if (IsRecoveryPrayerMovementLocked())
		desiredVelocity = ZERO;
	float movementResponse = 0.0f;
	if (m_bIsGrounded)
		movementResponse = bHasMovementInput ? (speedMultiplier > 1.0f ? 7.4f : 6.2f) : 5.0f;
	else
		movementResponse = (bHasMovementInput ? 3.5f : 2.6f) * CLAMP(m_airControl, 0.0f, 1.0f);
	m_smoothedMoveVelocity += (desiredVelocity - m_smoothedMoveVelocity) * ExpSmoothingAlpha(movementResponse, frameTime);

	if (m_dashDurationTimer > 0.0f)
	{
		// Code Modification - Neutral Camera Evade: Camera rotation can never steer a neutral evade after activation.
		if (!m_bNeutralCameraEvade && !inputDir.IsZero(0.01f))
		{
			m_dashDirection = Vec3(inputDir.x, inputDir.y, 0.0f).GetNormalizedSafe(m_dashDirection);
		}
		// End of Code Modification - Neutral Camera Evade
	}
	Vec3 velocity = m_dashDurationTimer > 0.0f ? m_dashDirection * m_activeDashSpeed : m_smoothedMoveVelocity;
	// End of Code Modification - Reference Movement Feel

	// Code Modification - Landing Slide: Retain meaningful takeoff velocity and smoothly ease landing inertia to zero.
	if (!m_bAnimationGrounded)
	{
		if (velocity.GetLengthSquared2D() > 0.01f)
		{
			m_lastAirborneMoveVelocity = Vec3(velocity.x, velocity.y, 0.0f);
		}
	}
	else if (bJustLanded && m_landingSlideDuration <= 0.0f)
	{
		m_landingSlideTimer = 0.0f;
	}

	if (m_bAnimationGrounded && m_landingSlideTimer > 0.0f && m_dashDurationTimer <= 0.0f)
	{
		const float normalizedTime = CLAMP(m_landingSlideTimer / max(0.001f, m_landingSlideDuration), 0.0f, 1.0f);
		const float smoothWeight = normalizedTime * normalizedTime * (3.0f - 2.0f * normalizedTime);
		const bool bHasRequestedMovement = velocity.GetLengthSquared2D() > 0.01f;
		const bool bReversingDirection = bHasRequestedMovement && m_landingSlideVelocity.dot(velocity) < 0.0f;

		if (bReversingDirection)
		{
			m_landingSlideTimer = 0.0f;
		}
		else if (!bHasRequestedMovement)
		{
			velocity = m_landingSlideVelocity * smoothWeight;
		}
		else if (m_landingSlideVelocity.GetLengthSquared2D() > velocity.GetLengthSquared2D())
		{
			velocity = velocity * (1.0f - smoothWeight) + m_landingSlideVelocity * smoothWeight;
		}

		m_landingSlideTimer = max(0.0f, m_landingSlideTimer - frameTime);
	}

	if (m_bAnimationGrounded && !bJustLanded && m_landingSlideTimer <= 0.0f)
	{
		m_lastAirborneMoveVelocity = Vec3(velocity.x, velocity.y, 0.0f);
		if (m_dashDurationTimer <= 0.0f && !m_bDashWasAirborne)
			m_bDashAwaitingAirborne = false;
	}
	// End of Code Modification - Landing Slide

	float currentSpeed = velocity.GetLength2D();
	// Code Modification - Reference Debug Arrows: Match the HTML's speed-driven facing-arrow length with frame-rate-independent damping.
	const float speedRatio = CLAMP(currentSpeed / 13.5f, 0.0f, 1.0f);
	const float targetFacingLength = 0.62f + (3.55f - 0.62f) * speedRatio;
	m_debugFacingLength += (targetFacingLength - m_debugFacingLength) * ExpSmoothingAlpha(6.0f, frameTime);
	// End of Code Modification - Reference Debug Arrows
	float targetBobBlend = (currentSpeed > 0.1f && m_bAnimationGrounded && m_dashDurationTimer <= 0.0f) ? 1.0f : 0.0f;
	m_bobBlend += (targetBobBlend - m_bobBlend) * 8.0f * frameTime;

	if (m_bobBlend > 0.01f)
		m_bobTimer = fmodf(m_bobTimer + frameTime * (bIsSprinting ? 15.0f : 10.0f), 3.14159f * 2.0f);

	// The reference keeps camera framing stable; movement bob belongs to future animation/model work, not the gameplay camera.
	float bobOffset = 0.0f;

	// Code Modification - Player Root Motion: Code velocity selects the blendspace in both modes; mode one replaces only physical displacement with the animation-authored delta.
	// Code Modification - Player Hand Lantern Aim Pose: Feed the same world target used by camera/lock logic into Mannequin's procedural AimPose every frame.
	const Vec3 aimTarget = (m_lockedTargetId != INVALID_ENTITYID || m_bLockedToWorldPoint)
		? facingLockPosition
		: m_cameraWorldPosition + m_cameraBasis.gameplayAimForward * 30.0f;
	// Code Modification - Player Animation Debug: Cache exactly what is about to be submitted rather than reconstructing approximate values in rendering code.
	m_animationDebugAimTarget = aimTarget;
	// End of Code Modification - Player Animation Debug
	const EPlayerAnimationMovementMode movementModeBeforeAnimation = GetAnimationMovementMode();
	// Code Modification - Player Move2Idle Transition: Dash remains a movement request so releasing WASD during its authored burst cannot trigger a stop fragment prematurely.
	const GameCombat::ECombatAction combatActionBeforeAnimation = m_pCombatantComponent
		? m_pCombatantComponent->GetAction() : GameCombat::ECombatAction::None;
	const bool bAttackPushReaction = combatActionBeforeAnimation == GameCombat::ECombatAction::AttackPushReaction;
	const bool bInjuredFallTransition = combatActionBeforeAnimation == GameCombat::ECombatAction::InjuredFallTransition;
	const bool bGroundVulnerable = combatActionBeforeAnimation == GameCombat::ECombatAction::InjuredSupine
		|| combatActionBeforeAnimation == GameCombat::ECombatAction::InjuredProne;
	// Code Modification - Attack Push Animation: Physical displacement remains external velocity, while Mannequin receives the same direction through a dedicated replaceable fragment.
	const Vec3 animationVelocity = (bAttackPushReaction || bInjuredFallTransition) ? velocity + m_externalPushVelocity
		: (bGroundVulnerable ? velocity * 0.18f : velocity);
	const bool bAnimationMovementRequested = bAttackPushReaction || bInjuredFallTransition || bGroundVulnerable || bHasMovementInput || m_dashDurationTimer > 0.0f;
	const QuatT animationMovement = UpdatePlayerAnimation(frameTime, animationVelocity, bAnimationMovementRequested, requestedTurnAngle,
		bAllowTurnInPlace, bAimRequested, aimTarget, movementModeBeforeAnimation);
	// End of Code Modification - Attack Push Animation
	// End of Code Modification - Player Move2Idle Transition
	// End of Code Modification - Player Hand Lantern Aim Pose
	const EPlayerAnimationMovementMode activeMovementMode = GetAnimationMovementMode();
	const float extractedAnimationYaw = animationMovement.q.GetRotZ();
	// Code Modification - MotionTurn Direction Lock: Hold the selected blendspace side for the lifetime of one authored step and release it only after returning to Idle/Move.
	if (m_pPlayerAnimation && m_pPlayerAnimation->IsTurningInPlace())
	{
		if (m_motionTurnDirection == 0.0f && fabs_tpl(requestedTurnAngle) > 0.001f)
			m_motionTurnDirection = requestedTurnAngle > 0.0f ? 1.0f : -1.0f;
	}
	else
	{
		m_motionTurnDirection = 0.0f;
	}
	// End of Code Modification - MotionTurn Direction Lock
	// Code Modification - Authored Root-Motion States: MotionTurn and the complete Move2Idle-to-Move visual handoff own their root curves even if an editor-time procedural parameter was unavailable during early Sandbox asset scanning.
	const bool bAuthoredRootMotionState = m_pPlayerAnimation
		&& (m_pPlayerAnimation->IsTurningInPlace() || m_pPlayerAnimation->IsMoveToIdleActive()
			|| m_pPlayerAnimation->IsMoveToIdleRestartBlendActive()
			// Code Modification - Per-Attack Root Motion: Only authored combo slots marked by the combat contract replace code displacement.
			|| (m_pCombatantComponent && m_pCombatantComponent->CurrentAttackUsesRootMotion()));
			// End of Code Modification - Per-Attack Root Motion
	if ((activeMovementMode == EPlayerAnimationMovementMode::RootMotion || bAuthoredRootMotionState)
		&& m_pPlayerAnimation && frameTime > 0.0001f)
	{
		const Quat entityRotation = m_pEntity->GetWorldRotation();
		const Vec3 animationWorldDelta = entityRotation * animationMovement.t;
		velocity = animationWorldDelta / frameTime;

		// Code Modification - Recovery Prayer Facing Lock: Even global root-motion mode must not leak incidental prayer-root yaw into the entity while only the camera is allowed to orbit.
		if (!IsRecoveryPrayerMovementLocked())
		{
			// Root-authored yaw is normally identity in locomotion blendspaces, but preserving it allows future attacks and authored turns to control facing in this mode.
			m_bodyYaw += extractedAnimationYaw;
			while (m_bodyYaw > gf_PI) m_bodyYaw -= gf_PI2;
			while (m_bodyYaw < -gf_PI) m_bodyYaw += gf_PI2;
			m_pEntity->SetRotation(Quat::CreateRotationZ(m_bodyYaw));
		}
		// End of Code Modification - Recovery Prayer Facing Lock
	}
	// End of Code Modification - Authored Root-Motion States
	// Code Modification - Code-Driven MotionTurn: When the Mannequin dropdown selects Code Driven, consume TurnAngle at the same rate used to scale the authored footwork.
	else if (m_pPlayerAnimation && m_pPlayerAnimation->IsTurningInPlace() && frameTime > 0.0001f)
	{
		const float targetBodyYaw = m_bodyYaw + requestedTurnAngle;
		const float turnSpeedBias = CalculateMotionTurnSpeedBias(fabs_tpl(requestedTurnAngle));
		m_bodyYaw = MoveYawAtSpeed(m_bodyYaw, targetBodyYaw,
			DEG2RAD(max(1.0f, g_playerMotionTurnCodeYawSpeed)) * turnSpeedBias, frameTime);
		m_pEntity->SetRotation(Quat::CreateRotationZ(m_bodyYaw));
	}
	// End of Code Modification - Code-Driven MotionTurn
	// Code Modification - Combat Movement Gate: Grabs, knockdowns, stuns, and defeat suspend authored locomotion while combat timers continue updating.
	if (m_pCombatantComponent)
	{
		const GameCombat::ECombatAction action = m_pCombatantComponent->GetAction();
		if (GameCombat::StopsPlayerDisplacement(action))
			velocity = ZERO;
		else if (action == GameCombat::ECombatAction::InjuredSupine || action == GameCombat::ECombatAction::InjuredProne)
			velocity *= 0.18f;
	}
	// Code Modification - Recovery Prayer Movement Lock: The stationary recovery commitment overrides residual acceleration and external locomotion only while the prayer is held.
	if (IsRecoveryPrayerMovementLocked())
		velocity = ZERO;
	else if (m_recoveryExitSpeedBlend < 1.0f)
		velocity *= CLAMP(m_recoveryExitSpeedBlend, 0.0f, 1.0f);
	// End of Code Modification - Recovery Prayer Movement Lock
	// End of Code Modification - Combat Movement Gate
	// Code Modification - Creature Push Interaction: Apply external momentum after code/root-motion resolution, then dissipate it smoothly through PE_LIVING.
	velocity += m_externalPushVelocity;
	m_externalPushVelocity *= expf(-8.0f * max(0.0f, frameTime));
	if (m_externalPushVelocity.GetLengthSquared2D() < 0.0001f)
		m_externalPushVelocity = ZERO;
	// End of Code Modification - Creature Push Interaction
	SubmitMovement(velocity);
	// End of Code Modification - Player Root Motion

	// Code Modification - Post-Animation Camera Ordering: Build the attached camera from the Entity's final yaw so MotionTurn cannot rotate an already-resolved local camera transform.
	// This remains the single camera update for the frame, preserving the original collision-query cost and mouse-delta consumption.
	UpdateCamera(frameTime, bobOffset, bGameplayInputBlocked);
	UpdateLanternLight();
	m_mouseDeltaRotation = ZERO;
	// End of Code Modification - Post-Animation Camera Ordering

	if (g_playerCameraDebug || g_playerAnimationDebug)
		DrawPlayerDebugGeometry();
}
// End of Code Modification - Player Update Refactor

void CPlayerComponent::Revive()
{
	// Code Modification - Player Ragdoll Ownership: Revive explicitly returns input ownership before rebuilding the living controller.
	ClearGameplayInputBlocks();
	// End of Code Modification - Player Ragdoll Ownership
	// Code Modification - Animation Movement Ownership Reset: Procedural clips may be interrupted by Sandbox before OnExit can release Root Motion.
	// A new spawn must start from the configured movement mode, otherwise a stale request replaces valid WASD velocity with zero movement from an old pose.
	m_animationMovementModeRequests.clear();
	m_nextAnimationMovementModeRequestId = 1;
	// End of Code Modification - Animation Movement Ownership Reset
	// Code Modification - Landing Slide: Clear transient movement so respawning cannot reuse momentum from the previous life.
	m_lastAirborneMoveVelocity = ZERO;
	m_smoothedMoveVelocity = ZERO;
	// Code Modification - Creature Push Interaction: Respawning cannot inherit momentum from a previous collision.
	m_externalPushVelocity = ZERO;
	// End of Code Modification - Creature Push Interaction
	// Code Modification - Xbox Controller Input: Respawn cannot inherit a stale stick sample from the previous physicalization.
	m_gamepadMoveInput = ZERO;
	m_gamepadLookInput = ZERO;
	m_bGamepadAim = false;
	// End of Code Modification - Xbox Controller Input
	m_stamina = max(1.0f, m_maxStamina);
	m_staminaRecoveryTimer = 0.0f;
	m_bSprintExhausted = false;
	// Code Modification - Recovery Prayer Respawn Reset: A new living controller cannot inherit a prayer phase, delayed sprint, or partial exit-speed penalty from the previous life.
	m_recoveryPreparation = 0.0f;
	m_recoveryPrayerPhaseElapsed = 0.0f;
	m_recoveryExitSpeedBlend = 1.0f;
	m_recoverySprintLockTimer = 0.0f;
	m_recoveryPrayerPhase = EPlayerRecoveryPrayerPhase::Inactive;
	m_bRecoveryPrayerActive = false;
	// End of Code Modification - Recovery Prayer Respawn Reset
	m_dashSlotRechargeTimers[0] = 0.0f;
	m_dashSlotRechargeTimers[1] = 0.0f;
	m_dashSlotRechargeDurations[0] = max(0.05f, g_playerDashRecharge);
	m_dashSlotRechargeDurations[1] = max(0.05f, g_playerDashRecharge);
	m_nextDashSlot = 0;
	m_dashCharges = 2;
	m_dashRechargeTimer = 0.0f;
	m_activeDashSpeed = m_dashSpeed;
	m_humanEvadeCooldownTimer = 0.0f;
	m_bHumanEvadeActive = false;
	m_bNeutralCameraEvade = false;
	m_bLastDashWasNeutralEvade = false;
	m_bSpinCameraEvade = false;
	m_spinEvadeElapsed = 0.0f;
	m_spinEvadeDuration = 0.0f;
	m_spinEvadeStartYaw = 0.0f;
	m_spinEvadeTargetYaw = 0.0f;
	m_spinEvadeYawDelta = 0.0f;
	m_landingSlideVelocity = ZERO;
	m_landingSlideTimer = 0.0f;
	m_landingSlideDuration = 0.0f;
	m_bDashAwaitingAirborne = false;
	m_bDashWasAirborne = false;
	// Code Modification - Ramp Ground Contact Hysteresis: Respawn starts without stale support or jump-suppression timers.
	m_groundContactGraceTimer = 0.0f;
	m_jumpGroundGraceSuppressionTimer = 0.0f;
	m_bAnimationGrounded = false;
	// End of Code Modification - Ramp Ground Contact Hysteresis
	// Code Modification - Lantern Pulse Reset: Restore the light pulse on respawn.
	m_lanternActivationBlend = 0.0f;
	m_lanternPulseTimer = 0.0f;
	m_lanternPulseCooldownTimer = 0.0f;
	m_lanternPulseCooldownDuration = max(0.05f, g_playerLanternPulseCooldown);
	// End of Code Modification - Lantern Pulse Reset
	// End of Code Modification - Landing Slide

	// Code Modification - NieR Camera: Reset transient orbit state so the respawn position starts with a fresh camera pivot.
	ClearLockTarget();
	m_bCameraInitialized = false;
	m_cameraBoomLength = 0.0f;
	m_bCameraCollisionRecovering = false;
	m_cameraCollisionRecoverySpeed = 0.0f;
	m_cameraBasis = PlayerCamera::SCameraBasis();
	m_bExternalCameraViewActive = false;
	m_bExternalCameraFollowing = false;
	m_externalMovementForwardSmoothed = Vec3(0.0f, 1.0f, 0.0f);
	m_bExternalMovementBasisInitialized = false;
	m_bManualSplineHandoffTargetValid = false;
	m_manualSplineHandoffMouseYawOffset = 0.0f;
	m_lastRequestedMovementDirection = Vec3(0.0f, 1.0f, 0.0f);
	m_debugFacingLength = 0.62f;
	m_bodyYaw = 0.0f;
	m_motionTurnDirection = 0.0f;
	// End of Code Modification - NieR Camera

	// Code Modification - Terrain-Resolved Player Spawn: Sandbox Game Mode can retain an invalid editor entity transform, so only explicit spawn points own X/Y.
	// The final Z always comes from terrain elevation; static objects and physical entities must never lift or redirect the fallback spawn.
	QuatT spawnTransform(m_initialSpawnTransform.q,
		Vec3(GameConfig::DefaultPlayerSpawnX, GameConfig::DefaultPlayerSpawnY, 0.0f));
	CPlayerSpawnPointComponent::FindBestSpawn(spawnTransform);
	if (gEnv && gEnv->p3DEngine)
		spawnTransform.t.z = gEnv->p3DEngine->GetTerrainElevation(spawnTransform.t.x, spawnTransform.t.y);
	m_pEntity->SetPos(spawnTransform.t);
	m_pEntity->SetRotation(spawnTransform.q);
	m_bodyYaw = spawnTransform.q.GetRotZ();
	// End of Code Modification - Terrain-Resolved Player Spawn

	pe_player_dimensions playerDim;
	playerDim.heightPivot = 0.0f;
	playerDim.heightCollider = kPlayerStandingColliderHeight;
	playerDim.sizeCollider = Vec3(kPlayerCapsuleRadius, kPlayerCapsuleRadius, kPlayerStandingColliderHalfHeight);
	playerDim.bUseCapsule = 1;
	// Code Modification - GameSDK Living Controller: Initial physicalization uses no vertical unprojection allowance.
	// A large value can repeatedly lift a capsule away from a ramp edge and visually delay free fall.
	playerDim.maxUnproj = 0.0f;
	// End of Code Modification - GameSDK Living Controller
	playerDim.groundContactEps = 0.025f;
	playerDim.headRadius = 0.0f;
	playerDim.heightEye = 0.0f;

	pe_player_dynamics playerDyn;
	// Code Modification - GameSDK Living Dynamics: Use the proven BasicActor controller coefficients and scalar gravity convention.
	playerDyn.mass = 120.0f;
	playerDyn.kInertia = 10.0f;
	playerDyn.kInertiaAccel = 11.0f;
	playerDyn.kAirControl = 0.9f;
	playerDyn.kAirResistance = 0.2f;
	playerDyn.gravity.z = 9.81f;
	// End of Code Modification - GameSDK Living Dynamics
	playerDyn.bActive = 1;
	// Code Modification - Living Controller Stability: Preserve GameSDK climb behavior while reserving automatic sliding for extreme slopes.
	const float steepSlopeAngle = g_playerSteepSlopeSlide != 0
		? CLAMP(g_playerSteepSlopeAngle, 1.0f, 90.0f)
		: 90.0f;
	playerDyn.maxClimbAngle = 50.0f;
	playerDyn.minSlideAngle = steepSlopeAngle;
	playerDyn.maxJumpAngle  = 50.0f;
	playerDyn.minFallAngle  = steepSlopeAngle;
	// End of Code Modification - Living Controller Stability
	playerDyn.maxVelGround  = 16.0f;
	playerDyn.collTypes = ent_static | ent_terrain | ent_rigid | ent_sleeping_rigid | ent_living;

	SEntityPhysicalizeParams physParams;
	physParams.type = PE_LIVING;
	physParams.nSlot = 0;
	physParams.pPlayerDimensions = &playerDim;
	physParams.pPlayerDynamics = &playerDyn;

	m_pEntity->Physicalize(physParams);
}

void CPlayerComponent::ExecuteDash()
{
	// Code Modification - Human Evade Before Mother: Early Yui performs a short grounded committed step, not a charge-based divine dash.
	const bool canUseTrueDash = m_pProgressionComponent && m_pProgressionComponent->CanUseTrueDash();
	if (!canUseTrueDash)
	{
		if (m_humanEvadeCooldownTimer > 0.0f || m_dashDurationTimer > 0.0f || m_bIsCrouching
			|| !m_bAnimationGrounded || IsGameplayInputBlocked())
			return;
		if (m_pCombatantComponent && !m_pCombatantComponent->TryEvade())
			return;
		const Vec2 evadeInput = GetMovementInput();
		m_bNeutralCameraEvade = evadeInput.GetLengthSquared() < 0.01f;
		Vec3 direction = m_bNeutralCameraEvade
			? -m_cameraBasis.movementForward
			: m_cameraBasis.movementForward * evadeInput.y + m_cameraBasis.movementRight * evadeInput.x;
		m_dashDirection = direction.GetNormalizedSafe(-m_cameraBasis.movementForward);
		m_dashDirection.z = 0.0f;
		m_activeDashSpeed = 5.6f;
		m_dashDurationTimer = 0.22f;
		m_humanEvadeCooldownTimer = 0.85f;
		m_bHumanEvadeActive = true;
		m_bSpinCameraEvade = false;
		m_bLastDashWasNeutralEvade = false;
		m_timeSinceLastDash = 0.0f;
		return;
	}
	// End of Code Modification - Human Evade Before Mother

	int dashSlot = -1;
	for (int offset = 0; offset < 2; ++offset)
	{
		const int candidateSlot = (m_nextDashSlot + offset) % 2;
		if (m_dashSlotRechargeTimers[candidateSlot] <= 0.0f)
		{
			dashSlot = candidateSlot;
			break;
		}
	}

	if (dashSlot >= 0 && !m_bIsCrouching && !IsGameplayInputBlocked())
	{
		const bool canUseAirDash = m_pProgressionComponent && m_pProgressionComponent->CanUseAirDash();
		if ((!m_bAllowAirDash || !canUseAirDash) && !m_bAnimationGrounded) return;

		// Code Modification - Double-Tap Spin Evade: Classify the press before resetting the shared dash interval timer.
		const Vec2 dashInput = GetMovementInput();
		const bool bNeutralEvade = dashInput.GetLengthSquared() < 0.01f;
		// Code Modification - Directional Aerial Dash: An ordinary jump cannot become a free neutral evade; rejected presses do not consume a dash slot.
		// Future Combat Integration: A verified incoming-attack telegraph may authorize a neutral aerial evade once threat prediction exists.
		if (!m_bAnimationGrounded && bNeutralEvade)
			return;
		// End of Code Modification - Directional Aerial Dash
		// Code Modification - Transactional Player Evade: Commit combat invulnerability only after every movement-side dash validation succeeds.
		if (m_pCombatantComponent && !m_pCombatantComponent->TryEvade())
			return;
		// End of Code Modification - Transactional Player Evade
		const bool bTriggerSpinEvade = bNeutralEvade && m_bLastDashWasNeutralEvade
			&& m_timeSinceLastDash <= max(0.01f, g_playerEvadeDoubleTapWindow);
		m_bLastDashWasNeutralEvade = bNeutralEvade;
		// End of Code Modification - Double-Tap Spin Evade

		m_dashDurationTimer = max(0.01f, g_playerDashDuration);
		m_activeDashSpeed = m_dashSpeed;
		// Code Modification - Independent Dash Charges: Consume only the selected slot and leave the other timer untouched.
		m_dashSlotRechargeDurations[dashSlot] = max(0.05f, g_playerDashRecharge);
		m_dashSlotRechargeTimers[dashSlot] = m_dashSlotRechargeDurations[dashSlot];
		m_nextDashSlot = (dashSlot + 1) % 2;
		// End of Code Modification - Independent Dash Charges

		// Code Modification - Landing Slide: Track whether this dash becomes airborne so it can receive stronger landing inertia.
		m_bDashAwaitingAirborne = true;
		m_bDashWasAirborne = !m_bAnimationGrounded;
		// End of Code Modification - Landing Slide

		m_timeSinceLastDash = 0.0f;

		// Code Modification - Gamepad Dash Feedback: A short native low/high motor pulse confirms dash activation without requiring a scripted force-feedback asset.
		if (g_playerGamepadRumble && gEnv && gEnv->pInput)
		{
			gEnv->pInput->ForceFeedbackEvent(SFFOutputEvent(
				eIDT_Gamepad, eFF_Rumble_Basic, SFFTriggerOutputData::Initial::Default, 0.12f, 0.28f, 0.45f));
		}
		// End of Code Modification - Gamepad Dash Feedback

		// Code Modification - Neutral Camera Evade: Directional input produces a dash; no input captures a camera-relative backward evade.
		m_bNeutralCameraEvade = bNeutralEvade;
		Vec3 dir;
		if (m_bNeutralCameraEvade)
		{
			// Capture once so mouse movement during the evade cannot curve its trajectory or final facing.
			dir = -m_cameraBasis.movementForward;
		}
		else
		{
			dir = m_cameraBasis.movementForward * dashInput.y + m_cameraBasis.movementRight * dashInput.x;
		}

		m_dashDirection = dir.GetNormalizedSafe(Vec3(0.0f, -1.0f, 0.0f));
		m_dashDirection.z = 0.0f;
		// End of Code Modification - Neutral Camera Evade

		// Code Modification - Double-Tap Spin Evade: Add one complete turn in the shortest rotational direction, then align exactly with camera-forward.
		m_bSpinCameraEvade = bTriggerSpinEvade;
		m_spinEvadeElapsed = 0.0f;
		// Code Modification - Spin Evade Timing: Rotation lasts twenty percent longer without extending dash movement or distance.
		m_spinEvadeDuration = m_dashDurationTimer * 1.20f;
		// End of Code Modification - Spin Evade Timing
		if (m_bSpinCameraEvade)
		{
			m_spinEvadeStartYaw = m_bodyYaw;
			m_spinEvadeTargetYaw = DirectionToYaw(-m_dashDirection);
			float alignmentDelta = m_spinEvadeTargetYaw - m_spinEvadeStartYaw;
			while (alignmentDelta > gf_PI) alignmentDelta -= gf_PI2;
			while (alignmentDelta < -gf_PI) alignmentDelta += gf_PI2;
			const float fullTurn = alignmentDelta < 0.0f ? -gf_PI2 : gf_PI2;
			m_spinEvadeYawDelta = fullTurn + alignmentDelta;
		}
		else
		{
			m_spinEvadeStartYaw = m_bodyYaw;
			m_spinEvadeTargetYaw = m_bodyYaw;
			m_spinEvadeYawDelta = 0.0f;
		}
		// End of Code Modification - Double-Tap Spin Evade

		// ProcessEvent applies the configured divine-dash velocity for the full window; an additive press-frame impulse would exceed the reference speed.
	}
}
