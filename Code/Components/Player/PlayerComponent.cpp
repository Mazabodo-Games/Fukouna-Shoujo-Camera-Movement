#include "PluginStdAfx.h"
#include "PlayerComponent.h"
#include "PlayerAnimation.h"
#include "PlayerTuning.h"
#include "Combat/CombatantComponent.h"
#include "Seal/GourdComponent.h"
#include "Progression/YuiProgressionComponent.h"
#include "Progression/YuiSkillTreeComponent.h"

#include <CrySchematyc/Env/Elements/EnvComponent.h>
#include <CrySchematyc/Env/Elements/EnvFunction.h>
#include <CrySchematyc/Env/IEnvRegistrar.h>
#include <CryCore/StaticInstanceList.h>

#include <DefaultComponents/Cameras/CameraComponent.h>
#include <DefaultComponents/Lights/ProjectorLightComponent.h>
#include <DefaultComponents/Lights/PointLightComponent.h>

using namespace PlayerTuning;

void CPlayerComponent::ReflectType(Schematyc::CTypeDesc<CPlayerComponent>& desc)
{
	desc.SetGUID(CPlayerComponent::GetCID());
	desc.SetEditorCategory("Game");
	desc.SetLabel("Player Component");
	desc.SetDescription("GameSDK Style Player Movement");
	desc.SetComponentFlags({ IEntityComponent::EFlags::Socket, IEntityComponent::EFlags::Attach });

	// Code Modification - Native C++ Gameplay Ownership: Schematyc reflection remains only because CRYENGINE uses it to register and instantiate this component.
	// Gameplay tuning is intentionally owned by native defaults or CVars rather than Schematyc properties.
	// End of Code Modification - Native C++ Gameplay Ownership
}

static void RegisterPlayerComponent(Schematyc::IEnvRegistrar& registrar)
{
	Schematyc::CEnvRegistrationScope scope = registrar.Scope(IEntity::GetEntityScopeGUID());
	{
		auto pComponent = SCHEMATYC_MAKE_ENV_COMPONENT(CPlayerComponent);
		pComponent->SetDescription("GameSDK Style Player Movement");
		Schematyc::CEnvRegistrationScope componentScope = scope.Register(pComponent);
		// Code Modification - Player Knife Test API: Level entities and Schematyc can grant, remove, or toggle the prototype weapon without accessing animation internals.
		auto pEquipKnife = SCHEMATYC_MAKE_ENV_FUNCTION(&CPlayerComponent::EquipKnife, "{E31C81D7-D83E-4D28-9FC8-E8C1032AB129}"_cry_guid, "EquipKnife");
		pEquipKnife->SetDescription("Equip Yui's small knife in the right hand.");
		componentScope.Register(pEquipKnife);
		auto pUnequipKnife = SCHEMATYC_MAKE_ENV_FUNCTION(&CPlayerComponent::UnequipKnife, "{C3C25235-64E8-447A-878B-9CE514C58B7F}"_cry_guid, "UnequipKnife");
		pUnequipKnife->SetDescription("Remove Yui's small knife while preserving the left-hand lantern.");
		componentScope.Register(pUnequipKnife);
		auto pToggleKnife = SCHEMATYC_MAKE_ENV_FUNCTION(&CPlayerComponent::ToggleKnifeForTesting, "{34ED94B8-E61E-482E-BA5A-D3437BA39DCE}"_cry_guid, "ToggleKnifeForTesting");
		pToggleKnife->SetDescription("Toggle the small knife for prototype testing.");
		componentScope.Register(pToggleKnife);
		// End of Code Modification - Player Knife Test API
	}
}

CRY_STATIC_AUTO_REGISTER_FUNCTION(&RegisterPlayerComponent)

CPlayerComponent::~CPlayerComponent()
{
	// Code Modification - Player Mannequin Locomotion: Release Mannequin before the entity and game framework begin shutting down.
	m_pPlayerAnimation.reset();
	// End of Code Modification - Player Mannequin Locomotion

}

