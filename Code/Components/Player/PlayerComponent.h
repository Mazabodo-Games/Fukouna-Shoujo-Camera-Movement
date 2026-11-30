#pragma once

#include <CryEntitySystem/IEntityComponent.h>
#include <CryEntitySystem/IEntity.h>
#include <CryInput/IInput.h>
#include <CryMath/Cry_Camera.h>

class CManualSaveGameComponent;

#include <memory>
#include <vector>

// The component deliberately owns movement through PE_LIVING and a direct Mannequin ActionController; it does not depend on GameSDK IAnimatedCharacter.

#include <DefaultComponents/Cameras/CameraComponent.h>
#include <DefaultComponents/Input/InputComponent.h>

#include "PlayerAnimation.h"
#include "PlayerInputState.h"
#include "PlayerCameraTypes.h"

class CCombatantComponent;
class CGourdComponent;
class CYuiProgressionComponent;
class CYuiSkillTreeComponent;
namespace Cry { namespace DefaultComponents { class CProjectorLightComponent; class CPointLightComponent; } }

// Code Modification - Player and Camera Technical Overview: Keep ownership boundaries visible before the state declarations they govern.
// Frame order:
//   1. Read PE_LIVING ground/contact state and crouch dimensions.
//   2. Merge keyboard and analog input, then resolve camera-relative movement and body-facing intent.
//   3. Update dash/stamina and exponentially smoothed code velocity.
//   4. Select/update Mannequin locomotion, optionally replace code displacement/yaw with extracted root motion, then submit PE_LIVING movement.
//   5. Build the camera after animation-authored yaw so the entity-local camera transform uses the final body orientation.
// Locomotion ownership:
//   Idle -> Move on grounded input. Move -> explicit Move2Idle on release. New input interrupts Move2Idle immediately; otherwise its non-looping fragment
//   completes before Idle. The release-frame speed/angle/slope stay frozen and LU/RU is selected from the outgoing Move cycle's planted-foot phase.
//   Stationary aim/lock may request MotionTurn only after AimPose is prepared; movement cancels it. Code Driven consumes configured yaw in C++, while
//   Root Motion consumes CalculateRelativeMovement. MotionTurn and Move2Idle always honor authored root curves. Stand/Crouch tags select stance variants.
// Camera ownership:
//   Mouse or gamepad controls yaw and pitch. The third-person boom sweeps for collision, and the late spline override supplies its rendered movement basis.
// End of Code Modification - Player and Camera Technical Overview
class CPlayerComponent final : public IEntityComponent
{
	friend class CManualSaveGameComponent;
public:
	CPlayerComponent() = default;
	virtual ~CPlayerComponent();

	// IEntityComponent
	virtual void Initialize() override;
	virtual uint64 GetEventMask() const override;
	virtual void ProcessEvent(const SEntityEvent& event) override;
	// ~IEntityComponent

	// GUID for Schematyc
	static void ReflectType(Schematyc::CTypeDesc<CPlayerComponent>& desc);
	static CryGUID GetCID() { return "{63F4C167-9735-4A05-8D6C-830E3316589A}"_cry_guid; }

