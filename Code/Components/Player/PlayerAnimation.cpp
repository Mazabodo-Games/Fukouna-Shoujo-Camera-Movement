#include "PluginStdAfx.h"
#include "PlayerAnimation.h"
#include "PlayerTuning.h"

#include <CryAnimation/ICryAnimation.h>
#include <CryEntitySystem/IEntity.h>
#include <CryExtension/ClassWeaver.h>
#include <CryExtension/CryCreateClassInstance.h>

using namespace PlayerTuning;

// Code Modification - Move2Idle Evaluated Pose Continuity: Preserve the exact last rendered pose while an independently-authored stop is interrupted.
// Mannequin still evaluates and weights both animations normally; this modifier only prevents the final skeleton from jumping to a different root/pelvis basis
// before fading completely to the incoming evaluated pose over the duration authored on that animation clip.
class CRY_ALIGN(32) CMoveToIdlePoseContinuity final : public IAnimationPoseModifier
{
public:
	CRYINTERFACE_BEGIN()
	CRYINTERFACE_ADD(IAnimationPoseModifier)
	CRYINTERFACE_END()

	CRYGENERATE_CLASS_GUID(CMoveToIdlePoseContinuity, "Player_MoveToIdlePoseContinuity", "c985bdd1-f056-4d02-8cf9-e07f03ce6402"_cry_guid);

	void Capture(ICharacterInstance& character)
	{
		character.FinishAnimationComputations();
		const uint32 jointCount = character.GetIDefaultSkeleton().GetJointCount();
		m_sourcePose.resize(jointCount);
		const ISkeletonPose* pSkeletonPose = character.GetISkeletonPose();
		for (uint32 jointIndex = 0; jointIndex < jointCount; ++jointIndex)
			m_sourcePose[jointIndex] = pSkeletonPose->GetRelJointByID(jointIndex);
	}

	void SetTargetWeight(float targetWeight)
	{
		m_targetWeight = CLAMP(targetWeight, 0.0f, 1.0f);
	}

	virtual bool Prepare(const SAnimationPoseModifierParams& params) override
	{
		m_executePose = m_sourcePose;
		m_executeTargetWeight = m_targetWeight;
		return !m_executePose.empty() && m_executeTargetWeight < 1.0f;
	}

	virtual bool Execute(const SAnimationPoseModifierParams& params) override
	{
		const uint32 jointCount = min(params.pPoseData->GetJointCount(), static_cast<uint32>(m_executePose.size()));
		for (uint32 jointIndex = 0; jointIndex < jointCount; ++jointIndex)
		{
			const QuatT& source = m_executePose[jointIndex];
			const QuatT target = params.pPoseData->GetJointRelative(jointIndex);
			const Quat blendedOrientation = Quat::CreateNlerp(source.q, target.q, m_executeTargetWeight);
			const Vec3 blendedPosition = source.t + (target.t - source.t) * m_executeTargetWeight;
			params.pPoseData->SetJointRelative(jointIndex, QuatT(blendedOrientation, blendedPosition));
		}

		// Relative changes must publish a coherent model-space hierarchy for later IK, attachments, and bounds evaluation in the same animation job.
		for (uint32 jointIndex = 0; jointIndex < jointCount; ++jointIndex)
		{
			const int32 parentIndex = params.GetIDefaultSkeleton().GetJointParentIDByID(jointIndex);
			const QuatT absolute = parentIndex >= 0
				? params.pPoseData->GetJointAbsolute(parentIndex) * params.pPoseData->GetJointRelative(jointIndex)
				: params.pPoseData->GetJointRelative(jointIndex);
			params.pPoseData->SetJointAbsolute(jointIndex, absolute);
		}
		return true;
	}

	virtual void Synchronize() override {}
	virtual void GetMemoryUsage(ICrySizer* pSizer) const override
	{
		pSizer->AddObject(this, sizeof(*this));
		pSizer->AddObject(m_sourcePose);
		pSizer->AddObject(m_executePose);
	}

private:
	DynArray<QuatT> m_sourcePose;
	DynArray<QuatT> m_executePose;
	float m_targetWeight = 1.0f;
	float m_executeTargetWeight = 1.0f;
};
CRYREGISTER_CLASS(CMoveToIdlePoseContinuity)
// End of Code Modification - Move2Idle Evaluated Pose Continuity

namespace
{
	constexpr int kPlayerCharacterSlot = 0;
	constexpr float kMovementAnimationThreshold = 0.08f;
	constexpr float kMoveToIdleParameterHoldDuration = 0.75f;
	constexpr float kAimPosePreparationDuration = 0.55f;
	constexpr float kAimPoseTurnBlendThreshold = 0.75f;
	constexpr float kBackwardSetEnterAngle = DEG2RAD(95.0f);
	constexpr float kBackwardSetExitAngle = DEG2RAD(85.0f);
	constexpr float kLocomotionTurnSpeedScale = 0.2f;
	constexpr float kLocomotionTurnSmoothingTime = 0.40f;
	// Code Modification - Travel Slope Smoothing: Enter slopes responsively, but retain the authored uphill/downhill pose longer when a ramp's contact normal snaps back to flat.
	constexpr float kTravelSlopeEntrySmoothingTime = 0.18f;
	constexpr float kTravelSlopeRecoverySmoothingTime = 0.32f;
	// End of Code Modification - Travel Slope Smoothing
	constexpr const char* kPlayerCharacterPath = "Objects/characters/human/Yui_Young/yui_young_kimono4_HairShort-A.cdf";

	// Code Modification - Player Mannequin Locomotion: One persistent action switches fragments without rebuilding the controller or allocating every frame.
	class CPlayerLocomotionAction final : public TAction<SAnimationContext>
	{
	public:
		DEFINE_ACTION("PlayerLocomotion");

		explicit CPlayerLocomotionAction(FragmentID initialFragmentId)
			: TAction<SAnimationContext>(0, initialFragmentId, TAG_STATE_EMPTY, IAction::NoAutoBlendOut | IAction::Interruptable)
		{
		}

		void RequestFragment(FragmentID fragmentId)
		{
			// Code Modification - GameSDK Locomotion Handoff: Match the 3.8.6 movement action by requeuing state changes without TrumpSelf.
			// TrumpSelf treats the incoming fragment as higher priority than the same installed action and replaces the stop too aggressively; equal-priority
			// requeue preserves Mannequin's outgoing pose and lets the fragment-authored blend perform the Move2Idle-to-Move interruption.
			SetFragment(fragmentId, TAG_STATE_EMPTY, OPTION_IDX_RANDOM, 0, false);
			// End of Code Modification - GameSDK Locomotion Handoff
		}

		bool HasFragmentFinished() const
		{
			if (GetStatus() != IAction::Installed)
				return false;
			const IScope& rootScope = GetRootScope();
			const float duration = rootScope.GetFragmentDuration();
			return duration > 0.0f && rootScope.GetFragmentTime() >= duration - 0.02f;
		}

		bool HasReachedFragmentBlendOutWindow() const
		{
			// Code Modification - Rapid Locomotion Toggle Safety: Fragment intent changes before deferred ActionController installation, so a queued action has no root scope yet.
			if (GetStatus() != IAction::Installed)
				return false;
			// End of Code Modification - Rapid Locomotion Toggle Safety
			const IScope& rootScope = GetRootScope();
			const float duration = rootScope.GetFragmentDuration();
			// Code Modification - Move2Idle Overlapped Blend-Out: Read the selected fragment's editor-authored BlendOutDuration instead of duplicating stance-specific timing in C++.
			SFragmentData fragmentData;
			const SFragTagState tagState(rootScope.GetContext().state.GetMask(), GetFragTagState());
			const bool bFoundFragment = rootScope.GetDatabase().Query(fragmentData,
				SFragmentQuery(GetFragmentID(), tagState, GetOptionIdx()));
			const float blendOutDuration = bFoundFragment ? max(0.0f, fragmentData.blendOutDuration) : 0.02f;
			return duration > 0.0f && rootScope.GetFragmentTime() >= max(0.0f, duration - blendOutDuration);
			// End of Code Modification - Move2Idle Overlapped Blend-Out
		}
	};
	// End of Code Modification - Player Mannequin Locomotion

	// Code Modification - Player Hand Lantern Aim Pose: A separate scope lets aiming layer over idle, MotionTurn, and movement without replacing locomotion.
	class CPlayerAimAction final : public TAction<SAnimationContext>
	{
	public:
		DEFINE_ACTION("PlayerAimPose");

		explicit CPlayerAimAction(FragmentID fragmentId)
			: TAction<SAnimationContext>(1, fragmentId, TAG_STATE_EMPTY, IAction::NoAutoBlendOut | IAction::Interruptable)
		{
		}
	};
	// End of Code Modification - Player Hand Lantern Aim Pose
}

CPlayerAnimationController::~CPlayerAnimationController()
{
	Shutdown();
}