void CPlayerComponent::Initialize()
{
	RegisterPlayerCVars();
	// Code Modification - Production Spawn Foundation: Capture the level-authored placement before Revive resolves checkpoints or normal spawn points.
	m_initialSpawnTransform = QuatT(m_pEntity->GetWorldRotation(), m_pEntity->GetWorldPos());
	// End of Code Modification - Production Spawn Foundation
	// Code Modification - Player Combat Input: Ensure Yui participates in the same health, defense, and grab contracts as every creature.
	m_pCombatantComponent = m_pEntity->GetOrCreateComponent<CCombatantComponent>();
	m_pCombatantComponent->ConfigureForPlayer();
	m_pGourdComponent = m_pEntity->GetOrCreateComponent<CGourdComponent>();
	m_pProgressionComponent = m_pEntity->GetOrCreateComponent<CYuiProgressionComponent>();
	// Code Modification - Yui Skill Tree: Attach after combat, gourd, and earned progression so its loaded levels can configure every dependent system immediately.
	m_pSkillTreeComponent = m_pEntity->GetOrCreateComponent<CYuiSkillTreeComponent>();
	// End of Code Modification - Yui Skill Tree
	// End of Code Modification - Player Combat Input
	m_pCameraComponent = m_pEntity->GetOrCreateComponent<Cry::DefaultComponents::CCameraComponent>();
	m_pCameraComponent->GetTransform()->SetTranslation(Vec3(0.0f, -m_cameraDistance, m_cameraHeight));
	m_pCameraComponent->SetNearPlane(0.05f);

	// Code Modification - Stable Lantern Projector Lifetime: Create the disabled projector before gameplay so RMB aim never mutates the entity's editor/render proxies.
	m_pLanternLightComponent = m_pEntity->GetOrCreateComponent<Cry::DefaultComponents::CProjectorLightComponent>();
	if (m_pLanternLightComponent)
	{
		m_pLanternLightComponent->Enable(false);
		m_pLanternLightComponent->GetShadowParameters().m_castShadowSpec = Cry::DefaultComponents::EMiniumSystemSpec::Disabled;
		m_pLanternLightComponent->GetOptions().m_bAffectsOnlyThisArea = false;
		m_pLanternLightComponent->GetOptions().m_bAffectsVolumetricFog = true;
		m_pLanternLightComponent->SetFieldOfView(24.0_degrees);
		m_pLanternLightComponent->SetNearPlane(0.08f);
	}
	// End of Code Modification - Stable Lantern Projector Lifetime
	// Code Modification - Combatant Emanating Light: Create the disabled point light once so entering Combatant mode never mutates entity proxies mid-frame.
	m_pBodyAuraLightComponent = m_pEntity->GetOrCreateComponent<Cry::DefaultComponents::CPointLightComponent>();
	if (m_pBodyAuraLightComponent)
	{
		m_pBodyAuraLightComponent->Enable(false);
		m_pBodyAuraLightComponent->GetTransform()->SetTranslation(Vec3(0.0f, 0.0f, 1.05f));
		m_pBodyAuraLightComponent->GetShadowParameters().m_castShadowSpec = Cry::DefaultComponents::EMiniumSystemSpec::Disabled;
		m_pBodyAuraLightComponent->GetOptions().m_bAffectsOnlyThisArea = false;
		m_pBodyAuraLightComponent->GetOptions().m_bAffectsVolumetricFog = true;
	}
	// End of Code Modification - Combatant Emanating Light

	InitializeInput();

	Revive();
	InitializePlayerAnimation();
}

// Code Modification - Physical Growth Skills: Compose earned upgrades over stable level-zero values so designer CVars remain authoritative baselines.
void CPlayerComponent::ApplyMobilitySkillLevels(int enduranceLevel, int movementSpeedLevel)
{
	constexpr float kLevelZeroMaxStamina = 120.0f;
	constexpr float kEndurancePerLevel = 0.10f;
	constexpr float kMovementSpeedPerLevel = 0.05f;

	const float staminaRatio = CLAMP(m_stamina / max(1.0f, m_maxStamina), 0.0f, 1.0f);
	m_maxStamina = kLevelZeroMaxStamina * (1.0f + CLAMP(enduranceLevel, 0, 3) * kEndurancePerLevel);
	m_stamina = m_maxStamina * staminaRatio;
	m_movementSpeedSkillMultiplier = 1.0f + CLAMP(movementSpeedLevel, 0, 3) * kMovementSpeedPerLevel;
}
// End of Code Modification - Physical Growth Skills

// Code Modification - Player Mannequin Locomotion: Character loading is a separate optional phase with a capsule-only fallback.
void CPlayerComponent::InitializePlayerAnimation()
{
	if (g_playerAnimatedCharacter == 0)
		return;

	m_pPlayerAnimation = std::make_unique<CPlayerAnimationController>();
	if (!m_pPlayerAnimation->Initialize(*m_pEntity, m_mannequinProfile))
	{
		m_pPlayerAnimation.reset();
	}
	else
	{
		// Code Modification - Persistent Equipment Initialization: Reapply skill-loaded equipment after Mannequin creates its default tags.
		m_pPlayerAnimation->SetLightEquipment(m_lightEquipment);
		m_pPlayerAnimation->SetWeaponEquipment(m_weaponEquipment);
		// End of Code Modification - Persistent Equipment Initialization
	}
}

