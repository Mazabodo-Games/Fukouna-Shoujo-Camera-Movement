#pragma once

#include <CryAnimation/ICryMannequin.h>
#include <CryAnimation/IAnimationPoseModifier.h>
#include "Combat/CombatTypes.h"
#include "PlayerMannequinProfile.h"

struct IEntity;
struct IProceduralClipFactory;
class CMoveToIdlePoseContinuity;

// Code Modification - Player Procedural Clip Registration: Explicit module registration avoids DLL-local auto-registration ambiguity during early ADB scanning.
void RegisterPlayerProceduralClips(IProceduralClipFactory& factory);
// End of Code Modification - Player Procedural Clip Registration

// Code Modification - Player Root Motion: A shared enum keeps console fallback and Mannequin-authored overrides on the same two explicit movement modes.
enum class EPlayerAnimationMovementMode : uint8
{
	CodeDriven = 0,
	RootMotion
};
// End of Code Modification - Player Root Motion

// Code Modification - Recovery Prayer Animation State: Gameplay owns the phase while Mannequin owns each phase's replaceable animation content.
enum class EPlayerRecoveryPrayerPhase : uint8
{
	Inactive = 0,
	Enter,
	Loop,
	Leave
};
// End of Code Modification - Recovery Prayer Animation State

// Code Modification - Player Equipment Tags: Light and weapon states stay independent because Yui can combine a hand lantern with unarmed attacks or a knife.
enum class EPlayerLightEquipment : uint8
{
	NoLantern = 0,
	HandLantern,
	// Code Modification - Floating Lantern Mastery: The level-three state removes the hand pose while retaining the same light gameplay contract.
	FloatingLantern,
	// End of Code Modification - Floating Lantern Mastery
	// Code Modification - Combatant Emanating Light: Restored Yui illuminates the world without carrying or being followed by a lantern object.
	EmanatingLight
	// End of Code Modification - Combatant Emanating Light
};

enum class EPlayerWeaponEquipment : uint8
{
	Unarmed = 0,
	Knife,
	Broom,
	Spear,
	Futsu
};
// End of Code Modification - Player Equipment Tags

// Code Modification - Player Mannequin Locomotion Overview: Own the optional visual character and keep animation state explicit rather than inferred from velocity alone.
// Priority is Move input -> Move2Idle completion -> MotionTurn -> Idle. Move2Idle captures the outgoing Move sample and locomotion phase before switching
// fragments, selects RightFootUp for the outer cycle quarters and LeftFootUp for the middle half, and remains interruptible by renewed input. Move2Idle remains an independent
// fragment; during interruption its outgoing FullRootPriority animation keeps root-motion ownership until its FIFO weight reaches zero. Fragment changes use the same
// equal-priority, non-TrumpSelf handoff as GameSDK 3.8.6 for normal state changes. Because the standalone one-shot stop cannot accept an equal-priority
// interruption until completion, renewed Move input queues a fresh locomotion action and lets the outgoing action crossfade from its evaluated pose. AimPose runs on
// its own scope and receives a preparation window before MotionTurn. Code Driven and Root Motion share identical fragment/parameter selection; they differ
// only in whether C++ velocity/yaw or CalculateRelativeMovement drives the physical entity. Crouch changes mutually exclusive Stand/Crouch Mannequin tags.
class CPlayerAnimationController final
{
public:
	CPlayerAnimationController() = default;
	~CPlayerAnimationController();

	bool Initialize(IEntity& entity, EPlayerMannequinProfile profile);
	bool SwitchProfile(EPlayerMannequinProfile profile);
	void Shutdown();
	void ResetForEditorGameMode();
	QuatT Update(float frameTime, const Vec3& velocity, const Vec3& groundNormal, bool bIsGrounded, bool bHasMovementInput, bool bIsCrouching,
		float requestedTurnAngle, bool bAllowTurnInPlace, bool bIsAiming, const Vec3& aimTarget,
		EPlayerAnimationMovementMode movementMode, GameCombat::ECombatAction combatAction, GameCombat::EHitDirection hitDirection,
		GameCombat::EGroundPose groundPose, GameCombat::EAttackType attackType, int comboStep, float healthRatio, EPlayerRecoveryPrayerPhase recoveryPrayerPhase);
	void SetLightEquipment(EPlayerLightEquipment equipment);
	void SetWeaponEquipment(EPlayerWeaponEquipment equipment);
	void SetGourdPresented(bool presented);
	bool IsInitialized() const { return m_pActionController != nullptr; }
	EPlayerMannequinProfile GetProfile() const { return m_profile; }
	const char* GetProfileName() const { return GetPlayerMannequinProfileDesc(m_profile).name; }
	bool IsTurningInPlace() const { return m_bTurningInPlace; }
	bool IsMoveToIdleActive() const { return m_bMoveToIdleActive; }
	bool IsMoveToIdleRestartBlendActive() const { return m_bMoveToIdlePoseBlendActive; }
	bool IsAimPoseActive() const { return m_bAimActionActive; }
	bool IsDeathReactionActive() const { return m_activeFragmentId == m_deathReactionFragmentId; }
	bool HasDeathReactionFinished() const;
	bool HasRecoveryPrayerFragmentFinished() const;
	bool IsRecoveryPrayerFragmentActive(EPlayerRecoveryPrayerPhase phase) const;
	float GetRecoveryPrayerFragmentNormalizedTime() const;
	float GetRecoveryPrayerFragmentDuration() const;
	float GetAimPoseBlend() const;
	const char* GetActiveFragmentName() const;
	const char* GetMoveToIdleStopFootName() const { return m_bRightFootUpStop ? "Right Up" : "Left Up"; }
	float GetMoveToIdleSourcePhase() const { return m_moveToIdleSourcePhase; }

private:
	void UpdateFootIK(ICharacterInstance& character, float frameTime, bool bIsGrounded);