bool CPlayerAnimationController::Initialize(IEntity& entity, EPlayerMannequinProfile profile)
{
	Shutdown();
	const SPlayerMannequinProfileDesc& profileDesc = GetPlayerMannequinProfileDesc(profile);

	// Code Modification - Player Mannequin Locomotion: Loading is optional so missing source assets cannot break the existing physical player.
	if (entity.LoadCharacter(kPlayerCharacterSlot, kPlayerCharacterPath) < 0)
	{
		CryWarning(VALIDATOR_MODULE_GAME, VALIDATOR_WARNING, "Player animation: failed to load character '%s'.", kPlayerCharacterPath);
		return false;
	}
	// Code Modification - Player Character Shadows: Direct LoadCharacter slots do not inherit the editor mesh component's shadow option, so preserve their existing flags and explicitly enable shadow-map casting.
	entity.SetSlotFlags(kPlayerCharacterSlot,
		entity.GetSlotFlags(kPlayerCharacterSlot) | ENTITY_SLOT_CAST_SHADOW);
	// End of Code Modification - Player Character Shadows

	ICharacterInstance* pCharacter = entity.GetCharacter(kPlayerCharacterSlot);
	if (!pCharacter || !gEnv || !gEnv->pGameFramework)
	{
		CryWarning(VALIDATOR_MODULE_GAME, VALIDATOR_WARNING, "Player animation: character or game framework is unavailable.");
		entity.FreeSlot(kPlayerCharacterSlot);
		return false;
	}

	IMannequin& mannequin = gEnv->pGameFramework->GetMannequinInterface();
	// Code Modification - Late Procedural Clip Registration: The game framework has completed Mannequin startup here, so the factory cannot be replaced after registration.
	RegisterPlayerProceduralClips(mannequin.GetProceduralClipFactory());
	IAnimationDatabaseManager& databaseManager = mannequin.GetAnimationDatabaseManager();
	databaseManager.ReloadAll();
	// End of Code Modification - Late Procedural Clip Registration
	const SControllerDef* pControllerDef = databaseManager.LoadControllerDef(profileDesc.controllerDefinitionPath);
	const IAnimationDatabase* pAnimationDatabase = databaseManager.Load(profileDesc.animationDatabasePath);
	if (!pControllerDef || !pAnimationDatabase)
	{
		CryWarning(VALIDATOR_MODULE_GAME, VALIDATOR_WARNING,
			"Player animation: failed to load controller '%s' or database '%s'.",
			profileDesc.controllerDefinitionPath, profileDesc.animationDatabasePath);
		entity.FreeSlot(kPlayerCharacterSlot);
		return false;
	}

	m_pAnimationContext = new SAnimationContext(*pControllerDef);
	m_pActionController = mannequin.CreateActionController(&entity, *m_pAnimationContext);
	if (!m_pActionController)
	{
		CryWarning(VALIDATOR_MODULE_GAME, VALIDATOR_WARNING, "Player animation: failed to create the Mannequin action controller.");
		delete m_pAnimationContext;
		m_pAnimationContext = nullptr;
		entity.FreeSlot(kPlayerCharacterSlot);
		return false;
	}
	m_pEntity = &entity;
	m_profile = profile;

	const TagID characterContextId = pControllerDef->m_scopeContexts.Find("Character");
	m_idleFragmentId = pControllerDef->m_fragmentIDs.Find("Idle");
	m_moveFragmentId = pControllerDef->m_fragmentIDs.Find("Move");
	m_moveToIdleFragmentId = pControllerDef->m_fragmentIDs.Find("Move2Idle");
	m_recoveryPrayerEnterFragmentId = pControllerDef->m_fragmentIDs.Find("RecoveryPrayerEnter");
	m_recoveryPrayerLoopFragmentId = pControllerDef->m_fragmentIDs.Find("RecoveryPrayerLoop");
	m_recoveryPrayerLeaveFragmentId = pControllerDef->m_fragmentIDs.Find("RecoveryPrayerLeave");
	m_motionTurnFragmentId = pControllerDef->m_fragmentIDs.Find("MotionTurn");
	m_aimPoseFragmentId = pControllerDef->m_fragmentIDs.Find("aimPose");
	m_attackPushReactionFragmentId = pControllerDef->m_fragmentIDs.Find("AttackPushReaction");
	m_hitReactionFragmentId = pControllerDef->m_fragmentIDs.Find("HitReaction");
	m_injuredFallTransitionFragmentId = pControllerDef->m_fragmentIDs.Find("InjuredFallTransition");
	m_equipKnifeFragmentId = pControllerDef->m_fragmentIDs.Find("EquipKnife");
	m_unequipKnifeFragmentId = pControllerDef->m_fragmentIDs.Find("UnequipKnife");
	m_grabEscapeHandsFragmentId = pControllerDef->m_fragmentIDs.Find("GrabEscapeHands");
	m_grabEscapeKnifeFragmentId = pControllerDef->m_fragmentIDs.Find("GrabEscapeKnife");
	m_unarmedAttackFragmentId = pControllerDef->m_fragmentIDs.Find("UnarmedAttack");
	m_knifeAttackFragmentId = pControllerDef->m_fragmentIDs.Find("KnifeAttack");
	m_polearmAttackFragmentId = pControllerDef->m_fragmentIDs.Find("PolearmAttack");
	m_futsuAttackFragmentId = pControllerDef->m_fragmentIDs.Find("FutsuAttack");
	m_chargeAttackFragmentId = pControllerDef->m_fragmentIDs.Find("ChargeAttack");
	m_futsuLauncherFragmentId = pControllerDef->m_fragmentIDs.Find("FutsuLauncher");
	m_futsuPullFragmentId = pControllerDef->m_fragmentIDs.Find("FutsuPull");
	m_stompFragmentId = pControllerDef->m_fragmentIDs.Find("Stomp");
	m_deathReactionFragmentId = pControllerDef->m_fragmentIDs.Find("DeathReaction");
	m_standTagId = pControllerDef->m_tags.Find("Stand");
	m_crouchTagId = pControllerDef->m_tags.Find("Crouch");
	m_noLanternTagId = pControllerDef->m_tags.Find("NoLantern");
	m_handLanternTagId = pControllerDef->m_tags.Find("HandLantern");
	m_unarmedTagId = pControllerDef->m_tags.Find("Unarmed");
	m_knifeTagId = pControllerDef->m_tags.Find("Knife");
	m_broomTagId = pControllerDef->m_tags.Find("Broom");
	m_spearTagId = pControllerDef->m_tags.Find("Spear");
	m_futsuTagId = pControllerDef->m_tags.Find("Futsu");
	m_gourdTagId = pControllerDef->m_tags.Find("Gourd");
	const char* comboStepTags[8] = { "Combo01", "Combo02", "Combo03", "Combo04", "Combo05", "Combo06", "Combo07", "Combo08" };
	for (int comboIndex = 0; comboIndex < 8; ++comboIndex)
		m_comboStepTagIds[comboIndex] = pControllerDef->m_tags.Find(comboStepTags[comboIndex]);
	m_leftFootUpTagId = pControllerDef->m_tags.Find("LeftFootUp");
	m_rightFootUpTagId = pControllerDef->m_tags.Find("RightFootUp");
	m_forwardSetTagId = pControllerDef->m_tags.Find("ForwardSet");
	m_backwardSetTagId = pControllerDef->m_tags.Find("BackwardSet");
	m_hitFrontTagId = pControllerDef->m_tags.Find("HitFront");
	m_hitBackTagId = pControllerDef->m_tags.Find("HitBack");
	m_hitLeftTagId = pControllerDef->m_tags.Find("HitLeft");
	m_hitRightTagId = pControllerDef->m_tags.Find("HitRight");
	m_standingHitTagId = pControllerDef->m_tags.Find("StandingHit");
	m_fallSupineTagId = pControllerDef->m_tags.Find("FallSupine");
	m_fallProneTagId = pControllerDef->m_tags.Find("FallProne");
	m_healthyTagId = pControllerDef->m_tags.Find("Healthy");
	m_injuredTagId = pControllerDef->m_tags.Find("Injured");
	m_criticalTagId = pControllerDef->m_tags.Find("Critical");
	if (characterContextId == TAG_ID_INVALID || m_idleFragmentId == FRAGMENT_ID_INVALID
		|| m_moveFragmentId == FRAGMENT_ID_INVALID || m_moveToIdleFragmentId == FRAGMENT_ID_INVALID
		|| m_recoveryPrayerEnterFragmentId == FRAGMENT_ID_INVALID || m_recoveryPrayerLoopFragmentId == FRAGMENT_ID_INVALID
		|| m_recoveryPrayerLeaveFragmentId == FRAGMENT_ID_INVALID
		|| m_motionTurnFragmentId == FRAGMENT_ID_INVALID || m_attackPushReactionFragmentId == FRAGMENT_ID_INVALID
		|| m_hitReactionFragmentId == FRAGMENT_ID_INVALID || m_injuredFallTransitionFragmentId == FRAGMENT_ID_INVALID
		|| m_equipKnifeFragmentId == FRAGMENT_ID_INVALID || m_unequipKnifeFragmentId == FRAGMENT_ID_INVALID
		|| m_grabEscapeHandsFragmentId == FRAGMENT_ID_INVALID || m_grabEscapeKnifeFragmentId == FRAGMENT_ID_INVALID
		|| m_unarmedAttackFragmentId == FRAGMENT_ID_INVALID || m_knifeAttackFragmentId == FRAGMENT_ID_INVALID
		|| m_polearmAttackFragmentId == FRAGMENT_ID_INVALID || m_futsuAttackFragmentId == FRAGMENT_ID_INVALID
		|| m_chargeAttackFragmentId == FRAGMENT_ID_INVALID || m_futsuLauncherFragmentId == FRAGMENT_ID_INVALID
		|| m_futsuPullFragmentId == FRAGMENT_ID_INVALID || m_stompFragmentId == FRAGMENT_ID_INVALID
		|| m_deathReactionFragmentId == FRAGMENT_ID_INVALID
		|| m_aimPoseFragmentId == FRAGMENT_ID_INVALID || m_standTagId == TAG_ID_INVALID
		|| m_crouchTagId == TAG_ID_INVALID || m_noLanternTagId == TAG_ID_INVALID
		|| m_handLanternTagId == TAG_ID_INVALID || m_unarmedTagId == TAG_ID_INVALID
		|| m_knifeTagId == TAG_ID_INVALID || m_broomTagId == TAG_ID_INVALID || m_spearTagId == TAG_ID_INVALID
		|| m_futsuTagId == TAG_ID_INVALID || m_gourdTagId == TAG_ID_INVALID
		|| m_comboStepTagIds[0] == TAG_ID_INVALID || m_comboStepTagIds[7] == TAG_ID_INVALID
		|| m_leftFootUpTagId == TAG_ID_INVALID
		|| m_rightFootUpTagId == TAG_ID_INVALID || m_forwardSetTagId == TAG_ID_INVALID
		|| m_backwardSetTagId == TAG_ID_INVALID || m_hitFrontTagId == TAG_ID_INVALID
		|| m_hitBackTagId == TAG_ID_INVALID || m_hitLeftTagId == TAG_ID_INVALID || m_hitRightTagId == TAG_ID_INVALID
		|| m_standingHitTagId == TAG_ID_INVALID || m_fallSupineTagId == TAG_ID_INVALID || m_fallProneTagId == TAG_ID_INVALID
		|| m_healthyTagId == TAG_ID_INVALID || m_injuredTagId == TAG_ID_INVALID || m_criticalTagId == TAG_ID_INVALID)
	{
		CryWarning(VALIDATOR_MODULE_GAME, VALIDATOR_WARNING, "Player animation: required context, fragments, or tags are missing.");
		Shutdown();
		return false;
	}

	m_pActionController->SetScopeContext(characterContextId, entity, pCharacter, pAnimationDatabase);
	// Code Modification - Player Root Motion: Always extract locator motion so the root joint stays anchored to the Entity in code-driven mode and remains consumable in root-motion mode.
	pCharacter->GetISkeletonAnim()->SetAnimationDrivenMotion(1);
	// End of Code Modification - Player Root Motion
	CPlayerLocomotionAction* pLocomotionAction = new CPlayerLocomotionAction(m_idleFragmentId);
	m_pLocomotionAction = pLocomotionAction;
	// Code Modification - Player Stance Tags: An explicit default stance keeps Mannequin selection unambiguous as more physical stances are added later.
	m_pAnimationContext->state.Set(m_standTagId, true);
	m_pAnimationContext->state.Set(m_crouchTagId, false);
	// End of Code Modification - Player Stance Tags
	// Code Modification - Player Equipment Tags: The playable house opening begins empty-handed; authored milestones grant each later equipment state.
	m_lightEquipment = EPlayerLightEquipment::NoLantern;
	m_weaponEquipment = EPlayerWeaponEquipment::Unarmed;
	m_pAnimationContext->state.Set(m_noLanternTagId, true);
	m_pAnimationContext->state.Set(m_handLanternTagId, false);
	m_pAnimationContext->state.Set(m_unarmedTagId, true);
	m_pAnimationContext->state.Set(m_knifeTagId, false);
	m_pAnimationContext->state.Set(m_broomTagId, false);
	m_pAnimationContext->state.Set(m_spearTagId, false);
	m_pAnimationContext->state.Set(m_futsuTagId, false);
	m_pAnimationContext->state.Set(m_gourdTagId, false);
	m_bGourdPresented = false;
	for (int comboIndex = 0; comboIndex < 8; ++comboIndex)
		m_pAnimationContext->state.Set(m_comboStepTagIds[comboIndex], comboIndex == 0);
	// Code Modification - Move2Idle Stop Foot: Initialize one exclusive variant so Mannequin always has a deterministic stop before the first locomotion cycle is sampled.
	m_bRightFootUpStop = false;
	m_moveToIdleStopLeg = 0.5f;
	m_pAnimationContext->state.Set(m_leftFootUpTagId, true);
	m_pAnimationContext->state.Set(m_rightFootUpTagId, false);
	m_bBackwardLocomotionSet = false;
	m_pAnimationContext->state.Set(m_forwardSetTagId, true);
	m_pAnimationContext->state.Set(m_backwardSetTagId, false);
	// Code Modification - Directional Attack Push Fragment: A default direction keeps Mannequin selection valid before the first hit.
	m_pAnimationContext->state.Set(m_hitFrontTagId, true);
	m_pAnimationContext->state.Set(m_hitBackTagId, false);
	m_pAnimationContext->state.Set(m_hitLeftTagId, false);
	m_pAnimationContext->state.Set(m_hitRightTagId, false);
	m_pAnimationContext->state.Set(m_standingHitTagId, true);
	m_pAnimationContext->state.Set(m_fallSupineTagId, false);
	m_pAnimationContext->state.Set(m_fallProneTagId, false);
	m_pAnimationContext->state.Set(m_healthyTagId, true);
	m_pAnimationContext->state.Set(m_injuredTagId, false);
	m_pAnimationContext->state.Set(m_criticalTagId, false);
	m_healthCondition = 0;
	m_hitDirection = GameCombat::EHitDirection::Front;
	// End of Code Modification - Directional Attack Push Fragment
	// End of Code Modification - Move2Idle Stop Foot
	// End of Code Modification - Player Equipment Tags
	m_pActionController->Queue(*pLocomotionAction);
	m_activeFragmentId = m_idleFragmentId;
	m_bCrouchTagActive = false;
	m_bTurningInPlace = false;
	m_lockedMotionTurnAngle = 0.0f;
	m_bAimActionActive = false;
	m_bAimTargetInitialized = false;
	m_aimPosePreparationTime = 0.0f;
	m_smoothedAimTarget = ZERO;
	m_moveToIdleParameterHoldTime = 0.0f;
	m_moveToIdleSpeed = 0.0f;
	m_moveToIdleAngle = 0.0f;
	m_moveToIdleSlope = 0.0f;
	m_bMoveToIdleActive = false;
	m_moveToIdleSourcePhase = 0.0f;
	m_moveToIdleRestartElapsedTime = 0.0f;
	m_bMoveToIdleRestartPhasePending = false;
	m_pMoveToIdlePoseContinuity = std::make_shared<CMoveToIdlePoseContinuity>();
	m_moveToIdlePoseBlendElapsed = 0.0f;
	m_moveToIdlePoseBlendDuration = 0.0f;
	m_bMoveToIdlePoseBlendActive = false;
	m_smoothedTravelSlope = 0.0f;
	m_travelSlopeRate = 0.0f;
	m_pendingLocomotionPhase = 0.0f;
	m_phaseSyncSourceAnimationId = -1;
	m_bLocomotionPhaseSyncPending = false;
	m_previousLocomotionYaw = entity.GetWorldRotation().GetRotZ();
	m_smoothedLocomotionTurnSpeed = 0.0f;
	m_locomotionTurnSpeedRate = 0.0f;
	m_bLocomotionYawInitialized = true;
	m_pActionController->Update(0.0f);
	return true;
	// End of Code Modification - Player Mannequin Locomotion
}