// Code Modification - Split Player Mannequin Profiles: The player coordinates a profile handoff once while PlayerAnimation owns safe controller reconstruction.
void CPlayerComponent::SetMannequinProfile(EPlayerMannequinProfile profile)
{
	if (profile == m_mannequinProfile)
		return;
	if (m_pPlayerAnimation && !m_pPlayerAnimation->SwitchProfile(profile))
	{
		m_mannequinProfile = m_pPlayerAnimation->GetProfile();
		return;
	}
	m_mannequinProfile = profile;
}
// End of Code Modification - Split Player Mannequin Profiles

QuatT CPlayerComponent::UpdatePlayerAnimation(float frameTime, const Vec3& velocity, bool bHasMovementInput, float requestedTurnAngle,
	bool bAllowTurnInPlace, bool bIsAiming, const Vec3& aimTarget, EPlayerAnimationMovementMode movementMode)
{
	if (m_pPlayerAnimation)
	{
		const GameCombat::ECombatAction combatAction = m_pCombatantComponent ? m_pCombatantComponent->GetAction() : GameCombat::ECombatAction::None;
		const GameCombat::EHitDirection hitDirection = m_pCombatantComponent ? m_pCombatantComponent->GetHitDirection() : GameCombat::EHitDirection::Front;
		const GameCombat::EGroundPose groundPose = m_pCombatantComponent ? m_pCombatantComponent->GetGroundPose() : GameCombat::EGroundPose::None;
		const GameCombat::EAttackType attackType = m_pCombatantComponent ? m_pCombatantComponent->GetAttackType() : GameCombat::EAttackType::Normal;
		const int comboStep = m_pCombatantComponent ? m_pCombatantComponent->GetComboStep() : 0;
		const float healthRatio = m_pCombatantComponent ? m_pCombatantComponent->GetHealthRatio() : 1.0f;
		// Code Modification - Mannequin Death Handoff: Give the fragment time to finish, then transfer its exact pose and joint velocities to articulated physics.
		if (combatAction == GameCombat::ECombatAction::DeathReaction && !m_pPlayerAnimation->IsDeathReactionActive() && m_pCombatantComponent)
			m_pCombatantComponent->BeginAuthoredDeathReaction(5.0f);
		const QuatT animationMovement = m_pPlayerAnimation->Update(frameTime, velocity, m_groundNormal, m_bAnimationGrounded, bHasMovementInput, m_bIsCrouching,
			requestedTurnAngle, bAllowTurnInPlace, bIsAiming, aimTarget, movementMode, combatAction, hitDirection, groundPose, attackType, comboStep, healthRatio,
			m_recoveryPrayerPhase);
		if (m_pPlayerAnimation->HasDeathReactionFinished() && m_pCombatantComponent)
			m_pCombatantComponent->CompleteDeathReaction();
		return animationMovement;
		// End of Code Modification - Mannequin Death Handoff
	}
	return QuatT(IDENTITY);
}

// Code Modification - Player Equipment Tags: Inventory code can evolve lantern and weapon progression independently without knowing animation internals.
void CPlayerComponent::SetLightEquipment(EPlayerLightEquipment equipment)
{
	m_lightEquipment = equipment;
	if (equipment != EPlayerLightEquipment::EmanatingLight && m_pBodyAuraLightComponent && m_bBodyAuraLightEnabled)
	{
		m_pBodyAuraLightComponent->Enable(false);
		m_bBodyAuraLightEnabled = false;
	}
	if (m_pPlayerAnimation)
		m_pPlayerAnimation->SetLightEquipment(equipment);
}

// Code Modification - Contextual Lantern Pulse: Aim raises a continuous health-scaled beam, release fades it, and an attack pulse temporarily extends its reach.
bool CPlayerComponent::IsLanternAimRequested() const
{
	return !IsGameplayInputBlocked() && m_lightEquipment != EPlayerLightEquipment::NoLantern
		&& (((m_inputFlags & (TInputFlags)EInputFlag::Aim) != 0) || m_bGamepadAim);
}