	IEntity* m_pEntity = nullptr;
	EPlayerMannequinProfile m_profile = EPlayerMannequinProfile::Horror;
	SAnimationContext* m_pAnimationContext = nullptr;
	IActionController* m_pActionController = nullptr;
	_smart_ptr<IAction> m_pLocomotionAction;
	_smart_ptr<IAction> m_pAimAction;
	IAnimationPoseAlignerPtr m_pFootPoseAligner;
	std::shared_ptr<CMoveToIdlePoseContinuity> m_pMoveToIdlePoseContinuity;
	FragmentID m_idleFragmentId = FRAGMENT_ID_INVALID;
	FragmentID m_moveFragmentId = FRAGMENT_ID_INVALID;
	FragmentID m_moveToIdleFragmentId = FRAGMENT_ID_INVALID;
	FragmentID m_recoveryPrayerEnterFragmentId = FRAGMENT_ID_INVALID;
	FragmentID m_recoveryPrayerLoopFragmentId = FRAGMENT_ID_INVALID;
	FragmentID m_recoveryPrayerLeaveFragmentId = FRAGMENT_ID_INVALID;
	FragmentID m_motionTurnFragmentId = FRAGMENT_ID_INVALID;
	FragmentID m_aimPoseFragmentId = FRAGMENT_ID_INVALID;
	FragmentID m_attackPushReactionFragmentId = FRAGMENT_ID_INVALID;
	FragmentID m_hitReactionFragmentId = FRAGMENT_ID_INVALID;
	FragmentID m_injuredFallTransitionFragmentId = FRAGMENT_ID_INVALID;
	FragmentID m_equipKnifeFragmentId = FRAGMENT_ID_INVALID;
	FragmentID m_unequipKnifeFragmentId = FRAGMENT_ID_INVALID;
	FragmentID m_grabEscapeHandsFragmentId = FRAGMENT_ID_INVALID;
	FragmentID m_grabEscapeKnifeFragmentId = FRAGMENT_ID_INVALID;
	FragmentID m_unarmedAttackFragmentId = FRAGMENT_ID_INVALID;
	FragmentID m_knifeAttackFragmentId = FRAGMENT_ID_INVALID;
	FragmentID m_polearmAttackFragmentId = FRAGMENT_ID_INVALID;
	FragmentID m_futsuAttackFragmentId = FRAGMENT_ID_INVALID;
	FragmentID m_chargeAttackFragmentId = FRAGMENT_ID_INVALID;
	FragmentID m_futsuLauncherFragmentId = FRAGMENT_ID_INVALID;
	FragmentID m_futsuPullFragmentId = FRAGMENT_ID_INVALID;
	FragmentID m_stompFragmentId = FRAGMENT_ID_INVALID;
	FragmentID m_deathReactionFragmentId = FRAGMENT_ID_INVALID;
	TagID m_standTagId = TAG_ID_INVALID;
	TagID m_crouchTagId = TAG_ID_INVALID;
	TagID m_noLanternTagId = TAG_ID_INVALID;
	TagID m_handLanternTagId = TAG_ID_INVALID;
	TagID m_unarmedTagId = TAG_ID_INVALID;
	TagID m_knifeTagId = TAG_ID_INVALID;
	TagID m_broomTagId = TAG_ID_INVALID;
	TagID m_spearTagId = TAG_ID_INVALID;
	TagID m_futsuTagId = TAG_ID_INVALID;
	TagID m_gourdTagId = TAG_ID_INVALID;
	TagID m_comboStepTagIds[8] = { TAG_ID_INVALID, TAG_ID_INVALID, TAG_ID_INVALID, TAG_ID_INVALID,
		TAG_ID_INVALID, TAG_ID_INVALID, TAG_ID_INVALID, TAG_ID_INVALID };
	TagID m_leftFootUpTagId = TAG_ID_INVALID;
	TagID m_rightFootUpTagId = TAG_ID_INVALID;
	TagID m_forwardSetTagId = TAG_ID_INVALID;
	TagID m_backwardSetTagId = TAG_ID_INVALID;
	TagID m_hitFrontTagId = TAG_ID_INVALID;
	TagID m_hitBackTagId = TAG_ID_INVALID;
	TagID m_hitLeftTagId = TAG_ID_INVALID;
	TagID m_hitRightTagId = TAG_ID_INVALID;
	TagID m_standingHitTagId = TAG_ID_INVALID;
	TagID m_fallSupineTagId = TAG_ID_INVALID;
	TagID m_fallProneTagId = TAG_ID_INVALID;
	TagID m_healthyTagId = TAG_ID_INVALID;
	TagID m_injuredTagId = TAG_ID_INVALID;
	TagID m_criticalTagId = TAG_ID_INVALID;
	FragmentID m_activeFragmentId = FRAGMENT_ID_INVALID;
	bool m_bCrouchTagActive = false;
	bool m_bTurningInPlace = false;
	// Code Modification - Root-Motion MotionTurn: One authored step keeps its selected angle instead of being continuously reshaped by the moving camera target.
	float m_lockedMotionTurnAngle = 0.0f;
	// End of Code Modification - Root-Motion MotionTurn
	bool m_bAimActionActive = false;
	EPlayerLightEquipment m_lightEquipment = EPlayerLightEquipment::NoLantern;
	EPlayerWeaponEquipment m_weaponEquipment = EPlayerWeaponEquipment::Unarmed;
	bool m_bGourdPresented = false;
	GameCombat::EHitDirection m_hitDirection = GameCombat::EHitDirection::Front;
	uint8 m_healthCondition = 0;
	Vec3 m_smoothedAimTarget = ZERO;
	bool m_bAimTargetInitialized = false;
	// Code Modification - Aim-Before-Turn Priority: Track pose preparation independently from MotionTurn so aiming can establish the arms and torso before planted-foot rotation begins.
	float m_aimPosePreparationTime = 0.0f;
	// End of Code Modification - Aim-Before-Turn Priority
	bool m_bFootIKInitializationWarningIssued = false;
	// Code Modification - Player Move2Idle Transition: Preserve the release-frame sample while the stop blendspace plays so code deceleration cannot blend the authored brake back to idle prematurely.
	float m_moveToIdleParameterHoldTime = 0.0f;
	float m_moveToIdleSpeed = 0.0f;
	float m_moveToIdleAngle = 0.0f;
	float m_moveToIdleSlope = 0.0f;
	bool m_bMoveToIdleActive = false;
	bool m_bRightFootUpStop = false;
	float m_moveToIdleStopLeg = 0.5f;
	float m_moveToIdleSourcePhase = 0.0f;
	// Code Modification - Move2Idle Restart Phase Continuity: Resume the gait clock where the independent stop progressed instead of restarting the legs and pelvis at phase zero.
	float m_moveToIdleRestartElapsedTime = 0.0f;
	bool m_bMoveToIdleRestartPhasePending = false;
	// End of Code Modification - Move2Idle Restart Phase Continuity
	// Code Modification - Move2Idle Evaluated Pose Continuity: Fade from a captured runtime pose when independent actions cannot preserve skeletal continuity by FIFO weights alone.
	float m_moveToIdlePoseBlendElapsed = 0.0f;
	float m_moveToIdlePoseBlendDuration = 0.0f;
	bool m_bMoveToIdlePoseBlendActive = false;
	// End of Code Modification - Move2Idle Evaluated Pose Continuity
	bool m_bBackwardLocomotionSet = false;
	// End of Code Modification - Player Move2Idle Transition
	// Code Modification - Locomotion Set Phase Synchronization: A pending handoff survives Mannequin's deferred fragment installation and is consumed only by the new parametric animation.
	float m_pendingLocomotionPhase = 0.0f;
	int32 m_phaseSyncSourceAnimationId = -1;
	bool m_bLocomotionPhaseSyncPending = false;
	// End of Code Modification - Locomotion Set Phase Synchronization
	// Code Modification - Travel Slope Smoothing: Keep animation continuity independent from the intentionally immediate physics ground-normal transition at ramp edges.
	float m_smoothedTravelSlope = 0.0f;
	float m_travelSlopeRate = 0.0f;
	// End of Code Modification - Travel Slope Smoothing
	// Code Modification - GameSDK Curved Locomotion: Preserve entity heading history so TurnSpeed can select the authored left/right curved gait inside the locomotion .comb.
	float m_previousLocomotionYaw = 0.0f;
	float m_smoothedLocomotionTurnSpeed = 0.0f;
	float m_locomotionTurnSpeedRate = 0.0f;
	bool m_bLocomotionYawInitialized = false;
	// End of Code Modification - GameSDK Curved Locomotion
};
// End of Code Modification - Player Mannequin Locomotion Overview