// Code Modification - Split Player Mannequin Profiles: The one-time Mother milestone replaces the entire authored database while preserving runtime equipment state.
bool CPlayerAnimationController::SwitchProfile(EPlayerMannequinProfile profile)
{
	if (profile == m_profile)
		return IsInitialized();
	IEntity* const pEntity = m_pEntity;
	if (!pEntity)
		return false;

	const EPlayerMannequinProfile previousProfile = m_profile;
	const EPlayerLightEquipment savedLight = m_lightEquipment;
	const EPlayerWeaponEquipment savedWeapon = m_weaponEquipment;
	const bool savedGourdPresented = m_bGourdPresented;
	if (Initialize(*pEntity, profile))
	{
		SetLightEquipment(savedLight);
		SetWeaponEquipment(savedWeapon);
		SetGourdPresented(savedGourdPresented);
		CryLogAlways("[PlayerAnimation] Switched Mannequin profile to %s.", GetProfileName());
		return true;
	}

	CryWarning(VALIDATOR_MODULE_GAME, VALIDATOR_WARNING,
		"Player animation: failed to switch to profile '%s'; restoring '%s'.",
		GetPlayerMannequinProfileDesc(profile).name, GetPlayerMannequinProfileDesc(previousProfile).name);
	if (Initialize(*pEntity, previousProfile))
	{
		SetLightEquipment(savedLight);
		SetWeaponEquipment(savedWeapon);
		SetGourdPresented(savedGourdPresented);
	}
	return false;
}
// End of Code Modification - Split Player Mannequin Profiles

void CPlayerAnimationController::Shutdown()
{
	// Code Modification - Player Mannequin Locomotion: Flush actions before releasing their context and character slot.
	// Code Modification - Player Foot IK: Release pose modifiers before freeing the character slot they reference.
	if (m_pFootPoseAligner)
		m_pFootPoseAligner->Clear();
	m_pFootPoseAligner.reset();
	m_pMoveToIdlePoseContinuity.reset();
	m_bFootIKInitializationWarningIssued = false;
	// End of Code Modification - Player Foot IK
	if (m_pActionController)
	{
		m_pActionController->Flush();
	}
	m_pLocomotionAction = nullptr;
	m_pAimAction = nullptr;
	if (m_pActionController)
	{
		m_pActionController->Release();
		m_pActionController = nullptr;
	}
	delete m_pAnimationContext;
	m_pAnimationContext = nullptr;
	if (m_pEntity)
	{
		m_pEntity->FreeSlot(kPlayerCharacterSlot);
	}
	m_pEntity = nullptr;
	m_idleFragmentId = FRAGMENT_ID_INVALID;
	m_moveFragmentId = FRAGMENT_ID_INVALID;
	m_moveToIdleFragmentId = FRAGMENT_ID_INVALID;
	m_recoveryPrayerEnterFragmentId = FRAGMENT_ID_INVALID;
	m_recoveryPrayerLoopFragmentId = FRAGMENT_ID_INVALID;
	m_recoveryPrayerLeaveFragmentId = FRAGMENT_ID_INVALID;
	m_motionTurnFragmentId = FRAGMENT_ID_INVALID;
	m_aimPoseFragmentId = FRAGMENT_ID_INVALID;
	m_attackPushReactionFragmentId = FRAGMENT_ID_INVALID;
	m_hitReactionFragmentId = FRAGMENT_ID_INVALID;
	m_injuredFallTransitionFragmentId = FRAGMENT_ID_INVALID;
	m_equipKnifeFragmentId = FRAGMENT_ID_INVALID;
	m_unequipKnifeFragmentId = FRAGMENT_ID_INVALID;
	m_grabEscapeHandsFragmentId = FRAGMENT_ID_INVALID;
	m_grabEscapeKnifeFragmentId = FRAGMENT_ID_INVALID;
	m_unarmedAttackFragmentId = FRAGMENT_ID_INVALID;
	m_knifeAttackFragmentId = FRAGMENT_ID_INVALID;
	m_polearmAttackFragmentId = FRAGMENT_ID_INVALID;
	m_futsuAttackFragmentId = FRAGMENT_ID_INVALID;
	m_chargeAttackFragmentId = FRAGMENT_ID_INVALID;
	m_futsuLauncherFragmentId = FRAGMENT_ID_INVALID;
	m_futsuPullFragmentId = FRAGMENT_ID_INVALID;
	m_stompFragmentId = FRAGMENT_ID_INVALID;
	m_deathReactionFragmentId = FRAGMENT_ID_INVALID;
	m_standTagId = TAG_ID_INVALID;
	m_crouchTagId = TAG_ID_INVALID;
	m_noLanternTagId = TAG_ID_INVALID;
	m_handLanternTagId = TAG_ID_INVALID;
	m_unarmedTagId = TAG_ID_INVALID;
	m_knifeTagId = TAG_ID_INVALID;
	m_broomTagId = TAG_ID_INVALID;
	m_spearTagId = TAG_ID_INVALID;
	m_futsuTagId = TAG_ID_INVALID;
	m_gourdTagId = TAG_ID_INVALID;
	for (TagID& comboTagId : m_comboStepTagIds) comboTagId = TAG_ID_INVALID;
	m_leftFootUpTagId = TAG_ID_INVALID;
	m_rightFootUpTagId = TAG_ID_INVALID;
	m_forwardSetTagId = TAG_ID_INVALID;
	m_backwardSetTagId = TAG_ID_INVALID;
	m_hitFrontTagId = TAG_ID_INVALID;
	m_hitBackTagId = TAG_ID_INVALID;
	m_hitLeftTagId = TAG_ID_INVALID;
	m_hitRightTagId = TAG_ID_INVALID;
	m_standingHitTagId = TAG_ID_INVALID;
	m_fallSupineTagId = TAG_ID_INVALID;
	m_fallProneTagId = TAG_ID_INVALID;
	m_healthyTagId = TAG_ID_INVALID;
	m_injuredTagId = TAG_ID_INVALID;
	m_criticalTagId = TAG_ID_INVALID;
	m_healthCondition = 0;
	m_activeFragmentId = FRAGMENT_ID_INVALID;
	m_bCrouchTagActive = false;
	m_hitDirection = GameCombat::EHitDirection::Front;
	m_bTurningInPlace = false;
	m_lockedMotionTurnAngle = 0.0f;
	m_bAimActionActive = false;
	m_bAimTargetInitialized = false;
	m_aimPosePreparationTime = 0.0f;
	m_smoothedAimTarget = ZERO;
	m_moveToIdleParameterHoldTime = 0.0f;
	m_moveToIdleSpeed = 0.0f;
	m_moveToIdleAngle = 0.0f;
	m_moveToIdleSlope = 0.0f;
	m_bMoveToIdleActive = false;
	m_smoothedTravelSlope = 0.0f;
	m_travelSlopeRate = 0.0f;
	m_bRightFootUpStop = false;
	m_moveToIdleStopLeg = 0.5f;
	m_moveToIdleSourcePhase = 0.0f;
	m_moveToIdleRestartElapsedTime = 0.0f;
	m_bMoveToIdleRestartPhasePending = false;
	m_moveToIdlePoseBlendElapsed = 0.0f;
	m_moveToIdlePoseBlendDuration = 0.0f;
	m_bMoveToIdlePoseBlendActive = false;
	m_bBackwardLocomotionSet = false;
	m_pendingLocomotionPhase = 0.0f;
	m_phaseSyncSourceAnimationId = -1;
	m_bLocomotionPhaseSyncPending = false;
	m_previousLocomotionYaw = 0.0f;
	m_smoothedLocomotionTurnSpeed = 0.0f;
	m_locomotionTurnSpeedRate = 0.0f;
	m_bLocomotionYawInitialized = false;
	// End of Code Modification - Player Mannequin Locomotion
}