void CPlayerComponent::UpdateLanternState(float frameTime)
{
	const float safeFrameTime = max(0.0f, frameTime);
	m_lanternPulseTimer = max(0.0f, m_lanternPulseTimer - safeFrameTime);
	m_lanternPulseCooldownTimer = max(0.0f, m_lanternPulseCooldownTimer - safeFrameTime);

	const bool canEmit = (!m_pCombatantComponent
		|| m_pCombatantComponent->GetAction() != GameCombat::ECombatAction::Grabbed)
		&& IsLanternAimRequested();
	const float targetBlend = canEmit ? 1.0f : 0.0f;
	const float healthRatio = m_pCombatantComponent ? m_pCombatantComponent->GetHealthRatio() : 1.0f;
	const float lowHealthAlpha = CLAMP((0.95f - healthRatio) / 0.75f, 0.0f, 1.0f);
	const float healthFadeScale = 1.0f + lowHealthAlpha * (max(1.0f, PlayerTuning::g_playerLanternLowHealthFadeInScale) - 1.0f);
	const float blendTime = canEmit ? max(0.001f, PlayerTuning::g_playerLanternFadeInTime) * healthFadeScale
		: max(0.001f, PlayerTuning::g_playerLanternFadeOutTime);
	const float blendStep = safeFrameTime / blendTime;
	if (m_lanternActivationBlend < targetBlend)
		m_lanternActivationBlend = min(targetBlend, m_lanternActivationBlend + blendStep);
	else
		m_lanternActivationBlend = max(targetBlend, m_lanternActivationBlend - blendStep);

	if (!canEmit && m_lanternActivationBlend <= 0.001f)
		m_lanternPulseTimer = 0.0f;
}