	void Revive();
	void ExecuteDash();
	// Code Modification - Creature Push Interaction: AI momentum is accumulated without taking ownership away from player locomotion.
	void AddExternalPushVelocity(const Vec3& velocity);
	// End of Code Modification - Creature Push Interaction
	// Code Modification - Mannequin Movement Mode: Procedural clips request per-action movement modes without replacing the global console fallback.
	uint32 RequestAnimationMovementMode(EPlayerAnimationMovementMode mode);
	void CancelAnimationMovementModeRequest(uint32 requestId);
	EPlayerAnimationMovementMode GetAnimationMovementMode() const;
	void SetLightEquipment(EPlayerLightEquipment equipment);
	void SetWeaponEquipment(EPlayerWeaponEquipment equipment);
	// Code Modification - Split Player Mannequin Profiles: Progression selects an authored era without depending on animation database paths.
	void SetMannequinProfile(EPlayerMannequinProfile profile);
	EPlayerMannequinProfile GetMannequinProfile() const { return m_mannequinProfile; }
	// End of Code Modification - Split Player Mannequin Profiles
	void EquipKnife();
	void UnequipKnife();
	void ToggleKnifeForTesting();
	// Code Modification - Physical Growth Skills: Skill levels scale authored baselines without rewriting global developer tuning CVars.
	void ApplyMobilitySkillLevels(int enduranceLevel, int movementSpeedLevel);
	// End of Code Modification - Physical Growth Skills
	EPlayerWeaponEquipment GetWeaponEquipment() const { return m_weaponEquipment; }
	// Code Modification - Lantern AI Stimulus: AI reads the actual rendered aim beam while equipment ownership remains player-side.
	bool GetActiveLanternBeam(Vec3& origin, Vec3& direction, float* pStrength = nullptr,
		float* pRangeScale = nullptr, uint32* pPulseSequence = nullptr) const;
	float GetLanternStrength() const;
	bool IsRecoveryPrayerActive() const { return m_bRecoveryPrayerActive; }
	EPlayerRecoveryPrayerPhase GetRecoveryPrayerPhase() const { return m_recoveryPrayerPhase; }
	float GetRecoveryPreparationRatio() const;
	Vec3 GetBehaviorMovementVelocity() const { return m_dashDurationTimer > 0.0f ? m_dashDirection * m_activeDashSpeed : m_smoothedMoveVelocity; }
	// Code Modification - AI Concealment Volume: Perception reads the authoritative locomotion posture instead of inferring crouch from camera or capsule height.
	bool IsCrouching() const { return m_bIsCrouching; }
	// End of Code Modification - AI Concealment Volume
	// End of Code Modification - Lantern AI Stimulus
	// End of Code Modification - Mannequin Movement Mode

	// Code Modification - NieR Camera: Public C++ entry points keep camera control extensible without coupling it to Flow Graph.
	void ClearLockTarget();
	void SetLockTarget(EntityId targetId);
	// Code Modification - External Camera Handoff: Late camera owners publish the view actually rendered so movement and the hidden player rig share one heading.
	void AdoptExternalCameraView(const Quat& renderedRotation, bool bExternalCameraFollowing);
	// End of Code Modification - External Camera Handoff
	// Code Modification - Player Input Block Reasons: Independent owners cannot release a block acquired by another gameplay or UI system.
	void SetGameplayInputBlocked(PlayerInput::EBlockReason reason, bool bBlocked);
	void ClearGameplayInputBlocks();
	bool IsGameplayInputBlocked() const { return m_gameplayInputBlockReasons != 0; }
	// End of Code Modification - Player Input Block Reasons
	// End of Code Modification - NieR Camera

protected:
	// Code Modification - Player Update Refactor: The engine event adapter delegates to one explicit frame update without changing phase order.
	void UpdatePlayer(float frameTime);
	// Code Modification - Contextual Lantern Pulse: Input intent, visual envelope, and pulse cooldown advance once per player frame.
	void UpdateLanternState(float frameTime);
	void UpdateRecoveryPrayer(float frameTime, bool gameplayInputBlocked, bool hasMovementInput);
	bool IsRecoveryPrayerMovementLocked() const;
	bool TryLanternPulse();
	bool IsLanternAimRequested() const;
	EntityId FindMeleeTargetId() const;
	// End of Code Modification - Contextual Lantern Pulse
	void UpdateLanternLight();
	// End of Code Modification - Player Update Refactor
	// Code Modification - Player Update Phases: Physics and resource phases have explicit contracts while preserving their established frame order.
	bool UpdateGroundState(float frameTime);
	bool CanStandUp() const;
	void UpdateCrouchState(bool bGameplayInputBlocked);
	void UpdateDashState(float frameTime);
	void UpdateSpinEvadeRotation(float frameTime);
	bool UpdateStaminaState(float frameTime, bool bGameplayInputBlocked, const Vec3& inputDir);
	void SubmitMovement(const Vec3& velocity);
	// End of Code Modification - Player Update Phases
	// Code Modification - Player Mannequin Locomotion: The visual controller remains isolated from physics and camera ownership.
	void InitializePlayerAnimation();
	QuatT UpdatePlayerAnimation(float frameTime, const Vec3& velocity, bool bHasMovementInput, float requestedTurnAngle,
		bool bAllowTurnInPlace, bool bIsAiming, const Vec3& aimTarget, EPlayerAnimationMovementMode movementMode);
	// End of Code Modification - Player Mannequin Locomotion
	// Code Modification - Player Input Refactor: Input bindings have their own initialization stage while the component remains the authoritative owner.
	void InitializeInput();
	void QueuePlayerCommand(PlayerInput::ECommand command);
	void ProcessPlayerCommands(bool bDeviceCommandsBlocked);
	// End of Code Modification - Player Input Refactor
	void HandleInputFlagChange(uint64 flags, int activationMode);
	// Code Modification - Player Combat Input: Target selection remains player-owned and feeds the shared combat component.
	EntityId FindCombatTargetId() const;
	// End of Code Modification - Player Combat Input