// Code Modification - Editor Mannequin Lifecycle: Keep the character slot and Action Controller alive across Sandbox runs while clearing transient actions.
// Destroying and reloading the same runtime character during ENTITY_EVENT_RESET leaves the restored editor entity displaying its bind pose on the next run.
void CPlayerAnimationController::ResetForEditorGameMode()
{
	if (!m_pActionController || !m_pAnimationContext || !m_pLocomotionAction)
		return;

	if (m_pAimAction)
		m_pAimAction->ForceFinish();
	m_pAimAction = nullptr;
	m_bAimActionActive = false;
	m_bAimTargetInitialized = false;
	m_aimPosePreparationTime = 0.0f;
	m_smoothedAimTarget = ZERO;

	if (m_pFootPoseAligner)
		m_pFootPoseAligner->Clear();

	// Code Modification - Editor Animation Queue Reset: Sandbox preserves this CharacterInstance across Game Mode runs.
	// Remove every animation left by the previous run before requeuing Idle, otherwise the zero-time editor reset
	// accumulates two transitions per cycle until CryAnimation rejects new entries at its sixteen-animation limit.
	if (m_pEntity)
	{
		if (ICharacterInstance* pCharacter = m_pEntity->GetCharacter(kPlayerCharacterSlot))
			pCharacter->GetISkeletonAnim()->StopAnimationsAllLayers();
	}
	// End of Code Modification - Editor Animation Queue Reset

	// Code Modification - Editor Idle Reinstallation: Clearing the skeleton FIFO leaves the old action logically installed even though it no longer owns a pose.
	// Replace only the locomotion action so Idle is installed immediately at spawn instead of waiting for the first WASD fragment change to leave the bind pose.
	m_pLocomotionAction->ForceFinish();
	CPlayerLocomotionAction* pIdleLocomotionAction = new CPlayerLocomotionAction(m_idleFragmentId);
	m_pLocomotionAction = pIdleLocomotionAction;
	m_pActionController->Queue(*pIdleLocomotionAction);
	// End of Code Modification - Editor Idle Reinstallation
	m_activeFragmentId = m_idleFragmentId;
	m_bTurningInPlace = false;
	m_lockedMotionTurnAngle = 0.0f;
	m_bMoveToIdleActive = false;
	m_moveToIdleParameterHoldTime = 0.0f;
	m_moveToIdleSpeed = 0.0f;
	m_moveToIdleAngle = 0.0f;
	m_moveToIdleSlope = 0.0f;
	m_moveToIdleSourcePhase = 0.0f;
	m_moveToIdleRestartElapsedTime = 0.0f;
	m_bMoveToIdleRestartPhasePending = false;
	m_moveToIdlePoseBlendElapsed = 0.0f;
	m_moveToIdlePoseBlendDuration = 0.0f;
	m_bMoveToIdlePoseBlendActive = false;
	m_smoothedTravelSlope = 0.0f;
	m_travelSlopeRate = 0.0f;
	m_pendingLocomotionPhase = 0.0f;
	m_phaseSyncSourceAnimationId = -1;
	m_bLocomotionPhaseSyncPending = false;
	m_smoothedLocomotionTurnSpeed = 0.0f;
	m_locomotionTurnSpeedRate = 0.0f;
	m_bLocomotionYawInitialized = false;
	m_pActionController->Update(0.0f);
}
// End of Code Modification - Editor Mannequin Lifecycle