// Code Modification - Recovery Prayer: A held stationary commitment can use stored energy to accelerate healing.
void CPlayerComponent::UpdateRecoveryPrayer(float frameTime, bool gameplayInputBlocked, bool hasMovementInput)
{
	const float safeFrameTime = max(0.0f, frameTime);
	m_recoverySprintLockTimer = max(0.0f, m_recoverySprintLockTimer - safeFrameTime);
	if (m_recoveryExitSpeedBlend < 1.0f)
	{
		const float fadeTime = max(0.0f, PlayerTuning::g_playerRecoveryPrayerExitSpeedFadeTime);
		m_recoveryExitSpeedBlend = fadeTime > 0.001f
			? min(1.0f, m_recoveryExitSpeedBlend + safeFrameTime / fadeTime) : 1.0f;
	}

	auto SetPrayerPhase = [this](EPlayerRecoveryPrayerPhase phase)
	{
		m_recoveryPrayerPhase = phase;
		m_recoveryPrayerPhaseElapsed = 0.0f;
		m_bRecoveryPrayerActive = phase != EPlayerRecoveryPrayerPhase::Inactive;
	};
	auto CommitPrayerEnergy = [this]()
	{
		if (m_pGourdComponent)
			m_pGourdComponent->CommitEnergyState();
	};

	if (PlayerTuning::g_playerRecoveryPrayerEnabled == 0)
	{
		SetPrayerPhase(EPlayerRecoveryPrayerPhase::Inactive);
		m_recoveryPreparation = 0.0f;
		return;
	}
	const bool requested = !gameplayInputBlocked && (m_inputFlags & (TInputFlags)EInputFlag::Recover) != 0;
	const bool combatBusy = !m_pCombatantComponent || m_pCombatantComponent->IsBusy();
	const bool locomotionReady = !m_pPlayerAnimation || !m_pPlayerAnimation->IsMoveToIdleActive();
	const bool canStart = requested && !hasMovementInput && !m_bIsCrouching && m_bAnimationGrounded && locomotionReady && m_dashDurationTimer <= 0.0f
		&& !combatBusy && m_pCombatantComponent->GetHealthRatio() < 0.999f;

	if (m_recoveryPrayerPhase == EPlayerRecoveryPrayerPhase::Inactive)
	{
		if (canStart)
		{
			SetPrayerPhase(EPlayerRecoveryPrayerPhase::Enter);
			m_recoveryPreparation = 0.0f;
		}
		return;
	}

	// Combat reactions and loss of ground own higher-priority full-body states, so forcing a graceful Leave here would delay damage readability or create airborne prayer poses.
	if (combatBusy || !m_bAnimationGrounded)
	{
		CommitPrayerEnergy();
		SetPrayerPhase(EPlayerRecoveryPrayerPhase::Inactive);
		m_recoveryPreparation = 0.0f;
		return;
	}

	m_recoveryPrayerPhaseElapsed += safeFrameTime;
	bool recoveryTickAllowed = m_recoveryPrayerPhase == EPlayerRecoveryPrayerPhase::Loop;
	if (m_recoveryPrayerPhase == EPlayerRecoveryPrayerPhase::Enter)
	{
		m_recoveryPreparation += safeFrameTime;
		const bool ordinaryCancel = !requested || hasMovementInput;
		if (ordinaryCancel)
		{
			// Enter has not established the sustained prayer yet, so releasing it returns directly to locomotion instead of playing a semantically incorrect Leave clip.
			CommitPrayerEnergy();
			SetPrayerPhase(EPlayerRecoveryPrayerPhase::Inactive);
			m_recoveryPreparation = 0.0f;
			return;
		}
		else if (m_pPlayerAnimation && m_pPlayerAnimation->HasRecoveryPrayerFragmentFinished())
		{
			SetPrayerPhase(EPlayerRecoveryPrayerPhase::Loop);
			recoveryTickAllowed = true;
		}
		else
		{
			// Healing follows normalized Mannequin progress rather than wall-clock time so changing Enter playback speed preserves the authored trigger pose.
			const bool enterInstalled = m_pPlayerAnimation
				&& m_pPlayerAnimation->IsRecoveryPrayerFragmentActive(EPlayerRecoveryPrayerPhase::Enter);
			const float enterProgress = enterInstalled ? m_pPlayerAnimation->GetRecoveryPrayerFragmentNormalizedTime() : 0.0f;
			recoveryTickAllowed = enterInstalled
				&& enterProgress >= CLAMP(PlayerTuning::g_playerRecoveryPrayerHealingStart, 0.0f, 1.0f);
			if (!recoveryTickAllowed)
				return;
		}
	}

	if (m_recoveryPrayerPhase == EPlayerRecoveryPrayerPhase::Leave)
	{
		const bool leaveInstalled = m_pPlayerAnimation
			&& m_pPlayerAnimation->IsRecoveryPrayerFragmentActive(EPlayerRecoveryPrayerPhase::Leave);
		const float leaveProgress = leaveInstalled ? m_pPlayerAnimation->GetRecoveryPrayerFragmentNormalizedTime() : 0.0f;
		const float walkRelease = CLAMP(PlayerTuning::g_playerRecoveryPrayerWalkRelease, 0.0f, 1.0f);
		if (hasMovementInput && leaveInstalled && leaveProgress >= walkRelease)
		{
			const float sprintRelease = CLAMP(PlayerTuning::g_playerRecoveryPrayerSprintRelease, walkRelease, 1.0f);
			m_recoverySprintLockTimer = max(0.0f, (sprintRelease - leaveProgress)
				* m_pPlayerAnimation->GetRecoveryPrayerFragmentDuration());
			m_recoveryExitSpeedBlend = CLAMP(PlayerTuning::g_playerRecoveryPrayerExitInitialSpeed, 0.0f, 1.0f);
			SetPrayerPhase(EPlayerRecoveryPrayerPhase::Inactive);
		}
		else if (leaveInstalled && m_pPlayerAnimation->HasRecoveryPrayerFragmentFinished())
		{
			SetPrayerPhase(EPlayerRecoveryPrayerPhase::Inactive);
		}
		return;
	}

	// Enter may heal after its authorable threshold, while Leave remains a non-healing cancellation commitment.
	if (!recoveryTickAllowed)
		return;
	if (!requested || hasMovementInput || m_pCombatantComponent->GetHealthRatio() >= 0.999f)
	{
		CommitPrayerEnergy();
		SetPrayerPhase(EPlayerRecoveryPrayerPhase::Leave);
		return;
	}

	const bool hasGourdEnergy = m_pGourdComponent && m_pGourdComponent->GetFillRatio() > 0.001f;
	float healRate = 5.0f;
	if (hasGourdEnergy)
	{
		const float consumed = m_pGourdComponent->ConsumeEnergy(0.055f * safeFrameTime);
		if (consumed > 0.0f)
			healRate = 12.0f;
	}
	m_pCombatantComponent->RestoreHealth(healRate * safeFrameTime);

}

bool CPlayerComponent::IsRecoveryPrayerMovementLocked() const
{
	if (m_recoveryPrayerPhase == EPlayerRecoveryPrayerPhase::Enter || m_recoveryPrayerPhase == EPlayerRecoveryPrayerPhase::Loop)
		return true;
	if (m_recoveryPrayerPhase != EPlayerRecoveryPrayerPhase::Leave)
		return false;
	if (!m_pPlayerAnimation || !m_pPlayerAnimation->IsRecoveryPrayerFragmentActive(EPlayerRecoveryPrayerPhase::Leave))
		return true;
	return m_pPlayerAnimation->GetRecoveryPrayerFragmentNormalizedTime()
		< CLAMP(PlayerTuning::g_playerRecoveryPrayerWalkRelease, 0.0f, 1.0f);
}