	// Code Modification - NieR Camera: Keep view, target acquisition, and debug drawing independent from living-entity movement.
	void TogglePerspective();
	void AcquireBestLockTarget(EntityId excludedTargetId = INVALID_ENTITYID, const Vec2* pSwitchIntent = nullptr);
	void CycleLockTarget();
	bool GetLockTargetPosition(Vec3& targetPosition) const;
	void UpdateCamera(float frameTime, float bobOffset, bool bCameraInputBlocked);
	void DrawPlayerDebugGeometry() const;
	// Code Modification - Unified Movement Input: Keyboard and analog movement share one native C++ sampling path.
	Vec2 GetMovementInput() const;
	// End of Code Modification - Unified Movement Input
	// End of Code Modification - NieR Camera

	enum class EInputFlag : uint64
	{
		MoveLeft = 1 << 0,
		MoveRight = 1 << 1,
		MoveForward = 1 << 2,
		MoveBack = 1 << 3,
		Sprint = 1 << 4,
		Crouch = 1 << 5,
		Dash = 1 << 6,
		Aim = 1 << 7
		, Seal = 1 << 8
		, Recover = 1 << 9
	};

	typedef uint64 TInputFlags;

	// Code Modification - Named Camera Rig Hierarchy: This is the final Camera Component child after Player Position, Yaw Root, Pitch Root, and Boom.
	Cry::DefaultComponents::CCameraComponent* m_pCameraComponent = nullptr;
	// End of Code Modification - Named Camera Rig Hierarchy
	Cry::DefaultComponents::CInputComponent* m_pInputComponent = nullptr;
	// Code Modification - Player Combat Input: The player owns commands while the generic component owns combat resolution.
	CCombatantComponent* m_pCombatantComponent = nullptr;
	CGourdComponent* m_pGourdComponent = nullptr;
	CYuiProgressionComponent* m_pProgressionComponent = nullptr;
	CYuiSkillTreeComponent* m_pSkillTreeComponent = nullptr;
	// End of Code Modification - Player Combat Input

	TInputFlags m_inputFlags = 0;
	Vec2 m_mouseDeltaRotation = ZERO;
	// Code Modification - Xbox Controller Input: Preserve analog stick magnitude separately from digital keyboard flags.
	Vec2 m_gamepadMoveInput = ZERO;
	Vec2 m_gamepadLookInput = ZERO;
	bool m_bGamepadAim = false;
	// End of Code Modification - Xbox Controller Input
	Ang3 m_lookAngles = ZERO;

	// Code Modification - Native C++ Gameplay Ownership: Movement defaults are controlled by native code and runtime CVars where explicitly provided.
	float m_moveSpeed        = 4.4f;
	float m_sprintMultiplier = 1.613636f;
	float m_jumpSpeed        = 6.7f;
	float m_dashSpeed        = 13.5f;
	float m_activeDashSpeed  = 13.5f;
	float m_airControl       = 0.42f;
	// Master authoring switch; narrative progression still withholds air dash until Futsu.
	bool  m_bAllowAirDash    = true;
	// End of Code Modification - Native C++ Gameplay Ownership