QuatT CPlayerAnimationController::Update(float frameTime, const Vec3& velocity, const Vec3& groundNormal,
	bool bIsGrounded, bool bHasMovementInput, bool bIsCrouching, float requestedTurnAngle, bool bAllowTurnInPlace,
	bool bIsAiming, const Vec3& aimTarget, EPlayerAnimationMovementMode movementMode,
	GameCombat::ECombatAction combatAction, GameCombat::EHitDirection hitDirection, GameCombat::EGroundPose groundPose,
	GameCombat::EAttackType attackType, int comboStep, float healthRatio, EPlayerRecoveryPrayerPhase recoveryPrayerPhase)
{
	if (!m_pActionController || !m_pAnimationContext || !m_pEntity || !m_pLocomotionAction)
		return QuatT(IDENTITY);

	ICharacterInstance* pCharacter = m_pEntity->GetCharacter(kPlayerCharacterSlot);
	if (!pCharacter)
		return QuatT(IDENTITY);

	// Code Modification - Player Mannequin Locomotion: Drive the existing combined blendspaces from the physical player's resolved velocity.
	Vec3 horizontalVelocity(velocity.x, velocity.y, 0.0f);
	const float travelSpeed = horizontalVelocity.GetLength2D();
	// Code Modification - Player Move2Idle Transition: Input release selects Idle while physical momentum still supplies the stop blendspace's authored speed and direction.
	// Waiting for code velocity to reach zero would collapse Move2Idle onto its idle sample and hide the braking animation.
	// Input, rather than the still-ramping smoothed velocity, owns fragment interruption so pressing movement can never leave Move2Idle frozen on its final frame.
	const bool bAttackPushReaction = combatAction == GameCombat::ECombatAction::AttackPushReaction;
	const bool bStandingHitReaction = combatAction == GameCombat::ECombatAction::Stunned;
	const bool bInjuredFallTransition = combatAction == GameCombat::ECombatAction::InjuredFallTransition;
	const bool bGrabEscape = combatAction == GameCombat::ECombatAction::GrabEscapeHands || combatAction == GameCombat::ECombatAction::GrabEscapeKnife;
	const bool bEquipmentTransition = combatAction == GameCombat::ECombatAction::EquipKnife || combatAction == GameCombat::ECombatAction::UnequipKnife;
	const bool bSpecialAttack = GameCombat::IsAttackSequence(combatAction);
	// Code Modification - Animation-Ready Combo Slots: One exclusive tag selects up to eight authored variants inside each weapon fragment.
	const int activeComboStep = CLAMP(comboStep, 0, 7);
	for (int comboIndex = 0; comboIndex < 8; ++comboIndex)
		m_pAnimationContext->state.Set(m_comboStepTagIds[comboIndex], comboIndex == activeComboStep);
	// End of Code Modification - Animation-Ready Combo Slots
	const bool bFullBodyHitReaction = bAttackPushReaction || bStandingHitReaction || bInjuredFallTransition || bGrabEscape || bEquipmentTransition || bSpecialAttack;
	const bool bRecoveryPrayerOwnsFullBody = recoveryPrayerPhase != EPlayerRecoveryPrayerPhase::Inactive;
	const bool bShouldMove = bIsGrounded && bHasMovementInput && !bFullBodyHitReaction && !bRecoveryPrayerOwnsFullBody;
	// End of Code Modification - Player Move2Idle Transition
	// Code Modification - Player MotionTurn: Hysteresis prevents fragment chatter near zero while movement always cancels turn-in-place immediately.
	const float startAngle = DEG2RAD(CLAMP(g_playerMotionTurnStartAngle, 1.0f, 179.0f));
	const float stopAngle = DEG2RAD(CLAMP(g_playerMotionTurnStopAngle, 0.1f, RAD2DEG(startAngle) - 0.1f));
	const bool bWasTurningInPlace = m_bTurningInPlace;
	const float turnThreshold = bWasTurningInPlace ? stopAngle : startAngle;
	// Code Modification - Aim-Before-Turn Priority: A newly requested aim pose receives its blend-in window before MotionTurn can rotate the full body.
	const bool bAimPoseRequested = bIsAiming && m_lightEquipment == EPlayerLightEquipment::HandLantern;
	if (bAimPoseRequested)
		m_aimPosePreparationTime = min(kAimPosePreparationDuration, m_aimPosePreparationTime + max(0.0f, frameTime));
	else
		m_aimPosePreparationTime = 0.0f;
	const bool bAimPosePrepared = !bAimPoseRequested || bWasTurningInPlace
		|| (m_aimPosePreparationTime >= kAimPosePreparationDuration
			&& GetAimPoseBlend() >= kAimPoseTurnBlendThreshold);
	// End of Code Modification - Aim-Before-Turn Priority
	// Code Modification - Move2Idle MotionTurn Isolation: Do not pre-arm a new turn behind the explicit stop fragment; preserving the previous MotionTurn behavior requires a fresh angle evaluation after braking finishes.
	const bool bMoveToIdleOwnsFullBody = m_activeFragmentId == m_moveToIdleFragmentId;
	m_bTurningInPlace = !bMoveToIdleOwnsFullBody && !bRecoveryPrayerOwnsFullBody && bAimPosePrepared
		&& bAllowTurnInPlace && bIsGrounded && !bShouldMove
		&& fabs_tpl(requestedTurnAngle) > turnThreshold;
	// End of Code Modification - Move2Idle MotionTurn Isolation
	// Code Modification - Root-Motion MotionTurn: Capture one stable authored step when entering MotionTurn; camera movement can request a later step but cannot steer the current root curve.
	if (m_bTurningInPlace && !bWasTurningInPlace)
	{
		const float authoredMagnitude = CLAMP(fabs_tpl(requestedTurnAngle), DEG2RAD(65.0f), DEG2RAD(130.0f));
		m_lockedMotionTurnAngle = requestedTurnAngle >= 0.0f ? authoredMagnitude : -authoredMagnitude;
	}
	else if (!m_bTurningInPlace)
	{
		m_lockedMotionTurnAngle = 0.0f;
	}
	// End of Code Modification - Root-Motion MotionTurn
	// End of Code Modification - Player MotionTurn
	float travelAngle = 0.0f;
	float travelSlope = 0.0f;
	if (travelSpeed > kMovementAnimationThreshold)
	{
		const Vec3 travelDirection = horizontalVelocity / travelSpeed;
		const Vec3 characterForward = m_pEntity->GetWorldRotation().GetColumn1().GetNormalizedSafe(Vec3(0.0f, 1.0f, 0.0f));
		travelAngle = Ang3::CreateRadZ(characterForward, travelDirection);

		const Vec3 safeGroundNormal = groundNormal.GetNormalizedSafe(Vec3(0.0f, 0.0f, 1.0f));
		const Vec3 slopeDirection = (travelDirection - safeGroundNormal * travelDirection.dot(safeGroundNormal)).GetNormalizedSafe(travelDirection);
		travelSlope = atan2f(slopeDirection.z, slopeDirection.GetLength2D());
	}

	// Code Modification - Travel Slope Smoothing: Physics must adopt a new support plane immediately, while the 3D locomotion blendspace needs temporal continuity.
	// A slower recovery prevents the uphill/downhill pose from disappearing in one frame at a ramp-to-flat seam. Direction reversals also recover first so they cannot snap through zero.
	const bool bSameSlopeDirection = travelSlope * m_smoothedTravelSlope >= 0.0f;
	const bool bEnteringOrIncreasingSlope = bSameSlopeDirection
		&& fabs_tpl(travelSlope) > fabs_tpl(m_smoothedTravelSlope);
	const float travelSlopeSmoothingTime = bEnteringOrIncreasingSlope
		? kTravelSlopeEntrySmoothingTime
		: kTravelSlopeRecoverySmoothingTime;
	SmoothCD(m_smoothedTravelSlope, m_travelSlopeRate, frameTime,
		travelSlope, travelSlopeSmoothingTime);
	// End of Code Modification - Travel Slope Smoothing

	// Code Modification - Forward/Backward Locomotion Combinations: Select complete .comb assets by travel hemisphere while hysteresis prevents fragment chatter around sideways movement.
	bool bLocomotionSetChanged = false;
	if (bShouldMove && travelSpeed > kMovementAnimationThreshold)
	{
		const float absoluteTravelAngle = fabs_tpl(travelAngle);
		const bool bUseBackwardSet = m_bBackwardLocomotionSet
			? absoluteTravelAngle > kBackwardSetExitAngle
			: absoluteTravelAngle > kBackwardSetEnterAngle;
		if (bUseBackwardSet != m_bBackwardLocomotionSet)
		{
			// Code Modification - Locomotion Set Phase Synchronization: Capture the outgoing gait clock before changing tags because the replacement .comb otherwise starts at phase zero.
			// Only an established Move fragment qualifies; entering Move from Idle must retain its normal authored start behavior.
			if (m_activeFragmentId == m_moveFragmentId)
			{
				ISkeletonAnim* pSkeletonAnimation = pCharacter->GetISkeletonAnim();
				const int animationCount = pSkeletonAnimation->GetNumAnimsInFIFO(0);
				for (int animationIndex = animationCount - 1; animationIndex >= 0; --animationIndex)
				{
					const CAnimation& locomotionAnimation = pSkeletonAnimation->GetAnimFromFIFO(0, animationIndex);
					if (locomotionAnimation.HasStaticFlag(CA_LOOP_ANIMATION) && locomotionAnimation.GetParametricSampler())
					{
						m_pendingLocomotionPhase = locomotionAnimation.GetCurrentSegmentNormalizedTime();
						m_phaseSyncSourceAnimationId = locomotionAnimation.GetAnimationId();
						m_bLocomotionPhaseSyncPending = true;
						break;
					}
				}
			}
			// End of Code Modification - Locomotion Set Phase Synchronization
			m_bBackwardLocomotionSet = bUseBackwardSet;
			m_pAnimationContext->state.Set(m_forwardSetTagId, !bUseBackwardSet);
			m_pAnimationContext->state.Set(m_backwardSetTagId, bUseBackwardSet);
			bLocomotionSetChanged = true;
		}
	}
	// End of Code Modification - Forward/Backward Locomotion Combinations

	// Code Modification - Player Move2Idle Transition: Freeze only animation sampling at the release frame; physics keeps using its original smoothed velocity and collision path.
	const bool bStartingMoveToIdle = m_activeFragmentId == m_moveFragmentId && !bShouldMove
		&& bIsGrounded && travelSpeed > kMovementAnimationThreshold;
	if (bStartingMoveToIdle)
	{
		// Code Modification - Move2Idle Stop Foot: Port GameSDK's locomotion-phase test before replacing Move, while its looping parametric animation is still available in the FIFO.
		bool bRightFootUp = !m_bRightFootUpStop;
		float locomotionPhase = m_moveToIdleSourcePhase;
		const int animationCount = pCharacter->GetISkeletonAnim()->GetNumAnimsInFIFO(0);
		if (animationCount > 0)
		{
			const CAnimation& movementAnimation = pCharacter->GetISkeletonAnim()->GetAnimFromFIFO(0, animationCount - 1);
			if (movementAnimation.HasStaticFlag(CA_LOOP_ANIMATION) && movementAnimation.GetParametricSampler())
			{
				locomotionPhase = movementAnimation.GetCurrentSegmentNormalizedTime();
				// The outer quarters have the left foot planted, so the right leg must use the RU stop; the middle half selects LU.
				bRightFootUp = locomotionPhase < 0.25f || locomotionPhase > 0.75f;
			}
		}
		m_bRightFootUpStop = bRightFootUp;
		m_moveToIdleStopLeg = bRightFootUp ? -0.5f : 0.5f;
		m_moveToIdleSourcePhase = locomotionPhase;
		m_pAnimationContext->state.Set(m_leftFootUpTagId, !bRightFootUp);
		m_pAnimationContext->state.Set(m_rightFootUpTagId, bRightFootUp);
		// End of Code Modification - Move2Idle Stop Foot
		m_bMoveToIdleActive = true;
		m_moveToIdleParameterHoldTime = kMoveToIdleParameterHoldDuration;
		m_moveToIdleSpeed = travelSpeed;
		m_moveToIdleAngle = travelAngle;
		m_moveToIdleSlope = m_smoothedTravelSlope;
	}
	else if (bShouldMove)
	{
		// Code Modification - Move2Idle Exit Root Continuity: Input changes the requested fragment immediately, but the authored stop keeps owning root displacement until its FIFO weight reaches zero.
		// Dropping this ownership on the input frame makes the entity switch to code velocity while the visible pelvis is still following the stop curve, which appears as a backward teleport.
		m_moveToIdleParameterHoldTime = 0.0f;
		// End of Code Modification - Move2Idle Exit Root Continuity
	}
	else
	{
		m_moveToIdleParameterHoldTime = max(0.0f, m_moveToIdleParameterHoldTime - frameTime);
	}

	// Code Modification - Move2Idle Stable Sampling: Keep the release-frame sample for the complete authored stop, matching GameSDK's last-movement-parameter preservation.
	// Letting the timer expire inside the fragment reselects its idle sample early and makes pelvis/root alignment collapse backward before Idle is requested.
	const bool bHoldMoveToIdleSample = !bShouldMove && (m_bMoveToIdleActive || m_moveToIdleParameterHoldTime > 0.0f);
	const float animationTravelSpeed = bHoldMoveToIdleSample ? m_moveToIdleSpeed : travelSpeed;
	const float animationTravelAngle = bHoldMoveToIdleSample ? m_moveToIdleAngle : travelAngle;
	const float animationTravelSlope = bHoldMoveToIdleSample ? m_moveToIdleSlope : m_smoothedTravelSlope;
	// End of Code Modification - Player Move2Idle Transition

	// Code Modification - GameSDK Curved Locomotion: Convert this frame's physical heading change into the TurnSpeed dimension used by the complete forward/backward .comb assets.
	// The GameSDK attenuates this value outside forward travel because a strafe sample should not receive the opposite curved-gait correction merely from its large TravelAngle.
	const float currentLocomotionYaw = m_pEntity->GetWorldRotation().GetRotZ();
	float locomotionTurnSpeed = 0.0f;
	if (m_bLocomotionYawInitialized && bShouldMove && frameTime > 0.0001f)
	{
		float yawDelta = currentLocomotionYaw - m_previousLocomotionYaw;
		while (yawDelta > gf_PI) yawDelta -= gf_PI2;
		while (yawDelta < -gf_PI) yawDelta += gf_PI2;
		locomotionTurnSpeed = yawDelta / frameTime;

		const float minimumFullTurnAngle = DEG2RAD(10.0f);
		const float zeroTurnAngle = DEG2RAD(40.0f);
		const float turnScale = 1.0f - CLAMP(
			(fabs_tpl(travelAngle) - minimumFullTurnAngle) / (zeroTurnAngle - minimumFullTurnAngle), 0.0f, 1.0f);
		locomotionTurnSpeed *= turnScale;
	}
	m_previousLocomotionYaw = currentLocomotionYaw;
	m_bLocomotionYawInitialized = true;
	SmoothCD(m_smoothedLocomotionTurnSpeed, m_locomotionTurnSpeedRate, frameTime,
		locomotionTurnSpeed, kLocomotionTurnSmoothingTime);
	const float animationTurnSpeed = m_smoothedLocomotionTurnSpeed * kLocomotionTurnSpeedScale;
	// End of Code Modification - GameSDK Curved Locomotion

	ISkeletonAnim* pSkeletonAnimation = pCharacter->GetISkeletonAnim();
	pSkeletonAnimation->SetDesiredMotionParam(eMotionParamID_TravelSpeed, animationTravelSpeed, frameTime);
	pSkeletonAnimation->SetDesiredMotionParam(eMotionParamID_TravelAngle, animationTravelAngle, frameTime);
	pSkeletonAnimation->SetDesiredMotionParam(eMotionParamID_TravelSlope, animationTravelSlope, frameTime);
	pSkeletonAnimation->SetDesiredMotionParam(eMotionParamID_StopLeg, m_moveToIdleStopLeg, frameTime);
	pSkeletonAnimation->SetDesiredMotionParam(eMotionParamID_TurnSpeed, animationTurnSpeed, frameTime);
	// Code Modification - GameSDK MotionTurn Parameterization: Once a turn triggers, keep the blendspace away from its idle center so even a small body correction produces a readable planted-foot step.
	float authoredTurnAngle = 0.0f;
	if (m_bTurningInPlace)
		authoredTurnAngle = m_lockedMotionTurnAngle;
	pSkeletonAnimation->SetDesiredMotionParam(eMotionParamID_TurnAngle, authoredTurnAngle, frameTime);
	// End of Code Modification - GameSDK MotionTurn Parameterization
	// Code Modification - Code-Driven MotionTurn Synchronization: Match the turn layer's playback rate to the configured physical yaw speed while root-motion mode preserves authored timing.
	const float turnSpeedBias = m_bTurningInPlace ? CalculateMotionTurnSpeedBias(fabs_tpl(m_lockedMotionTurnAngle)) : 1.0f;
	const float codeSpeedScale = movementMode == EPlayerAnimationMovementMode::CodeDriven
		? CLAMP(g_playerMotionTurnCodeYawSpeed / 270.0f, 0.25f, 3.0f) : 1.0f;
	const float motionTurnPlaybackScale = m_bTurningInPlace ? turnSpeedBias * codeSpeedScale : 1.0f;
	// Code Modification - Recovery Prayer Playback Tuning: Scale the full-body layer so designers can shorten commitment animations without altering source CAF timing or the normalized gameplay thresholds that depend on them.
	float fullBodyPlaybackScale = motionTurnPlaybackScale;
	if (recoveryPrayerPhase == EPlayerRecoveryPrayerPhase::Enter)
		fullBodyPlaybackScale = CLAMP(PlayerTuning::g_playerRecoveryPrayerEnterPlaybackSpeed, 1.0f, 3.0f);
	else if (recoveryPrayerPhase == EPlayerRecoveryPrayerPhase::Leave)
		fullBodyPlaybackScale = CLAMP(PlayerTuning::g_playerRecoveryPrayerLeavePlaybackSpeed, 1.0f, 3.0f);
	pSkeletonAnimation->SetLayerPlaybackScale(0, fullBodyPlaybackScale);
	// End of Code Modification - Recovery Prayer Playback Tuning
	// End of Code Modification - Code-Driven MotionTurn Synchronization

	// Code Modification - Player Move2Idle Fragment: The stop is an explicit state and reaches Idle only after its authored non-looping fragment completes.
	const bool bMoveToIdleFinished = m_activeFragmentId == m_moveToIdleFragmentId
		&& static_cast<CPlayerLocomotionAction*>(m_pLocomotionAction.get())->HasReachedFragmentBlendOutWindow();
	// Code Modification - Player Health Condition: Real combat HP selects replaceable Mannequin variants for idle, locomotion, and future transitions.
	const uint8 healthCondition = healthRatio <= 0.25f ? 2 : (healthRatio <= 0.60f ? 1 : 0);
	const bool bHealthConditionChanged = healthCondition != m_healthCondition;
	if (bHealthConditionChanged)
	{
		m_pAnimationContext->state.Set(m_healthyTagId, healthCondition == 0);
		m_pAnimationContext->state.Set(m_injuredTagId, healthCondition == 1);
		m_pAnimationContext->state.Set(m_criticalTagId, healthCondition == 2);
		m_healthCondition = healthCondition;
	}
	// End of Code Modification - Player Health Condition
	// Code Modification - Directional Attack Push Fragment: Gameplay selects the reaction family and local direction; animation content remains editor-owned.
	const bool bHitDirectionChanged = hitDirection != m_hitDirection;
	if (bHitDirectionChanged)
	{
		m_pAnimationContext->state.Set(m_hitFrontTagId, hitDirection == GameCombat::EHitDirection::Front);
		m_pAnimationContext->state.Set(m_hitBackTagId, hitDirection == GameCombat::EHitDirection::Back);
		m_pAnimationContext->state.Set(m_hitLeftTagId, hitDirection == GameCombat::EHitDirection::Left);
		m_pAnimationContext->state.Set(m_hitRightTagId, hitDirection == GameCombat::EHitDirection::Right);
		m_hitDirection = hitDirection;
	}
	m_pAnimationContext->state.Set(m_standingHitTagId, bStandingHitReaction);
	m_pAnimationContext->state.Set(m_fallSupineTagId, bInjuredFallTransition && groundPose == GameCombat::EGroundPose::Supine);
	m_pAnimationContext->state.Set(m_fallProneTagId, bInjuredFallTransition && groundPose == GameCombat::EGroundPose::Prone);
	FragmentID requestedFragmentId = m_idleFragmentId;
	// Code Modification - Player Death Reaction Fragment: Death has highest full-body priority and remains a normal Mannequin fragment that designers can replace without touching combat code.
	if (combatAction == GameCombat::ECombatAction::DeathReaction)
		requestedFragmentId = m_deathReactionFragmentId;
	else if (combatAction == GameCombat::ECombatAction::EquipKnife)
		requestedFragmentId = m_equipKnifeFragmentId;
	else if (combatAction == GameCombat::ECombatAction::UnequipKnife)
		requestedFragmentId = m_unequipKnifeFragmentId;
	else if (combatAction == GameCombat::ECombatAction::GrabEscapeKnife)
		requestedFragmentId = m_grabEscapeKnifeFragmentId;
	else if (combatAction == GameCombat::ECombatAction::GrabEscapeHands)
		requestedFragmentId = m_grabEscapeHandsFragmentId;
	else if (bSpecialAttack && attackType == GameCombat::EAttackType::Stomp)
		requestedFragmentId = m_stompFragmentId;
	else if (bSpecialAttack && attackType == GameCombat::EAttackType::Knife)
		requestedFragmentId = m_knifeAttackFragmentId;
	else if (bSpecialAttack && attackType == GameCombat::EAttackType::Polearm)
		requestedFragmentId = m_polearmAttackFragmentId;
	else if (bSpecialAttack && attackType == GameCombat::EAttackType::Futsu)
		requestedFragmentId = m_futsuAttackFragmentId;
	else if (bSpecialAttack && attackType == GameCombat::EAttackType::Charge)
		requestedFragmentId = m_chargeAttackFragmentId;
	else if (bSpecialAttack && attackType == GameCombat::EAttackType::Launcher)
		requestedFragmentId = m_futsuLauncherFragmentId;
	else if (bSpecialAttack && attackType == GameCombat::EAttackType::FutsuPull)
		requestedFragmentId = m_futsuPullFragmentId;
	else if (bSpecialAttack)
		requestedFragmentId = m_unarmedAttackFragmentId;
	else if (bInjuredFallTransition)
		requestedFragmentId = m_injuredFallTransitionFragmentId;
	else if (bAttackPushReaction)
		requestedFragmentId = m_attackPushReactionFragmentId;
	else if (bStandingHitReaction)
		requestedFragmentId = m_hitReactionFragmentId;
	else if (recoveryPrayerPhase == EPlayerRecoveryPrayerPhase::Enter)
		requestedFragmentId = m_recoveryPrayerEnterFragmentId;
	else if (recoveryPrayerPhase == EPlayerRecoveryPrayerPhase::Loop)
		requestedFragmentId = m_recoveryPrayerLoopFragmentId;
	else if (recoveryPrayerPhase == EPlayerRecoveryPrayerPhase::Leave)
		requestedFragmentId = m_recoveryPrayerLeaveFragmentId;
	else if (bShouldMove)
		requestedFragmentId = m_moveFragmentId;
	else if (bStartingMoveToIdle || (m_activeFragmentId == m_moveToIdleFragmentId && !bMoveToIdleFinished))
		requestedFragmentId = m_moveToIdleFragmentId;
	else if (m_bTurningInPlace)
		requestedFragmentId = m_motionTurnFragmentId;
	// End of Code Modification - Player Move2Idle Fragment
	const bool bTagChanged = bIsCrouching != m_bCrouchTagActive;
	// Code Modification - Crouch Move2Idle Interruption: Entering crouch is a deliberate stance change, so an in-progress standing stop yields directly to crouched Idle instead of finishing above an already-shortened collider.
	if (bTagChanged && bIsCrouching && m_activeFragmentId == m_moveToIdleFragmentId
		&& requestedFragmentId == m_moveToIdleFragmentId)
	{
		requestedFragmentId = m_idleFragmentId;
	}
	// End of Code Modification - Crouch Move2Idle Interruption
	if (bTagChanged)
	{
		// Code Modification - Player Stance Tags: Keep the mutually exclusive stance explicit so every locomotion fragment has a clear physical state.
		m_pAnimationContext->state.Set(m_standTagId, !bIsCrouching);
		m_pAnimationContext->state.Set(m_crouchTagId, bIsCrouching);
		// End of Code Modification - Player Stance Tags
		m_bCrouchTagActive = bIsCrouching;
	}
	if (requestedFragmentId != m_activeFragmentId || bTagChanged || bLocomotionSetChanged || bHealthConditionChanged
		|| (bFullBodyHitReaction && bHitDirectionChanged))
	{
		CPlayerLocomotionAction* pCurrentLocomotionAction = static_cast<CPlayerLocomotionAction*>(m_pLocomotionAction.get());
		// Code Modification - Independent One-Shot Interruption: A non-TrumpSelf request on the same action correctly preserves normal locomotion handoffs,
		// but an independent Move2Idle or PrayerLeave cannot accept that equal-priority request until it finishes. Replace only this interruption with a fresh
		// locomotion action: the old action exits through the scope while the new Move action enters immediately, so Mannequin crossfades two evaluated poses
		// instead of either waiting for the stop or replacing its fragment in place.
		// RecoveryPrayerEnter must also be interruptible: a tap crossfades to locomotion, while accelerated playback must hand off to Loop when the visible clip ends instead of waiting on the unscaled action clock.
		const bool bInterruptingPrayerEnter = m_activeFragmentId == m_recoveryPrayerEnterFragmentId
			&& (requestedFragmentId == m_idleFragmentId || requestedFragmentId == m_moveFragmentId
				|| requestedFragmentId == m_recoveryPrayerLoopFragmentId);
		const bool bInterruptingIndependentOneShot = bInterruptingPrayerEnter
			|| (m_activeFragmentId == m_moveToIdleFragmentId
				&& (requestedFragmentId == m_idleFragmentId || requestedFragmentId == m_moveFragmentId))
			|| (m_activeFragmentId == m_recoveryPrayerLeaveFragmentId
				&& (requestedFragmentId == m_idleFragmentId || requestedFragmentId == m_moveFragmentId));
		if (bInterruptingIndependentOneShot)
		{
			_smart_ptr<IAction> pOutgoingLocomotionAction = m_pLocomotionAction;
			if (m_activeFragmentId == m_moveToIdleFragmentId && requestedFragmentId == m_moveFragmentId
				&& m_pMoveToIdlePoseContinuity)
			{
				m_pMoveToIdlePoseContinuity->Capture(*pCharacter);
				m_moveToIdlePoseBlendElapsed = 0.0f;
				m_moveToIdlePoseBlendDuration = 0.0f;
				m_bMoveToIdlePoseBlendActive = true;
			}
			if (m_activeFragmentId == m_moveToIdleFragmentId && requestedFragmentId == m_moveFragmentId)
			{
				m_moveToIdleRestartElapsedTime = pOutgoingLocomotionAction->GetStatus() == IAction::Installed
					? pOutgoingLocomotionAction->GetRootScope().GetFragmentTime() : 0.0f;
				m_bMoveToIdleRestartPhasePending = true;
			}
			pOutgoingLocomotionAction->ForceFinish();

			CPlayerLocomotionAction* pIncomingLocomotionAction = new CPlayerLocomotionAction(requestedFragmentId);
			m_pLocomotionAction = pIncomingLocomotionAction;
			m_pActionController->Queue(*pIncomingLocomotionAction);
		}
		else
		{
			pCurrentLocomotionAction->RequestFragment(requestedFragmentId);
		}
		// Code Modification - Crouch Stance Pose Transition: Blend from the exact evaluated pre-toggle skeleton for a fixed half-second so entering and leaving crouch remain equally smooth without slowing unrelated Idle/Move fragment changes.
		if (bTagChanged && m_pMoveToIdlePoseContinuity)
		{
			m_pMoveToIdlePoseContinuity->Capture(*pCharacter);
			m_moveToIdlePoseBlendElapsed = 0.0f;
			m_moveToIdlePoseBlendDuration = 0.50f;
			m_bMoveToIdlePoseBlendActive = true;
		}
		// End of Code Modification - Crouch Stance Pose Transition
		// End of Code Modification - Independent One-Shot Interruption
		m_activeFragmentId = requestedFragmentId;
	}
	// Code Modification - Move2Idle Exit Root Continuity: A Move request does not clear the stop state yet because Mannequin may still be crossfading its FullRootPriority animation.
	if (requestedFragmentId == m_moveToIdleFragmentId)
		m_bMoveToIdleActive = true;
	else if (requestedFragmentId != m_moveFragmentId && requestedFragmentId != m_idleFragmentId)
		m_bMoveToIdleActive = false;
	// End of Code Modification - Move2Idle Exit Root Continuity

	// Code Modification - Player Hand Lantern Aim Pose: Mirror GameSDK's persistent aim scope only while the hand lantern is equipped and aiming is requested.
	// The aim scope remains alive through MotionTurn because the turn now waits for its initial blend instead of removing the pose when the target is behind the character.
	// Code Modification - Death Reaction Layer Ownership: Remove the lantern aim overlay so the authored full-body collapse reaches ragdoll without an upright arm pose fighting it.
	const bool bShouldAim = bAimPoseRequested && !bRecoveryPrayerOwnsFullBody
		&& combatAction != GameCombat::ECombatAction::DeathReaction;
	// End of Code Modification - Death Reaction Layer Ownership
	if (bShouldAim)
	{
		if (!m_bAimActionActive)
		{
			CPlayerAimAction* pAimAction = new CPlayerAimAction(m_aimPoseFragmentId);
			m_pAimAction = pAimAction;
			m_pActionController->Queue(*pAimAction);
			m_bAimActionActive = true;
		}
	}
	else if (m_bAimActionActive)
	{
		m_pAimAction->ForceFinish();
		m_pAimAction = nullptr;
		m_bAimActionActive = false;
	}
	if (!bShouldAim)
		m_bAimTargetInitialized = false;
	// End of Code Modification - Player Hand Lantern Aim Pose

	m_pActionController->Update(frameTime);
	// Code Modification - Move2Idle Per-Animation Parameter Ownership: A restart updates the skeleton-wide motion parameters for the incoming Move,
	// but the outgoing parametric stop must retain its release-frame sample while it still contributes pose and root motion. Overriding only that
	// animation's sampler mirrors GameSDK's cached transition parameters without preventing the new looping locomotion from receiving current input.
	if (m_bMoveToIdleActive && requestedFragmentId != m_moveToIdleFragmentId)
	{
		const int animationCount = pSkeletonAnimation->GetNumAnimsInFIFO(0);
		for (int animationIndex = 0; animationIndex < animationCount; ++animationIndex)
		{
			CAnimation& outgoingStop = pSkeletonAnimation->GetAnimFromFIFO(0, animationIndex);
			SParametricSampler* pStopSampler = outgoingStop.GetParametricSampler();
			if (!pStopSampler || outgoingStop.HasStaticFlag(CA_LOOP_ANIMATION)
				|| !outgoingStop.HasStaticFlag(CA_FULL_ROOT_PRIORITY))
			{
				continue;
			}

			for (uint8 dimensionIndex = 0; dimensionIndex < pStopSampler->m_numDimensions; ++dimensionIndex)
			{
				float heldParameter = pStopSampler->m_MotionParameter[dimensionIndex];
				switch (static_cast<EMotionParamID>(pStopSampler->m_MotionParameterID[dimensionIndex]))
				{
				case eMotionParamID_TravelSpeed: heldParameter = m_moveToIdleSpeed; break;
				case eMotionParamID_TravelAngle: heldParameter = m_moveToIdleAngle; break;
				case eMotionParamID_TravelSlope: heldParameter = m_moveToIdleSlope; break;
				case eMotionParamID_StopLeg: heldParameter = m_moveToIdleStopLeg; break;
				default: break;
				}
				pStopSampler->m_MotionParameter[dimensionIndex] = heldParameter;
				pStopSampler->m_MotionParameterForNextIteration[dimensionIndex] = heldParameter;
			}
		}
	}
	// End of Code Modification - Move2Idle Per-Animation Parameter Ownership
	// Code Modification - Move2Idle Restart Phase Continuity: An independent stop removes the original looping Move sample from the FIFO, so a later
	// interruption would otherwise start the new blendspace at phase zero. Advance the captured release phase by the elapsed stop time and apply it only
	// to the incoming parametric animation; Mannequin remains solely responsible for the authored transition duration and weights.
	if (m_bMoveToIdleRestartPhasePending && requestedFragmentId == m_moveFragmentId)
	{
		const int animationCount = pSkeletonAnimation->GetNumAnimsInFIFO(0);
		for (int animationIndex = animationCount - 1; animationIndex >= 0; --animationIndex)
		{
			CAnimation& incomingLocomotion = pSkeletonAnimation->GetAnimFromFIFO(0, animationIndex);
			if (incomingLocomotion.HasStaticFlag(CA_LOOP_ANIMATION) && incomingLocomotion.GetParametricSampler())
			{
				const float cycleDuration = max(0.001f, incomingLocomotion.GetExpectedTotalDurationSeconds());
				float resumedPhase = m_moveToIdleSourcePhase + (m_moveToIdleRestartElapsedTime / cycleDuration);
				resumedPhase -= floorf(resumedPhase);
				incomingLocomotion.SetCurrentSegmentNormalizedTime(resumedPhase);
				m_bMoveToIdleRestartPhasePending = false;
				break;
			}
		}
	}
	else if (requestedFragmentId != m_moveFragmentId)
	{
		m_bMoveToIdleRestartPhasePending = false;
	}
	// End of Code Modification - Move2Idle Restart Phase Continuity
	// Code Modification - Move2Idle Evaluated Pose Continuity: Follow the incoming clip's evaluated weight so captured joints and extracted root motion share one transition curve.
	if (m_bMoveToIdlePoseBlendActive && m_pMoveToIdlePoseContinuity)
	{
		float evaluatedPoseBlend = -1.0f;
		const int animationCount = pSkeletonAnimation->GetNumAnimsInFIFO(0);
		for (int animationIndex = animationCount - 1; animationIndex >= 0; --animationIndex)
		{
			const CAnimation& incomingLocomotion = pSkeletonAnimation->GetAnimFromFIFO(0, animationIndex);
			if (incomingLocomotion.HasStaticFlag(CA_LOOP_ANIMATION) && incomingLocomotion.GetParametricSampler())
			{
				m_moveToIdlePoseBlendDuration = max(0.001f, incomingLocomotion.GetTransitionTime());
				evaluatedPoseBlend = incomingLocomotion.GetTransitionWeight() * incomingLocomotion.GetPlaybackWeight();
				break;
			}
		}

		m_moveToIdlePoseBlendElapsed += max(0.0f, frameTime);
		const float fallbackPoseBlend = m_moveToIdlePoseBlendElapsed / max(0.001f, m_moveToIdlePoseBlendDuration);
		const float poseBlend = CLAMP(evaluatedPoseBlend >= 0.0f ? evaluatedPoseBlend : fallbackPoseBlend, 0.0f, 1.0f);
		m_pMoveToIdlePoseContinuity->SetTargetWeight(poseBlend);
		if (poseBlend >= 1.0f)
			m_bMoveToIdlePoseBlendActive = false;
	}
	// End of Code Modification - Move2Idle Evaluated Pose Continuity
	// Code Modification - Move2Idle Exit Root Continuity: Keep root-motion extraction synchronized with the actual animation FIFO rather than with fragment intent.
	// The outgoing stop and incoming locomotion are already weighted by Mannequin, so CalculateRelativeMovement supplies the same gradual spatial handoff as the visible pose.
	if (m_bMoveToIdleActive && requestedFragmentId != m_moveToIdleFragmentId)
	{
		bool bStopStillContributes = false;
		const int animationCount = pSkeletonAnimation->GetNumAnimsInFIFO(0);
		for (int animationIndex = 0; animationIndex < animationCount; ++animationIndex)
		{
			const CAnimation& animation = pSkeletonAnimation->GetAnimFromFIFO(0, animationIndex);
			if (animation.IsActivated() && animation.HasStaticFlag(CA_FULL_ROOT_PRIORITY)
				&& !animation.HasStaticFlag(CA_LOOP_ANIMATION) && animation.GetTransitionWeight() > 0.001f)
			{
				bStopStillContributes = true;
				break;
			}
		}
		m_bMoveToIdleActive = bStopStillContributes;
	}
	// End of Code Modification - Move2Idle Exit Root Continuity
	// Code Modification - Locomotion Set Phase Synchronization: Apply the outgoing normalized phase only after Mannequin installs a different parametric asset.
	// The transition queue then evaluates both combinations for the tunable crossfade and automatically removes the outgoing one at zero weight.
	if (m_bLocomotionPhaseSyncPending && requestedFragmentId == m_moveFragmentId)
	{
		const int animationCount = pSkeletonAnimation->GetNumAnimsInFIFO(0);
		if (animationCount > 0)
		{
			CAnimation& incomingLocomotion = pSkeletonAnimation->GetAnimFromFIFO(0, animationCount - 1);
			if (incomingLocomotion.GetAnimationId() != m_phaseSyncSourceAnimationId
				&& incomingLocomotion.HasStaticFlag(CA_LOOP_ANIMATION) && incomingLocomotion.GetParametricSampler())
			{
				const float blendTime = CLAMP(g_playerLocomotionSetBlendTime, 0.0f, 2.0f);
				incomingLocomotion.SetCurrentSegmentNormalizedTime(m_pendingLocomotionPhase);
				incomingLocomotion.SetTransitionTime(blendTime);
				incomingLocomotion.SetTransitionPriority(blendTime > 0.0f ? 0.0f : 1.0f);
				m_bLocomotionPhaseSyncPending = false;
			}
		}
	}
	else if (requestedFragmentId != m_moveFragmentId)
	{
		// A stop or full-body action owns the next pose; carrying a stale phase into a later Move would restart on an unrelated foot state.
		m_bLocomotionPhaseSyncPending = false;
	}
	// End of Code Modification - Locomotion Set Phase Synchronization
	// Code Modification - Player Hand Lantern Aim Target: Drive the pose blender directly after Mannequin updates because the stock procedural clip accepts different parameter layouts on enter and update.
	// The direct GameSDK-style target avoids the static side-facing pose caused by interpreting a Vec3 parameter as a QuatT on subsequent frames.
	if (bShouldAim)
	{
		if (!m_bAimTargetInitialized)
		{
			m_smoothedAimTarget = aimTarget;
			m_bAimTargetInitialized = true;
		}
		else
		{
			m_smoothedAimTarget += (aimTarget - m_smoothedAimTarget) * ExpSmoothingAlpha(16.0f, frameTime);
		}
		if (IAnimationPoseBlenderDir* pPoseBlenderAim = pCharacter->GetISkeletonPose()->GetIPoseBlenderAim())
			pPoseBlenderAim->SetTarget(m_smoothedAimTarget);
	}
	// End of Code Modification - Player Hand Lantern Aim Target
	// Code Modification - Death Reaction Layer Ownership: Foot IK must release planted feet while the authored collapse moves them toward the final ragdoll pose.
	UpdateFootIK(*pCharacter, frameTime, bIsGrounded && combatAction != GameCombat::ECombatAction::DeathReaction
		&& !m_bMoveToIdlePoseBlendActive);
	// End of Code Modification - Death Reaction Layer Ownership
	// Code Modification - Move2Idle Leg Continuity: Queue the captured-pose blend after Foot IK so a stale planted-foot solve cannot replace the smoothly blended pelvis, legs, and feet.
	// This ordering is restricted to the short Move2Idle interruption; normal locomotion keeps the original Foot IK path unchanged.
	if (m_bMoveToIdlePoseBlendActive && m_pMoveToIdlePoseContinuity)
		pSkeletonAnimation->PushPoseModifier(ISkeletonAnim::LayerCount - 1, m_pMoveToIdlePoseContinuity, "Move2IdlePoseContinuity");
	// End of Code Modification - Move2Idle Leg Continuity
	// Code Modification - GameSDK Root-Motion Evaluation: Calculate against the gameplay frame explicitly instead of reading GetRelMovement's character-update cache.
	// IAnimatedCharacter uses this path because direct Mannequin controllers can be updated before the character instance publishes its cached delta, which otherwise leaves the mesh to advance locally and snap back.
	return pSkeletonAnimation->CalculateRelativeMovement(max(0.0f, frameTime), 0);
	// End of Code Modification - Player Root Motion
	// End of Code Modification - Player Mannequin Locomotion
}