float CPlayerComponent::GetRecoveryPreparationRatio() const
{
	if (m_recoveryPrayerPhase == EPlayerRecoveryPrayerPhase::Loop)
		return 1.0f;
	if (m_recoveryPrayerPhase == EPlayerRecoveryPrayerPhase::Enter && m_pPlayerAnimation
		&& m_pPlayerAnimation->IsRecoveryPrayerFragmentActive(EPlayerRecoveryPrayerPhase::Enter))
		return m_pPlayerAnimation->GetRecoveryPrayerFragmentNormalizedTime();
	return 0.0f;
}
// End of Code Modification - Recovery Prayer

bool CPlayerComponent::TryLanternPulse()
{
	if (PlayerTuning::g_playerLanternPulseEnabled == 0 || !IsLanternAimRequested()
		|| m_lanternPulseCooldownTimer > 0.0f || m_lightEquipment == EPlayerLightEquipment::NoLantern
		|| m_lightEquipment == EPlayerLightEquipment::EmanatingLight
		|| (m_pCombatantComponent && m_pCombatantComponent->IsBusy()))
		return false;

	// A pulse reaches the current health-limited ceiling immediately; low HP still produces a weaker impact than full HP.
	m_lanternActivationBlend = 1.0f;
	const float healthRatio = m_pCombatantComponent ? m_pCombatantComponent->GetHealthRatio() : 1.0f;
	const float lowHealthAlpha = CLAMP((0.95f - healthRatio) / 0.75f, 0.0f, 1.0f);
	m_lanternPulseHealthScale = 1.0f - lowHealthAlpha * (1.0f - CLAMP(PlayerTuning::g_playerLanternLowHealthPulsePowerScale, 0.1f, 1.0f));
	m_lanternPulseTimer = max(0.05f, PlayerTuning::g_playerLanternPulseDuration * m_lanternPulseHealthScale);
	const float cooldownScale = 1.0f + lowHealthAlpha * (max(1.0f, PlayerTuning::g_playerLanternLowHealthPulseCooldownScale) - 1.0f);
	m_lanternPulseCooldownDuration = max(m_lanternPulseTimer, PlayerTuning::g_playerLanternPulseCooldown * cooldownScale);
	m_lanternPulseCooldownTimer = m_lanternPulseCooldownDuration;
	if (m_pCombatantComponent)
		m_pCombatantComponent->ConsumeHealth(m_pCombatantComponent->GetMaxHealth() * max(0.0f, PlayerTuning::g_playerLanternPulseHealthCost) * 0.01f);
	++m_lanternPulseSequence;
	if (m_lanternPulseSequence == 0)
		++m_lanternPulseSequence;
	return true;
}
// End of Code Modification - Contextual Lantern Pulse

// Code Modification - Lantern AI Stimulus: Camera aim supplies a stable beam even while Yui or the target uses prototype geometry without a head joint.
bool CPlayerComponent::GetActiveLanternBeam(Vec3& origin, Vec3& direction, float* pStrength,
	float* pRangeScale, uint32* pPulseSequence) const
{
	// Code Modification - Grabbed Equipment Lock: A paired hold owns Yui's upper body, so held aim input cannot keep emitting an AI-affecting lantern beam.
	if (m_pCombatantComponent && m_pCombatantComponent->GetAction() == GameCombat::ECombatAction::Grabbed)
		return false;
	// End of Code Modification - Grabbed Equipment Lock
	if (m_lanternActivationBlend <= 0.001f || m_lightEquipment == EPlayerLightEquipment::NoLantern)
		return false;
	// Combatant light is an omnidirectional body aura and must never masquerade as the old aimed lantern beam for AI perception.
	if (m_lightEquipment == EPlayerLightEquipment::EmanatingLight)
		return false;

	// Floating mastery moves the emitter above Yui's free shoulder; hand lantern aim continues to originate from the camera-stable prototype socket.
	origin = m_lightEquipment == EPlayerLightEquipment::FloatingLantern
		? m_pEntity->GetWorldPos() + Vec3(0.0f, 0.0f, 1.75f) + m_cameraBasis.movementRight * 0.38f
		: m_cameraWorldPosition;
	direction = m_cameraBasis.gameplayAimForward.GetNormalizedSafe(m_pEntity->GetForwardDir());
	const bool pulseActive = PlayerTuning::g_playerLanternPulseEnabled != 0 && m_lanternPulseTimer > 0.0f;
	if (pStrength)
		*pStrength = CLAMP(GetLanternStrength() * m_lanternActivationBlend * (pulseActive ? m_lanternPulseHealthScale : 1.0f), 0.0f, 1.0f);
	if (pRangeScale)
		*pRangeScale = pulseActive ? max(1.0f, PlayerTuning::g_playerLanternPulseRangeScale) * m_lanternPulseHealthScale : 1.0f;
	if (pPulseSequence)
		*pPulseSequence = pulseActive ? m_lanternPulseSequence : 0;
	return !direction.IsZero(0.001f);
}