	// Code Modification - Player Stamina: Sprinting consumes a recoverable movement resource.
	// Yui's level-zero survival baseline is twenty percent above the original 100-point prototype capacity.
	float m_maxStamina = 120.0f;
	float m_sprintStaminaDrain = 24.0f;
	float m_staminaRecovery = 18.0f;
	float m_staminaRecoveryDelay = 0.65f;
	float m_movementSpeedSkillMultiplier = 1.0f;
	// End of Code Modification - Player Stamina

	// Code Modification - NieR Camera: Expose the camera feel and soft-lock strength for fast Sandbox iteration.
	float m_cameraDistance          = 3.3f;
	float m_cameraHeight            = 1.6f;
	float m_cameraVerticalSpeed     = 6.0f;
	// Code Modification - Camera Position Follow Smoothness: Keep positional rig follow independently tunable from every angular response.
	float m_cameraPositionFollowSmoothness = 30.0f;
	// End of Code Modification - Camera Position Follow Smoothness
	float m_mouseSensitivity        = 0.00104f;
	float m_cameraCollisionRadius   = 0.30f;
	float m_cameraLockRange         = 20.0f;
	float m_cameraLockAngle         = 72.0f;
	float m_cameraLockStrength      = 0.80f;
	float m_cameraLockAimOffset     = 0.0f;
	float m_lockSwitchThreshold     = 125.0f;
	float m_qOffscreenRange         = 3.5f;
	float m_characterTurnSpeed      = 2.0f;
	// End of Code Modification - NieR Camera

	// Code Modification - Landing Slide: Expose separate tuning for subtle jump inertia and stronger dash inertia.
	float m_jumpLandingSlideDuration  = 0.12f;
	float m_jumpLandingSlideRetention = 0.15f;
	float m_dashLandingSlideDuration  = 0.40f;
	float m_dashLandingSlideRetention = 0.55f;
	// End of Code Modification - Landing Slide