// Code Modification - Player Animation Debug: Read-only accessors keep HUD code independent from ActionController ownership.
float CPlayerAnimationController::GetAimPoseBlend() const
{
	if (!m_pEntity)
		return 0.0f;
	if (ICharacterInstance* pCharacter = m_pEntity->GetCharacter(kPlayerCharacterSlot))
	{
		if (IAnimationPoseBlenderDir* pPoseBlenderAim = pCharacter->GetISkeletonPose()->GetIPoseBlenderAim())
			return pPoseBlenderAim->GetBlend();
	}
	return 0.0f;
}

const char* CPlayerAnimationController::GetActiveFragmentName() const
{
	if (m_activeFragmentId == m_deathReactionFragmentId)
		return "DeathReaction";
	if (m_activeFragmentId == m_motionTurnFragmentId)
		return "MotionTurn";
	if (m_activeFragmentId == m_attackPushReactionFragmentId)
		return "AttackPushReaction";
	if (m_activeFragmentId == m_hitReactionFragmentId)
		return "HitReaction";
	if (m_activeFragmentId == m_injuredFallTransitionFragmentId)
		return "InjuredFallTransition";
	if (m_activeFragmentId == m_equipKnifeFragmentId)
		return "EquipKnife";
	if (m_activeFragmentId == m_unequipKnifeFragmentId)
		return "UnequipKnife";
	if (m_activeFragmentId == m_grabEscapeHandsFragmentId)
		return "GrabEscapeHands";
	if (m_activeFragmentId == m_grabEscapeKnifeFragmentId)
		return "GrabEscapeKnife";
	if (m_activeFragmentId == m_unarmedAttackFragmentId)
		return "UnarmedAttack";
	if (m_activeFragmentId == m_knifeAttackFragmentId)
		return "KnifeAttack";
	if (m_activeFragmentId == m_polearmAttackFragmentId)
		return "PolearmAttack";
	if (m_activeFragmentId == m_futsuAttackFragmentId)
		return "FutsuAttack";
	if (m_activeFragmentId == m_chargeAttackFragmentId)
		return "ChargeAttack";
	if (m_activeFragmentId == m_futsuLauncherFragmentId)
		return "FutsuLauncher";
	if (m_activeFragmentId == m_futsuPullFragmentId)
		return "FutsuPull";
	if (m_activeFragmentId == m_stompFragmentId)
		return "Stomp";
	if (m_activeFragmentId == m_moveFragmentId)
		return "Move";
	if (m_activeFragmentId == m_moveToIdleFragmentId)
		return "Move2Idle";
	if (m_activeFragmentId == m_recoveryPrayerEnterFragmentId)
		return "RecoveryPrayerEnter";
	if (m_activeFragmentId == m_recoveryPrayerLoopFragmentId)
		return "RecoveryPrayerLoop";
	if (m_activeFragmentId == m_recoveryPrayerLeaveFragmentId)
		return "RecoveryPrayerLeave";
	if (m_activeFragmentId == m_idleFragmentId)
		return "Idle";
	return "None";
}