float CPlayerComponent::GetLanternStrength() const
{
	const float healthRatio = m_pCombatantComponent ? m_pCombatantComponent->GetHealthRatio() : 1.0f;
	const float smoothHealth = healthRatio * healthRatio * (3.0f - 2.0f * healthRatio);
	const float minimumStrength = CLAMP(PlayerTuning::g_playerLanternMinimumStrength, 0.0f, 1.0f);
	return minimumStrength + (1.0f - minimumStrength) * smoothHealth;
}

// Code Modification - Health-Scaled Lantern: A quantized projector refresh avoids rebuilding the render light every frame while camera aim still updates its transform continuously.
void CPlayerComponent::UpdateLanternLight()
{
	const bool dynamicLightEnabled = PlayerTuning::g_playerLanternDynamicLight != 0;
	// Code Modification - Combatant Emanating Light: Restored Yui emits a health-scaled point light while the retired lantern projector stays disabled.
	const bool shouldEmitBodyAura = m_lightEquipment == EPlayerLightEquipment::EmanatingLight
		&& PlayerTuning::g_playerCombatantBodyLight != 0;
	if (shouldEmitBodyAura)
	{
		if (m_pLanternLightComponent && m_bLanternLightEnabled)
			m_pLanternLightComponent->Enable(false);
		m_bLanternLightEnabled = false;
		if (!m_pBodyAuraLightComponent)
			return;
		const float quantizedStrength = floorf(CLAMP(GetLanternStrength(), 0.0f, 1.0f) * 32.0f + 0.5f) / 32.0f;
		if (fabs_tpl(quantizedStrength - m_renderedBodyAuraStrength) >= (1.0f / 32.0f) || !m_bBodyAuraLightEnabled)
		{
			m_pBodyAuraLightComponent->Enable(false);
			auto& color = m_pBodyAuraLightComponent->GetColorParameters();
			color.m_color = ColorF(1.0f, 0.72f + quantizedStrength * 0.18f, 0.48f + quantizedStrength * 0.30f, 1.0f);
			color.m_diffuseMultiplier = 0.32f + quantizedStrength * 0.88f;
			color.m_specularMultiplier = 0.25f + quantizedStrength * 0.35f;
			m_pBodyAuraLightComponent->Enable(true);
			m_renderedBodyAuraStrength = quantizedStrength;
			m_bBodyAuraLightEnabled = true;
		}
		return;
	}
	if (m_pBodyAuraLightComponent && m_bBodyAuraLightEnabled)
	{
		m_pBodyAuraLightComponent->Enable(false);
		m_bBodyAuraLightEnabled = false;
	}
	// End of Code Modification - Combatant Emanating Light
	if (!dynamicLightEnabled)
	{
		if (m_pLanternLightComponent && m_bLanternLightEnabled)
			m_pLanternLightComponent->Enable(false);
		m_bLanternLightEnabled = false;
		return;
	}

	// Runtime aim may only update an existing projector; creating components here makes Sandbox rebuild and expose transient proxies on RMB.
	if (!m_pLanternLightComponent)
		return;

	Vec3 beamOrigin;
	Vec3 beamDirection;
	float strength = 1.0f;
	float rangeScale = 1.0f;
	uint32 pulseSequence = 0;
	const bool shouldEmit = GetActiveLanternBeam(beamOrigin, beamDirection, &strength, &rangeScale, &pulseSequence);
	if (!shouldEmit)
	{
		if (m_bLanternLightEnabled)
			m_pLanternLightComponent->Enable(false);
		m_bLanternLightEnabled = false;
		return;
	}

	const Quat worldRotation(Matrix33::CreateRotationVDir(beamDirection));
	const Quat entityRotation = m_pEntity->GetWorldRotation();
	const Vec3 localOrigin = m_pEntity->GetWorldTM().GetInverted().TransformPoint(beamOrigin);
	m_pLanternLightComponent->GetTransform()->SetTranslation(localOrigin);
	m_pLanternLightComponent->GetTransform()->SetRotation(CryTransform::CRotation((!entityRotation * worldRotation).GetNormalized()));

	const float quantizedStrength = floorf(CLAMP(strength, 0.0f, 1.0f) * 32.0f + 0.5f) / 32.0f;
	if (fabs_tpl(quantizedStrength - m_renderedLanternStrength) >= (1.0f / 32.0f)
		|| fabs_tpl(rangeScale - m_renderedLanternRangeScale) > 0.001f
		|| pulseSequence != m_renderedLanternPulseSequence || !m_bLanternLightEnabled)
	{
		m_pLanternLightComponent->Enable(false);
		m_pLanternLightComponent->SetRadius(max(0.5f, PlayerTuning::g_playerLanternFullRange) * quantizedStrength * rangeScale);
		auto& color = m_pLanternLightComponent->GetColorParameters();
		color.m_color = ColorF(1.0f, 0.30f + quantizedStrength * 0.55f, 0.10f + quantizedStrength * 0.42f, 1.0f);
		color.m_diffuseMultiplier = max(0.0f, PlayerTuning::g_playerLanternFullIntensity)
			* (0.28f + quantizedStrength * 0.72f)
			* (pulseSequence != 0 ? max(1.0f, PlayerTuning::g_playerLanternPulseIntensityScale) : 1.0f);
		color.m_specularMultiplier = 0.65f + quantizedStrength * 0.35f;
		m_pLanternLightComponent->Enable(true);
		m_renderedLanternStrength = quantizedStrength;
		m_renderedLanternRangeScale = rangeScale;
		m_renderedLanternPulseSequence = pulseSequence;
		m_bLanternLightEnabled = true;
	}
}
// End of Code Modification - Health-Scaled Lantern
// End of Code Modification - Lantern AI Stimulus