	// State Caches
	bool  m_bIsCrouching     = false;
	// Code Modification - Production Spawn Foundation: Preserve authored facing; fallback position uses project X/Y and terrain-resolved Z when no spawn point exists.
	QuatT m_initialSpawnTransform = QuatT(IDENTITY);
	// End of Code Modification - Production Spawn Foundation
	bool  m_bIsGrounded      = false;
	// Code Modification - Visual Ground Support: Mannequin retains locomotion across brief PE_LIVING ramp gaps without changing real jump or fall physics.
	bool  m_bAnimationGrounded = false;
	// End of Code Modification - Visual Ground Support
	float m_groundContactGraceTimer = 0.0f;
	float m_jumpGroundGraceSuppressionTimer = 0.0f;
	float m_stamina = 120.0f;
	float m_staminaRecoveryTimer = 0.0f;
	bool  m_bSprintExhausted = false;
	Vec3  m_groundNormal     = Vec3(0.0f, 0.0f, 1.0f);
	// Code Modification - Player Mannequin Locomotion: Optional ownership preserves the capsule-only fallback when assets fail to load.
	std::unique_ptr<CPlayerAnimationController> m_pPlayerAnimation;
	// Code Modification - Editor Mannequin Lifecycle: Defer reconstruction until the first real Game Mode update, after Sandbox has restored the framework and entity slots.
	bool m_bPlayerAnimationInitializationPending = false;
	// End of Code Modification - Editor Mannequin Lifecycle
	// Code Modification - Lantern AI Stimulus: Equipment state must remain available even when no character or Mannequin rig is loaded.
	EPlayerLightEquipment m_lightEquipment = EPlayerLightEquipment::NoLantern;
	EPlayerWeaponEquipment m_weaponEquipment = EPlayerWeaponEquipment::Unarmed;
	EPlayerMannequinProfile m_mannequinProfile = EPlayerMannequinProfile::Horror;
	// Code Modification - Health-Scaled Lantern: The optional projector is player-owned so rendering and the AI beam consume one health-derived strength value.
	Cry::DefaultComponents::CProjectorLightComponent* m_pLanternLightComponent = nullptr;
	// Code Modification - Combatant Emanating Light: A point light follows Yui's body without introducing a lantern model or animation tag.
	Cry::DefaultComponents::CPointLightComponent* m_pBodyAuraLightComponent = nullptr;
	float m_renderedBodyAuraStrength = -1.0f;
	bool m_bBodyAuraLightEnabled = false;
	// End of Code Modification - Combatant Emanating Light
	float m_renderedLanternStrength = -1.0f;
	float m_renderedLanternRangeScale = 1.0f;
	uint32 m_renderedLanternPulseSequence = 0;
	bool m_bLanternLightEnabled = false;
	// End of Code Modification - Health-Scaled Lantern
	// Code Modification - Contextual Lantern Pulse: The held beam fades naturally while a sequence number lets every AI consume one pulse impact exactly once.
	float m_lanternActivationBlend = 0.0f;
	float m_lanternPulseTimer = 0.0f;
	float m_lanternPulseCooldownTimer = 0.0f;
	float m_lanternPulseCooldownDuration = 2.25f;
	uint32 m_lanternPulseSequence = 0;
	float m_lanternPulseHealthScale = 1.0f;
	// Code Modification - Recovery Prayer: Preparation, healing, and detection pulses are explicit state so interruption never grants a hidden instant heal.
	float m_recoveryPreparation = 0.0f;
	float m_recoveryPrayerPhaseElapsed = 0.0f;
	float m_recoveryExitSpeedBlend = 1.0f;
	float m_recoverySprintLockTimer = 0.0f;
	EPlayerRecoveryPrayerPhase m_recoveryPrayerPhase = EPlayerRecoveryPrayerPhase::Inactive;
	bool m_bRecoveryPrayerActive = false;
	// End of Code Modification - Recovery Prayer
	// End of Code Modification - Contextual Lantern Pulse
	// End of Code Modification - Lantern AI Stimulus
	// Code Modification - Player Animation Debug: Cache the submitted aim target for world-space diagnostics.
	Vec3 m_animationDebugAimTarget = ZERO;
	float m_motionTurnDirection = 0.0f;
	// End of Code Modification - Player Animation Debug
	// Code Modification - Mannequin Movement Mode: Ordered requests let the most recently entered clip win and restore the previous clip when it exits.
	struct SAnimationMovementModeRequest
	{
		uint32 requestId;
		EPlayerAnimationMovementMode mode;
	};
	std::vector<SAnimationMovementModeRequest> m_animationMovementModeRequests;
	uint32 m_nextAnimationMovementModeRequestId = 1;
	// End of Code Modification - Mannequin Movement Mode
	// End of Code Modification - Player Mannequin Locomotion

	// Code Modification - Landing Slide: Preserve the last meaningful airborne command and decay it smoothly after contact.
	Vec3  m_lastAirborneMoveVelocity = ZERO;
	Vec3  m_landingSlideVelocity      = ZERO;
	// Code Modification - Creature Push Interaction: Keep transient external momentum separate from authored landing and dash movement.
	Vec3  m_externalPushVelocity      = ZERO;
	// End of Code Modification - Creature Push Interaction
	float m_landingSlideTimer         = 0.0f;
	float m_landingSlideDuration      = 0.0f;
	bool  m_bDashAwaitingAirborne     = false;
	bool  m_bDashWasAirborne          = false;
	// End of Code Modification - Landing Slide

	// Camera & Bobbing
	float m_baseCameraHeight = 1.75f;
	float m_bobTimer         = 0.0f;
	float m_bobBlend         = 0.0f;