// Code Modification - Mannequin Death Handoff: Query the persistent full-body action so ragdoll begins on the authored final pose instead of a fixed combat timer.
bool CPlayerAnimationController::HasDeathReactionFinished() const
{
	return m_activeFragmentId == m_deathReactionFragmentId && m_pLocomotionAction
		&& static_cast<const CPlayerLocomotionAction*>(m_pLocomotionAction.get())->HasFragmentFinished();
}
// End of Code Modification - Mannequin Death Handoff

// Code Modification - Recovery Prayer Animation State: Gameplay reads normalized Mannequin progress so release points remain stable if clip duration or playback speed changes.
bool CPlayerAnimationController::HasRecoveryPrayerFragmentFinished() const
{
	const bool bPrayerFragment = m_activeFragmentId == m_recoveryPrayerEnterFragmentId
		|| m_activeFragmentId == m_recoveryPrayerLoopFragmentId || m_activeFragmentId == m_recoveryPrayerLeaveFragmentId;
	if (!bPrayerFragment || !m_pLocomotionAction)
		return false;
	// Layer playback scaling advances the visible CAF faster than Mannequin's action timer in this engine branch, so normalized visual completion is the authoritative handoff point.
	return GetRecoveryPrayerFragmentNormalizedTime() >= 0.995f
		|| static_cast<const CPlayerLocomotionAction*>(m_pLocomotionAction.get())->HasFragmentFinished();
}