void CPlayerComponent::SetWeaponEquipment(EPlayerWeaponEquipment equipment)
{
	if (equipment == m_weaponEquipment)
		return;
	const EPlayerWeaponEquipment previousEquipment = m_weaponEquipment;
	m_weaponEquipment = equipment;
	if (m_pPlayerAnimation)
		m_pPlayerAnimation->SetWeaponEquipment(equipment);
	// Code Modification - Knife Equip Transition: Gameplay state selects a replaceable full-body fragment while the left-hand lantern remains an independent tag.
	if (m_pCombatantComponent && !m_pCombatantComponent->IsBusy()
		&& (previousEquipment == EPlayerWeaponEquipment::Knife || equipment == EPlayerWeaponEquipment::Knife))
		m_pCombatantComponent->BeginKnifeEquipmentTransition(equipment == EPlayerWeaponEquipment::Knife);
	// End of Code Modification - Knife Equip Transition
}

void CPlayerComponent::EquipKnife()
{
	SetWeaponEquipment(EPlayerWeaponEquipment::Knife);
}

void CPlayerComponent::UnequipKnife()
{
	SetWeaponEquipment(EPlayerWeaponEquipment::Unarmed);
}

void CPlayerComponent::ToggleKnifeForTesting()
{
	SetWeaponEquipment(m_weaponEquipment == EPlayerWeaponEquipment::Knife
		? EPlayerWeaponEquipment::Unarmed : EPlayerWeaponEquipment::Knife);
}
// End of Code Modification - Player Equipment Tags

// Code Modification - Mannequin Movement Mode: Runtime clip requests override the CVar only for their own lifetime and support nested actions safely.
uint32 CPlayerComponent::RequestAnimationMovementMode(EPlayerAnimationMovementMode mode)
{
	uint32 requestId = m_nextAnimationMovementModeRequestId++;
	if (requestId == 0)
		requestId = m_nextAnimationMovementModeRequestId++;
	m_animationMovementModeRequests.push_back({ requestId, mode });
	return requestId;
}

void CPlayerComponent::CancelAnimationMovementModeRequest(uint32 requestId)
{
	for (auto it = m_animationMovementModeRequests.begin(); it != m_animationMovementModeRequests.end(); ++it)
	{
		if (it->requestId == requestId)
		{
			m_animationMovementModeRequests.erase(it);
			return;
		}
	}
}

EPlayerAnimationMovementMode CPlayerComponent::GetAnimationMovementMode() const
{
	if (!m_animationMovementModeRequests.empty())
		return m_animationMovementModeRequests.back().mode;
	return g_playerAnimationMovementMode == 1
		? EPlayerAnimationMovementMode::RootMotion
		: EPlayerAnimationMovementMode::CodeDriven;
}
// End of Code Modification - Mannequin Movement Mode
// End of Code Modification - Player Mannequin Locomotion

uint64 CPlayerComponent::GetEventMask() const
{
	return ENTITY_EVENT_BIT(ENTITY_EVENT_UPDATE) | ENTITY_EVENT_BIT(ENTITY_EVENT_RESET);
}