	// Code Modification - NieR Camera: Store rendered camera state separately from body rotation and requested velocity.
	bool  m_bFirstPerson = false;
	bool  m_bCameraInitialized = false;
	float m_cameraYaw = 0.0f;
	float m_cameraPitch = DEG2RAD(-12.0f);
	float m_bodyYaw = 0.0f;
	Vec3  m_smoothedCameraPivot = ZERO;
	Vec3  m_cameraWorldPosition = ZERO;
	// Code Modification - Camera Collision Response: Remember collision compression so slow release never affects ordinary unobstructed camera motion.
	float m_cameraBoomLength = 0.0f;
	bool  m_bCameraCollisionRecovering = false;
	float m_cameraCollisionRecoverySpeed = 0.0f;
	// End of Code Modification - Camera Collision Response
	// Code Modification - Camera Direction Contract: Keep rendered framing, gameplay aim, and movement projection as explicit independent outputs of the camera pipeline.
	PlayerCamera::SCameraBasis m_cameraBasis;
	// Code Modification - External Camera Handoff: A one-frame lease lets the manual rig prepare its return during spline playback.
	bool m_bExternalCameraViewActive = false;
	bool m_bExternalCameraFollowing = false;
	// Code Modification - External Camera Movement Smoothing: Camera-relative WASD uses an independently filtered horizontal basis.
	Vec3 m_externalMovementForwardSmoothed = Vec3(0.0f, 1.0f, 0.0f);
	bool m_bExternalMovementBasisInitialized = false;
	// End of Code Modification - External Camera Movement Smoothing
	bool m_bManualSplineHandoffTargetValid = false;
	float m_manualSplineHandoffTargetYaw = 0.0f;
	float m_manualSplineHandoffMouseYawOffset = 0.0f;
	// End of Code Modification - External Camera Handoff
	// End of Code Modification - Camera Direction Contract
	Vec3  m_lastRequestedMovementDirection = Vec3(0.0f, 1.0f, 0.0f);
	float m_debugFacingLength = 0.62f;
	Vec2  m_lockSwitchIntent = ZERO;
	Vec3  m_smoothedMoveVelocity = ZERO;
	Vec3  m_lockFocusPoint = ZERO;
	EntityId m_lockFocusTargetId = INVALID_ENTITYID;
	bool  m_bLockFocusInitialized = false;
	float m_lockSwitchDwell = 0.0f;
	float m_lockSwitchCooldown = 0.0f;
	EntityId m_lockedTargetId = INVALID_ENTITYID;
	Vec3  m_lockedWorldPoint = ZERO;
	bool  m_bLockedToWorldPoint = false;
	// End of Code Modification - NieR Camera

	// Code Modification - Player Input Contracts: Held device state and one-shot commands have separate lifetimes and are validated once in UpdatePlayer.
	uint32 m_pendingPlayerCommands = 0;
	uint32 m_gameplayInputBlockReasons = 0;
	// Code Modification - Charged Attack Input: Hold duration remains input state while Combatant receives only the resolved release strength.
	float m_heavyAttackHoldTime = 0.0f;
	float m_pendingHeavyChargeRatio = 0.0f;
	bool m_bHeavyAttackHeld = false;
	// End of Code Modification - Charged Attack Input
	// End of Code Modification - Player Input Contracts


	// Dash Logic
	int   m_dashCharges       = 2;
	float m_dashRechargeTimer = 0.0f;
	// Code Modification - Independent Dash Charges: Each charge keeps an independent recharge timer.
	float m_dashSlotRechargeTimers[2] = { 0.0f, 0.0f };
	float m_dashSlotRechargeDurations[2] = { 1.5f, 1.5f };
	int   m_nextDashSlot = 0;
	// End of Code Modification - Independent Dash Charges
	float m_dashDurationTimer = 0.0f;
	// Code Modification - Human Evade Before Mother: A grounded step has its own cooldown and never consumes divine dash charges.
	float m_humanEvadeCooldownTimer = 0.0f;
	bool m_bHumanEvadeActive = false;
	// End of Code Modification - Human Evade Before Mother
	float m_timeSinceLastDash = 100.0f;
	Vec3  m_dashDirection     = ZERO;
	// Code Modification - Neutral Camera Evade: A directionless dash becomes a locked camera-relative backstep and finishes facing camera-forward.
	bool  m_bNeutralCameraEvade = false;
	// End of Code Modification - Neutral Camera Evade
	// Code Modification - Double-Tap Spin Evade: Track a frame-rate-independent full turn that ends at the captured camera heading.
	bool  m_bLastDashWasNeutralEvade = false;
	bool  m_bSpinCameraEvade = false;
	float m_spinEvadeElapsed = 0.0f;
	float m_spinEvadeDuration = 0.0f;
	float m_spinEvadeStartYaw = 0.0f;
	float m_spinEvadeTargetYaw = 0.0f;
	float m_spinEvadeYawDelta = 0.0f;
	// End of Code Modification - Double-Tap Spin Evade
};