bool CPlayerAnimationController::IsRecoveryPrayerFragmentActive(EPlayerRecoveryPrayerPhase phase) const
{
	switch (phase)
	{
	case EPlayerRecoveryPrayerPhase::Enter: return m_activeFragmentId == m_recoveryPrayerEnterFragmentId;
	case EPlayerRecoveryPrayerPhase::Loop: return m_activeFragmentId == m_recoveryPrayerLoopFragmentId;
	case EPlayerRecoveryPrayerPhase::Leave: return m_activeFragmentId == m_recoveryPrayerLeaveFragmentId;
	default: return false;
	}
}

float CPlayerAnimationController::GetRecoveryPrayerFragmentDuration() const
{
	if (!m_pLocomotionAction || m_pLocomotionAction->GetStatus() != IAction::Installed)
		return 0.0f;
	const bool bPrayerFragment = m_activeFragmentId == m_recoveryPrayerEnterFragmentId
		|| m_activeFragmentId == m_recoveryPrayerLoopFragmentId || m_activeFragmentId == m_recoveryPrayerLeaveFragmentId;
	if (!bPrayerFragment)
		return 0.0f;
	float playbackScale = 1.0f;
	if (m_activeFragmentId == m_recoveryPrayerEnterFragmentId)
		playbackScale = CLAMP(PlayerTuning::g_playerRecoveryPrayerEnterPlaybackSpeed, 1.0f, 3.0f);
	else if (m_activeFragmentId == m_recoveryPrayerLeaveFragmentId)
		playbackScale = CLAMP(PlayerTuning::g_playerRecoveryPrayerLeavePlaybackSpeed, 1.0f, 3.0f);
	// Report effective visible duration so health thresholds, movement release, and sprint delay stay synchronized with the playback-speed controls.
	return m_pLocomotionAction->GetRootScope().GetFragmentDuration() / playbackScale;
}

float CPlayerAnimationController::GetRecoveryPrayerFragmentNormalizedTime() const
{
	const float duration = GetRecoveryPrayerFragmentDuration();
	return duration > 0.001f ? CLAMP(m_pLocomotionAction->GetRootScope().GetFragmentTime() / duration, 0.0f, 1.0f) : 0.0f;
}
// End of Code Modification - Recovery Prayer Animation State
// End of Code Modification - Player Animation Debug

// Code Modification - Player Equipment Tags: EmanatingLight deliberately uses NoLantern animation tags because the restored body, not an item, owns the illumination.
void CPlayerAnimationController::SetLightEquipment(EPlayerLightEquipment equipment)
{
	if (!m_pAnimationContext || equipment == m_lightEquipment)
		return;

	m_lightEquipment = equipment;
	// Floating mastery deliberately uses the free-hand animation state until a dedicated hovering-lantern asset and fragment are authored.
	m_pAnimationContext->state.Set(m_noLanternTagId, equipment != EPlayerLightEquipment::HandLantern);
	m_pAnimationContext->state.Set(m_handLanternTagId, equipment == EPlayerLightEquipment::HandLantern);
	if (m_pAimAction)
		m_pAimAction->ForceFinish();
	m_pAimAction = nullptr;
	m_bAimActionActive = false;
}

void CPlayerAnimationController::SetWeaponEquipment(EPlayerWeaponEquipment equipment)
{
	if (!m_pAnimationContext || equipment == m_weaponEquipment)
		return;

	m_weaponEquipment = equipment;
	if (!m_bGourdPresented)
	{
		m_pAnimationContext->state.Set(m_unarmedTagId, equipment == EPlayerWeaponEquipment::Unarmed);
		m_pAnimationContext->state.Set(m_knifeTagId, equipment == EPlayerWeaponEquipment::Knife);
		m_pAnimationContext->state.Set(m_broomTagId, equipment == EPlayerWeaponEquipment::Broom);
		m_pAnimationContext->state.Set(m_spearTagId, equipment == EPlayerWeaponEquipment::Spear);
		m_pAnimationContext->state.Set(m_futsuTagId, equipment == EPlayerWeaponEquipment::Futsu);
	}
}

void CPlayerAnimationController::SetGourdPresented(bool presented)
{
	if (!m_pAnimationContext || presented == m_bGourdPresented)
		return;
	m_bGourdPresented = presented;
	m_pAnimationContext->state.Set(m_gourdTagId, presented);
	m_pAnimationContext->state.Set(m_unarmedTagId, !presented && m_weaponEquipment == EPlayerWeaponEquipment::Unarmed);
	m_pAnimationContext->state.Set(m_knifeTagId, !presented && m_weaponEquipment == EPlayerWeaponEquipment::Knife);
	m_pAnimationContext->state.Set(m_broomTagId, !presented && m_weaponEquipment == EPlayerWeaponEquipment::Broom);
	m_pAnimationContext->state.Set(m_spearTagId, !presented && m_weaponEquipment == EPlayerWeaponEquipment::Spear);
	m_pAnimationContext->state.Set(m_futsuTagId, !presented && m_weaponEquipment == EPlayerWeaponEquipment::Futsu);
}
// End of Code Modification - Player Equipment Tags

// Code Modification - Player Foot IK: Recreate the GameSDK PoseAligner path explicitly because this standalone player intentionally does not own an IAnimatedCharacter.
void CPlayerAnimationController::UpdateFootIK(ICharacterInstance& character, float frameTime, bool bIsGrounded)
{
	if (!g_playerFootIK)
	{
		if (m_pFootPoseAligner)
			m_pFootPoseAligner->Clear();
		m_pFootPoseAligner.reset();
		m_bFootIKInitializationWarningIssued = false;
		return;
	}

	if (!m_pFootPoseAligner)
		CryCreateClassInstanceForInterface<IAnimationPoseAligner>(cryiidof<IAnimationPoseAligner>(), m_pFootPoseAligner);
	if (!m_pFootPoseAligner || !m_pFootPoseAligner->Initialize(*m_pEntity, &character))
	{
		if (!m_bFootIKInitializationWarningIssued)
		{
			CryWarning(VALIDATOR_MODULE_GAME, VALIDATOR_WARNING,
				"Player Foot IK: PoseAligner could not initialize; verify the pelvis, planeTargetLeft/Right, planeWeightLeft/Right, and leg IK handles.");
			m_bFootIKInitializationWarningIssued = true;
		}
		return;
	}

	m_bFootIKInitializationWarningIssued = false;
	m_pFootPoseAligner->SetRootOffsetEnable(true);
	m_pFootPoseAligner->SetBlendWeight(bIsGrounded ? 1.0f : 0.0f);
	m_pFootPoseAligner->Update(&character,
		QuatT(m_pEntity->GetWorldRotation(), m_pEntity->GetWorldPos()), max(0.0f, frameTime));
}
// End of Code Modification - Player Foot IK
