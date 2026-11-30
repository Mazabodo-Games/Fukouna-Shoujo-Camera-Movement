#include "PluginStdAfx.h"
#include "PlayerComponent.h"
#include "PlayerTuning.h"
#include "Gameplay/GameplayTargeting.h"
#include "Gameplay/GameplayEntityRegistry.h"

using namespace PlayerTuning;

#include <CryMath/Cry_Camera.h>
#include <CryPhysics/physinterface.h>
#include <CryEntitySystem/IEntitySystem.h>

// Code Modification - External Camera Handoff: Camera-relative movement must follow the final view during spline travel and handoff.
void CPlayerComponent::AdoptExternalCameraView(const Quat& renderedRotation, bool bExternalCameraFollowing)
{
	const Vec3 renderedForward = renderedRotation.GetColumn1().GetNormalizedSafe(Vec3(0.0f, 1.0f, 0.0f));
	const Vec3 horizontalForward(renderedForward.x, renderedForward.y, 0.0f);
	// Code Modification - External Camera Vertical Basis: Near-vertical views retain the last stable ground direction instead of normalizing numerical horizontal noise.
	const Vec3 requestedMovementForward = horizontalForward.GetLengthSquared() >= 0.09f
		? horizontalForward.GetNormalized()
		: m_cameraBasis.movementForward.GetNormalizedSafe(m_pEntity->GetWorldRotation().GetColumn1());
	// End of Code Modification - External Camera Vertical Basis
	// Code Modification - External Camera Movement Smoothing: Filter only the ground-plane control basis so cinematic rotation can remain visually responsive without twisting WASD abruptly.
	if (!m_bExternalMovementBasisInitialized)
	{
		m_externalMovementForwardSmoothed = m_cameraBasis.movementForward.GetNormalizedSafe(requestedMovementForward);
		m_bExternalMovementBasisInitialized = true;
	}
	const float frameTime = gEnv && gEnv->pTimer ? max(0.0f, gEnv->pTimer->GetFrameTime()) : (1.0f / 60.0f);
	const float currentYaw = atan2f(m_externalMovementForwardSmoothed.x, m_externalMovementForwardSmoothed.y);
	const float requestedYaw = atan2f(requestedMovementForward.x, requestedMovementForward.y);
	float yawDelta = requestedYaw - currentYaw;
	while (yawDelta > gf_PI) yawDelta -= 2.0f * gf_PI;
	while (yawDelta < -gf_PI) yawDelta += 2.0f * gf_PI;
	// A held movement intent must remain camera-relative, but it follows cinematic yaw more softly so visual tracking cannot bend the player path abruptly.
	const bool bMovementIntentHeld = GetMovementInput().GetLengthSquared() > 0.01f;
	const float movementBasisResponse = bMovementIntentHeld ? 3.0f : 7.0f;
	const float movementBasisAlpha = 1.0f - expf(-movementBasisResponse * frameTime);
	const float smoothedYaw = currentYaw + yawDelta * movementBasisAlpha;
	m_externalMovementForwardSmoothed = Vec3(sinf(smoothedYaw), cosf(smoothedYaw), 0.0f);
	const Vec3 movementForward = m_externalMovementForwardSmoothed;
	// End of Code Modification - External Camera Movement Smoothing

	m_cameraBasis.renderForward = renderedForward;
	m_cameraBasis.gameplayAimForward = renderedForward;
	m_cameraBasis.movementForward = movementForward;
	m_cameraBasis.movementRight = movementForward.Cross(Vec3(0.0f, 0.0f, 1.0f))
		.GetNormalizedSafe(Vec3(1.0f, 0.0f, 0.0f));
	m_bExternalCameraViewActive = true;
	m_bExternalCameraFollowing = bExternalCameraFollowing;
}
// End of Code Modification - External Camera Handoff

void CPlayerComponent::TogglePerspective()
{
	m_bFirstPerson = !m_bFirstPerson;
	m_bCameraInitialized = false;
}

void CPlayerComponent::ClearLockTarget()
{
	m_lockedTargetId = INVALID_ENTITYID;
	m_lockedWorldPoint = ZERO;
	m_bLockedToWorldPoint = false;
	m_lockSwitchIntent = ZERO;
	m_lockSwitchDwell = 0.0f;
}

void CPlayerComponent::SetLockTarget(EntityId targetId)
{
	IEntity* pTarget = targetId != INVALID_ENTITYID && gEnv && gEnv->pEntitySystem
		? gEnv->pEntitySystem->GetEntity(targetId) : nullptr;
	if (pTarget && GameplayTargeting::IsValidCombatTarget(*m_pEntity, *pTarget, false))
	{
		m_lockedTargetId = targetId;
		m_bLockedToWorldPoint = false;
		m_lockSwitchIntent = ZERO;
	}
	else
	{
		ClearLockTarget();
	}
}

bool CPlayerComponent::GetLockTargetPosition(Vec3& targetPosition) const
{
	if (m_lockedTargetId != INVALID_ENTITYID)
	{
		if (IEntity* pTarget = gEnv->pEntitySystem->GetEntity(m_lockedTargetId))
		{
			// Code Modification - Lock Target Revalidation: Defeat, capture, or hiding invalidates the lock even when the runtime EntityId still exists.
			if (!GameplayTargeting::IsValidCombatTarget(*m_pEntity, *pTarget, false))
				return false;
			// End of Code Modification - Lock Target Revalidation
			AABB bounds;
			pTarget->GetWorldBounds(bounds);
			targetPosition = bounds.IsEmpty() ? pTarget->GetWorldPos() : bounds.GetCenter();
			return true;
		}
	}

	if (m_bLockedToWorldPoint)
	{
		targetPosition = m_lockedWorldPoint;
		return true;
	}

	return false;
}

void CPlayerComponent::AcquireBestLockTarget(EntityId excludedTargetId, const Vec2* pSwitchIntent)
{
	const Vec3 cameraPosition = m_cameraWorldPosition;
	// Acquire targets from the visible camera orientation so selection agrees with framing.
	const Vec3 cameraForward = m_cameraBasis.renderForward.GetNormalizedSafe(Vec3(0.0f, 1.0f, 0.0f));
	const float minimumDot = cosf(DEG2RAD(CLAMP(m_cameraLockAngle, 1.0f, 179.0f)));
	const float range = max(1.0f, m_cameraLockRange);

	// Code Modification - Directional Target Switching: Compare candidates against the screen-space direction of the mouse gesture.
	Vec2 normalizedSwitchDirection = ZERO;
	Vec2 previousTargetScreen = ZERO;
	bool bDirectionalSwitch = pSwitchIntent != nullptr && pSwitchIntent->GetLengthSquared() > 0.01f;
	if (bDirectionalSwitch)
	{
		// Mouse deltas are inverted when captured for camera rotation, so invert them back to match screen coordinates.
		normalizedSwitchDirection = Vec2(-pSwitchIntent->x, -pSwitchIntent->y).GetNormalized();
		Vec3 previousTargetPosition;
		Vec3 projectedPreviousTarget;
		if (!GetLockTargetPosition(previousTargetPosition)
			|| !gEnv->pRenderer->ProjectToScreen(previousTargetPosition.x, previousTargetPosition.y, previousTargetPosition.z,
				&projectedPreviousTarget.x, &projectedPreviousTarget.y, &projectedPreviousTarget.z))
		{
			bDirectionalSwitch = false;
		}
		else
		{
			previousTargetScreen = Vec2(projectedPreviousTarget.x, projectedPreviousTarget.y);
		}
	}
	// End of Code Modification - Directional Target Switching

	float bestScore = FLT_MAX;
	EntityId bestTargetId = INVALID_ENTITYID;

	for (EntityId candidateId : GameplayEntityRegistry::Get(GameplayEntityRegistry::ECategory::Combatant))
	{
		IEntity* pCandidate = gEnv->pEntitySystem->GetEntity(candidateId);
		if (!pCandidate || pCandidate == m_pEntity || pCandidate->GetId() == excludedTargetId || !pCandidate->GetPhysics()
			|| !GameplayTargeting::IsValidCombatTarget(*m_pEntity, *pCandidate, false))
			continue;

		AABB bounds;
		pCandidate->GetWorldBounds(bounds);
		const Vec3 targetPosition = bounds.IsEmpty() ? pCandidate->GetWorldPos() : bounds.GetCenter();
		Vec3 toTarget = targetPosition - cameraPosition;
		const float distance = toTarget.GetLength();
		if (distance < 0.25f || distance > range)
			continue;

		toTarget /= distance;
		const float viewDot = cameraForward.dot(toTarget);
		const float playerDistance = (targetPosition - m_pEntity->GetWorldPos()).GetLength();
		const float closeOffscreenMinimumDot = cosf(DEG2RAD(min(CLAMP(m_cameraLockAngle, 1.0f, 179.0f), 85.0f)));
		const bool bAllowCloseOffscreen = m_qOffscreenRange > 0.0f
			&& playerDistance <= m_qOffscreenRange && viewDot > max(0.08f, closeOffscreenMinimumDot);
		if (viewDot < minimumDot && !bAllowCloseOffscreen)
			continue;

		Vec3 screenPosition;
		if (!gEnv->pRenderer->ProjectToScreen(targetPosition.x, targetPosition.y, targetPosition.z, &screenPosition.x, &screenPosition.y, &screenPosition.z))
			continue;
		const bool bOnScreen = screenPosition.z >= 0.0f && screenPosition.x >= 0.0f && screenPosition.x <= 100.0f && screenPosition.y >= 0.0f && screenPosition.y <= 100.0f;
		if (!bOnScreen && !bAllowCloseOffscreen)
			continue;

		IPhysicalEntity* pSkipEntities[1] = { m_pEntity->GetPhysics() };
		ray_hit hit;
		const int hitCount = gEnv->pPhysicalWorld->RayWorldIntersection(
			cameraPosition, targetPosition - cameraPosition,
			ent_static | ent_terrain | ent_rigid | ent_sleeping_rigid | ent_living,
			rwi_stop_at_pierceable, &hit, 1, pSkipEntities, 1);
		if (hitCount > 0 && hit.pCollider != pCandidate->GetPhysics())
			continue;

		const float screenX = screenPosition.x - 50.0f;
		const float screenY = screenPosition.y - 50.0f;
		float score = (bOnScreen ? screenX * screenX + screenY * screenY : 3500.0f) + distance * distance * 0.35f;

		// Code Modification - Directional Target Switching: Reject targets opposite the gesture and strongly favor angular alignment.
		if (bDirectionalSwitch)
		{
			const Vec2 candidateOffset(screenPosition.x - previousTargetScreen.x, screenPosition.y - previousTargetScreen.y);
			if (candidateOffset.GetLengthSquared() < 1.0f)
				continue;

			const float directionAlignment = candidateOffset.GetNormalizedSafe() * normalizedSwitchDirection;
			if (directionAlignment <= 0.05f)
				continue;

			score += (1.0f - directionAlignment) * 5000.0f + candidateOffset.GetLength() * 0.35f;
		}
		// End of Code Modification - Directional Target Switching

		if (score < bestScore)
		{
			bestScore = score;
			bestTargetId = pCandidate->GetId();
		}
	}

	if (bestTargetId != INVALID_ENTITYID)
	{
		SetLockTarget(bestTargetId);
		return;
	}

	// A switch gesture must never silently replace an entity lock with an unrelated center-ray world point.
	if (bDirectionalSwitch)
		return;

	// A center ray supplies a stable debug point when the aimed object is static brush geometry without an IEntity.
	IPhysicalEntity* pSkipEntities[1] = { m_pEntity->GetPhysics() };
	const Vec3 rayDirection = cameraForward * range;
	ray_hit hit;
	if (gEnv->pPhysicalWorld->RayWorldIntersection(cameraPosition, rayDirection,
		ent_static | ent_terrain | ent_rigid | ent_sleeping_rigid,
		rwi_stop_at_pierceable, &hit, 1, pSkipEntities, 1) > 0)
	{
		m_lockedTargetId = INVALID_ENTITYID;
		m_lockedWorldPoint = hit.pt;
		m_bLockedToWorldPoint = true;
	}
}

void CPlayerComponent::CycleLockTarget()
{
	const EntityId previousTarget = m_lockedTargetId;
	AcquireBestLockTarget(previousTarget);
	if (m_lockedTargetId == INVALID_ENTITYID && !m_bLockedToWorldPoint && previousTarget != INVALID_ENTITYID)
		SetLockTarget(previousTarget);
}

// Code Modification - Camera Frame Pipeline Overview: Resolve orbit, spline handoff, and target ownership before composing the camera rig.
// The arm sweep and its recovery affect third-person distance. First person anchors to the physical eye.
void CPlayerComponent::UpdateCamera(float frameTime, float bobOffset, bool bCameraInputBlocked)
{
	if (!m_pCameraComponent)
		return;
	// The late spline override renews this lease after the player update, including during blend-out.
	const bool bExternalCameraWasActive = m_bExternalCameraViewActive;
	const bool bExternalCameraWasFollowing = m_bExternalCameraFollowing;
	m_bExternalCameraViewActive = false;
	m_bExternalCameraFollowing = false;
	if (!bExternalCameraWasActive)
		m_bExternalMovementBasisInitialized = false;

	// Code Modification - Lock Target Lifetime: Removed, defeated, hidden, or captured entities cannot remain as stale lock identifiers.
	if (m_lockedTargetId != INVALID_ENTITYID)
	{
		IEntity* lockedTarget = gEnv->pEntitySystem->GetEntity(m_lockedTargetId);
		if (!lockedTarget || !GameplayTargeting::IsValidCombatTarget(*m_pEntity, *lockedTarget, false))
			ClearLockTarget();
	}
	// End of Code Modification - Lock Target Lifetime

	if ((bExternalCameraWasActive || m_bManualSplineHandoffTargetValid)
		&& m_lockedTargetId == INVALID_ENTITYID && !m_bLockedToWorldPoint)
	{
		// Freeze the behind-character destination during blend-out. Recomputing it on A/D would feed camera-relative movement back into the orbit.
		Vec3 bodyForward = m_pEntity->GetForwardDir();
		bodyForward.z = 0.0f;
		if (!m_bManualSplineHandoffTargetValid)
			m_manualSplineHandoffMouseYawOffset = 0.0f;
		if ((bExternalCameraWasFollowing || !m_bManualSplineHandoffTargetValid) && !bodyForward.IsZero(0.001f))
		{
			m_manualSplineHandoffTargetYaw = DirectionToYaw(bodyForward) + m_manualSplineHandoffMouseYawOffset;
			m_bManualSplineHandoffTargetValid = true;
		}

		// Mouse/right-stick input adjusts the frozen destination instead of being discarded during the handoff.
		const Vec2 gamepadLook = ApplyRadialResponseCurve(
			ApplyRadialDeadzone(m_gamepadLookInput, g_playerGamepadLookDeadzone), g_playerGamepadLookCurve);
		const float yawInput = bCameraInputBlocked ? 0.0f : m_mouseDeltaRotation.x * m_mouseSensitivity
			- gamepadLook.x * DEG2RAD(max(0.0f, g_playerGamepadLookHorizontalSpeed)) * frameTime;
		const float pitchInput = bCameraInputBlocked ? 0.0f : m_mouseDeltaRotation.y * m_mouseSensitivity
			+ gamepadLook.y * DEG2RAD(max(0.0f, g_playerGamepadLookVerticalSpeed)) * frameTime;
		if (bExternalCameraWasFollowing)
		{
			m_manualSplineHandoffMouseYawOffset += yawInput;
			m_manualSplineHandoffTargetYaw += yawInput;
		}
		else
		{
			// Once blend-out starts, only explicit look input may move the captured destination.
			m_manualSplineHandoffTargetYaw += yawInput;
		}
		if (!g_playerCameraHorizonLockManual)
			m_cameraPitch += pitchInput;
		const float transitionTime = max(0.05f, g_playerCameraModeTransitionSmoothing);
		m_cameraYaw = SmoothYaw(m_cameraYaw, m_manualSplineHandoffTargetYaw, 3.5f / transitionTime, frameTime);
		if (!bExternalCameraWasActive)
		{
			float remainingYaw = m_manualSplineHandoffTargetYaw - m_cameraYaw;
			while (remainingYaw > gf_PI) remainingYaw -= gf_PI2;
			while (remainingYaw < -gf_PI) remainingYaw += gf_PI2;
			if (fabsf(remainingYaw) < DEG2RAD(0.05f))
			{
				// Release to direct Manual input only after the requested destination was genuinely reached.
				m_cameraYaw = m_manualSplineHandoffTargetYaw;
				m_bManualSplineHandoffTargetValid = false;
				m_manualSplineHandoffMouseYawOffset = 0.0f;
			}
		}
	}
	else if (!bCameraInputBlocked)
	{
		m_bManualSplineHandoffTargetValid = false;
		// Code Modification - Xbox Controller Input: Right-stick rotation is time based so its angular speed is independent from frame rate.
		const Vec2 gamepadLook = ApplyRadialResponseCurve(
			ApplyRadialDeadzone(m_gamepadLookInput, g_playerGamepadLookDeadzone), g_playerGamepadLookCurve);
		const float yawInput = m_mouseDeltaRotation.x * m_mouseSensitivity
			- gamepadLook.x * DEG2RAD(max(0.0f, g_playerGamepadLookHorizontalSpeed)) * frameTime;
		const float pitchInput = m_mouseDeltaRotation.y * m_mouseSensitivity
			+ gamepadLook.y * DEG2RAD(max(0.0f, g_playerGamepadLookVerticalSpeed)) * frameTime;
		// End of Code Modification - Xbox Controller Input
		m_cameraYaw += yawInput;
		if (!g_playerCameraHorizonLockManual)
			m_cameraPitch += pitchInput;
	}
	m_cameraPitch = CLAMP(m_cameraPitch, -1.15f, 0.75f);

	Vec3 lockPosition;
	if (GetLockTargetPosition(lockPosition))
	{
		const Vec3 rawPivot = m_pEntity->GetWorldPos() + Vec3(0.0f, 0.0f, m_cameraHeight);
		const EntityId focusTargetId = m_bLockedToWorldPoint ? INVALID_ENTITYID : m_lockedTargetId;
		if (!m_bLockFocusInitialized)
		{
			m_lockFocusPoint = lockPosition;
			m_lockFocusTargetId = focusTargetId;
			m_bLockFocusInitialized = true;
		}
		else if (m_lockFocusTargetId != focusTargetId)
		{
			const float focusDistance = max(2.0f, (lockPosition - rawPivot).GetLength());
			m_lockFocusPoint = rawPivot + m_cameraBasis.renderForward.GetNormalizedSafe(Vec3(0.0f, 1.0f, 0.0f)) * focusDistance;
			m_lockFocusTargetId = focusTargetId;
			m_bLockFocusInitialized = true;
		}
		m_lockFocusPoint += (lockPosition - m_lockFocusPoint) * ExpSmoothingAlpha(9.0f, frameTime);
		Vec3 toTarget = m_lockFocusPoint - rawPivot;
		const float flatDistance = toTarget.GetLength2D();
		if (toTarget.GetLength() > m_cameraLockRange * 1.18f)
		{
			ClearLockTarget();
		}
		else if (flatDistance > 0.01f)
		{
			const float targetYaw = DirectionToYaw(toTarget);
			const float targetPitch = CLAMP(atan2f(toTarget.z, flatDistance), -1.0f, 0.62f);
			const float configuredStrength = CLAMP(m_cameraLockStrength, 0.0f, 1.0f);
			const float switchRelease = CLAMP(m_lockSwitchIntent.GetLength() / max(1.0f, m_lockSwitchThreshold), 0.0f, 1.0f);
			const float strength = configuredStrength * (1.0f - switchRelease * 0.92f);
			if (configuredStrength >= 0.999f)
			{
				m_cameraYaw = targetYaw;
				m_cameraPitch = targetPitch;
			}
			else if (strength > 0.0f)
			{
				m_cameraYaw = SmoothYaw(m_cameraYaw, targetYaw, 9.0f * strength, frameTime);
				m_cameraPitch += (targetPitch - m_cameraPitch) * ExpSmoothingAlpha(9.0f * strength * 0.72f, frameTime);
			}

			m_lockSwitchCooldown = max(0.0f, m_lockSwitchCooldown - frameTime);
			m_lockSwitchIntent += m_mouseDeltaRotation;
			m_lockSwitchIntent *= 1.0f - ExpSmoothingAlpha(5.0f, frameTime);
			if (m_lockSwitchIntent.GetLength() > max(1.0f, m_lockSwitchThreshold))
				m_lockSwitchDwell += frameTime;
			else
				m_lockSwitchDwell = 0.0f;
			if (m_lockSwitchDwell >= 0.10f && m_lockSwitchCooldown <= 0.0f)
			{
				const EntityId previousTarget = m_lockedTargetId;
				const Vec2 switchIntent = m_lockSwitchIntent;
				AcquireBestLockTarget(previousTarget, &switchIntent);
				if (m_lockedTargetId == INVALID_ENTITYID && !m_bLockedToWorldPoint && previousTarget != INVALID_ENTITYID)
					SetLockTarget(previousTarget);
				m_lockSwitchIntent = ZERO;
				m_lockSwitchDwell = 0.0f;
				m_lockSwitchCooldown = 0.18f;
			}
		}
	}
	else
	{
		m_lockSwitchIntent = ZERO;
		m_lockSwitchDwell = 0.0f;
		m_bLockFocusInitialized = false;
		m_lockFocusTargetId = INVALID_ENTITYID;
	}

	// Code Modification - Camera Horizon Lock: Ease manual pitch toward the horizon when the player enables leveling.
	if (g_playerCameraHorizonLockManual != 0)
	{
		const float smoothTime = max(0.0f, g_playerCameraModeTransitionSmoothing);
		m_cameraPitch = smoothTime <= 0.001f
			? 0.0f
			: m_cameraPitch * (1.0f - ExpSmoothingAlpha(4.0f / smoothTime, frameTime));
		if (fabsf(m_cameraPitch) < DEG2RAD(0.01f))
			m_cameraPitch = 0.0f;
	}
	// End of Code Modification - Camera Horizon Lock

	// Code Modification - Named Camera Rig Hierarchy: Keep the intended rig explicit so each transform has one clear responsibility.
	// Player position -> smoothed pivot -> yaw/pitch -> boom -> camera component.
	const Vec3 playerPosition = m_pEntity->GetWorldPos();
	const float crouchHeightScale = m_bIsCrouching ? 0.78f : 1.0f;
	const Vec3 desiredYawRootPosition = playerPosition + Vec3(0.0f, 0.0f, m_cameraHeight * crouchHeightScale + bobOffset);
	const bool bCameraWasInitialized = m_bCameraInitialized;
	if (!bCameraWasInitialized)
	{
		m_smoothedCameraPivot = desiredYawRootPosition;
	}
	else
	{
		// Code Modification - Camera Position Follow Smoothness: Filter the anchor independently so orbit input and boom collision stay responsive.
		const float normalizedCameraPositionFollowSmoothness = CLAMP(m_cameraPositionFollowSmoothness * 0.01f, 0.0f, 1.0f);
		if (normalizedCameraPositionFollowSmoothness <= 0.0f)
		{
			// Zero must remain the exact original fast path for immediate rig attachment.
			m_smoothedCameraPivot = desiredYawRootPosition;
		}
		else
		{
			// An exponential response prevents overshoot, while logarithmic mapping keeps the full 0-100% slider useful.
			const float fastestResponse = 24.0f;
			const float slowestResponse = 1.5f;
			const float followResponse = fastestResponse * powf(slowestResponse / fastestResponse, normalizedCameraPositionFollowSmoothness);
			m_smoothedCameraPivot += (desiredYawRootPosition - m_smoothedCameraPivot) * ExpSmoothingAlpha(followResponse, frameTime);
		}
		// End of Code Modification - Camera Position Follow Smoothness
	}
	const Vec3 boomRootPosition = m_smoothedCameraPivot;
	// End of Code Modification - Named Camera Rig Hierarchy

	// Code Modification - Manual Camera Rig: Use the same yaw and pitch for framing, aim, and the ground-plane movement basis.
	const float effectiveCameraPitch = CLAMP(m_cameraPitch, DEG2RAD(-85.0f), DEG2RAD(85.0f));
	const Quat renderedCameraRotation = Quat::CreateRotationZ(m_cameraYaw) * Quat::CreateRotationX(effectiveCameraPitch);
	const Vec3 cameraForward = renderedCameraRotation.GetColumn1();
	// End of Code Modification - Manual Camera Rig

	if (!bCameraWasInitialized)
	{
		m_cameraWorldPosition = m_bFirstPerson ? desiredYawRootPosition : desiredYawRootPosition - cameraForward * m_cameraDistance;
		m_cameraBoomLength = m_bFirstPerson ? 0.0f : max(0.12f, m_cameraDistance);
		m_bCameraInitialized = true;
	}

	// Code Modification - Hierarchical Camera Rig: Shoulder rotation and boom extension are independent so collision recovery never damps mouse orbit.
	const bool bUseStandardBoomCollision = g_playerCameraCollision != 0;
	Vec3 resolvedPosition = m_cameraWorldPosition;
	Vec3 desiredBoom = ZERO;
	float desiredBoomLength = 0.0f;
	float collisionBoomLength = 0.0f;
	bool bCameraObstructed = false;
	if (m_bFirstPerson)
	{
		const float eyeHeight = m_bIsCrouching ? 1.18f : 1.62f;
		// Code Modification - First-Person Eye Anchor: Keep the view centered at the physical head instead of using a shoulder offset.
		resolvedPosition = m_pEntity->GetWorldPos() + Vec3(0.0f, 0.0f, eyeHeight);
		// End of Code Modification - First-Person Eye Anchor
	}
	else
	{
		const Vec3 desiredPosition = boomRootPosition - cameraForward * m_cameraDistance;
		desiredBoom = desiredPosition - boomRootPosition;
		desiredBoomLength = desiredBoom.GetLength();
		collisionBoomLength = desiredBoomLength;

		if (bUseStandardBoomCollision && m_pEntity->GetPhysics())
		{
			primitives::sphere cameraSphere;
			cameraSphere.center = boomRootPosition;
			// Code Modification - Camera Collision In Smoothing: Predictive radius starts retracting before the real camera sphere reaches geometry.
			// The final sweep still uses the physical radius and remains authoritative for sudden impacts.
			const float physicalCameraRadius = max(0.05f, m_cameraCollisionRadius);
			const float collisionAnticipation = g_playerCameraCollisionInSmoothing <= 0.0f
				? 0.0f : min(1.0f, g_playerCameraCollisionInSmoothing * 0.25f);
			cameraSphere.r = physicalCameraRadius + collisionAnticipation;
			// End of Code Modification - Camera Collision In Smoothing
			IPhysicalEntity* pSkipEntities[1] = { m_pEntity->GetPhysics() };
			geom_contact* pCameraContact = nullptr;
			const float hitDistance = gEnv->pPhysicalWorld->PrimitiveWorldIntersection(
				cameraSphere.type, &cameraSphere, desiredBoom,
				ent_static | ent_terrain | ent_rigid | ent_sleeping_rigid,
				&pCameraContact, 0, (geom_colltype_player << rwi_colltype_bit) | rwi_stop_at_pierceable,
				nullptr, nullptr, 0, pSkipEntities, 1);

			if (hitDistance > 0.0f && hitDistance < desiredBoomLength)
			{
				// Code Modification - Camera Collision Recovery: PWI already returns swept-sphere travel distance.
				// Subtracting the radius again over-compresses the boom and makes props feel like temporary orbit pivots.
				// Add the predictive margin back to approximate the physical sphere's safe center distance.
				collisionBoomLength = max(0.12f, min(desiredBoomLength, hitDistance + collisionAnticipation) - 0.03f);
				// End of Code Modification - Camera Collision Recovery
				bCameraObstructed = true;
			}
		}
	}

	Vec3 nextCameraPosition;
	if (m_bFirstPerson)
	{
		m_cameraBoomLength = 0.0f;
		m_bCameraCollisionRecovering = false;
		m_cameraCollisionRecoverySpeed = 0.0f;
		nextCameraPosition = resolvedPosition;
	}
	else
	{
		if (!bUseStandardBoomCollision)
		{
			// Collision disabled is the original zero-recovery fast path.
			m_cameraBoomLength = desiredBoomLength;
			m_bCameraCollisionRecovering = false;
			m_cameraCollisionRecoverySpeed = 0.0f;
		}
		else if (bCameraObstructed)
		{
			m_bCameraCollisionRecovering = true;
			m_cameraCollisionRecoverySpeed = 0.0f;
			if (g_playerCameraCollisionInSmoothing <= 0.0f)
				m_cameraBoomLength = collisionBoomLength;
			else
				m_cameraBoomLength += (collisionBoomLength - m_cameraBoomLength)
					* ExpSmoothingAlpha(30.0f / max(0.05f, g_playerCameraCollisionInSmoothing), frameTime);
		}
		else if (m_bCameraCollisionRecovering)
		{
			// Code Modification - Camera Collision Response: Ease the scalar boom speed at departure and arrival while leaving gimbal rotation unrestricted.
			const float remainingDistance = max(0.0f, desiredBoomLength - m_cameraBoomLength);
			if (g_playerCameraCollisionOutSmoothing <= 0.0f || remainingDistance <= 0.001f)
			{
				m_cameraBoomLength = desiredBoomLength;
				m_bCameraCollisionRecovering = false;
				m_cameraCollisionRecoverySpeed = 0.0f;
			}
			else
			{
				const float maximumRecoverySpeed = desiredBoomLength / max(0.10f, g_playerCameraCollisionOutSmoothing);
				const float easingDistance = max(0.08f, maximumRecoverySpeed * 0.30f);
				const float normalizedEndDistance = CLAMP(remainingDistance / easingDistance, 0.0f, 1.0f);
				const float endEase = normalizedEndDistance * normalizedEndDistance * (3.0f - 2.0f * normalizedEndDistance);
				const float desiredRecoverySpeed = maximumRecoverySpeed * endEase;
				m_cameraCollisionRecoverySpeed += (desiredRecoverySpeed - m_cameraCollisionRecoverySpeed)
					* ExpSmoothingAlpha(10.0f, frameTime);
				m_cameraBoomLength += min(remainingDistance,
					max(0.0f, m_cameraCollisionRecoverySpeed) * max(0.0f, frameTime));
			}
			// End of Code Modification - Camera Collision Response
		}
		else
		{
			m_cameraBoomLength = desiredBoomLength;
		}

		m_cameraBoomLength = CLAMP(m_cameraBoomLength, 0.12f, max(0.12f, desiredBoomLength));
		nextCameraPosition = boomRootPosition
			+ desiredBoom.GetNormalizedSafe(Vec3(0.0f, -1.0f, 0.0f)) * m_cameraBoomLength;
	}

	// A final sweep protects the rotated camera arm when the gimbal moves rapidly past a corner.
	if (!m_bFirstPerson && bUseStandardBoomCollision && m_pEntity->GetPhysics())
	{
		const Vec3 validatedBoom = nextCameraPosition - boomRootPosition;
		if (!validatedBoom.IsZero(0.001f))
		{
			primitives::sphere motionSphere;
			motionSphere.center = boomRootPosition;
			motionSphere.r = max(0.05f, m_cameraCollisionRadius);
			IPhysicalEntity* pSkipEntities[1] = { m_pEntity->GetPhysics() };
			geom_contact* pMotionContact = nullptr;
			const float motionHitDistance = gEnv->pPhysicalWorld->PrimitiveWorldIntersection(
				motionSphere.type, &motionSphere, validatedBoom,
				ent_static | ent_terrain | ent_rigid | ent_sleeping_rigid,
				&pMotionContact, 0, (geom_colltype_player << rwi_colltype_bit) | rwi_stop_at_pierceable,
				nullptr, nullptr, 0, pSkipEntities, 1);
			if (motionHitDistance > 0.0f && motionHitDistance < validatedBoom.GetLength())
			{
				m_cameraBoomLength = max(0.12f, motionHitDistance - 0.03f);
				nextCameraPosition = boomRootPosition
					+ validatedBoom.GetNormalizedSafe() * m_cameraBoomLength;
				m_bCameraCollisionRecovering = true;
				m_cameraCollisionRecoverySpeed = 0.0f;
			}
		}
	}
	m_cameraWorldPosition = nextCameraPosition;
	// End of Code Modification - Hierarchical Camera Rig

	m_cameraBasis.gameplayAimForward = cameraForward.GetNormalizedSafe(Vec3(0.0f, 1.0f, 0.0f));
	m_cameraBasis.renderForward = m_cameraBasis.gameplayAimForward;

	m_cameraBasis.movementForward = Vec3(m_cameraBasis.gameplayAimForward.x, m_cameraBasis.gameplayAimForward.y, 0.0f).GetNormalizedSafe(Vec3(0.0f, 1.0f, 0.0f));
	m_cameraBasis.movementRight = m_cameraBasis.movementForward.Cross(Vec3(0.0f, 0.0f, 1.0f)).GetNormalizedSafe(Vec3(1.0f, 0.0f, 0.0f));

	const Quat entityRotation = m_pEntity->GetRotation();
	const Quat inverseEntityRotation = entityRotation.GetInverted();
	const Vec3 localCameraPosition = inverseEntityRotation * (m_cameraWorldPosition - m_pEntity->GetWorldPos());
	const Quat localCameraRotation = inverseEntityRotation * renderedCameraRotation;
	m_pCameraComponent->GetTransform()->SetTranslation(localCameraPosition);
	m_pCameraComponent->GetTransform()->SetRotation(CryTransform::CRotation(localCameraRotation));
	// Code Modification - Native Camera Near Plane: Use the dedicated gameplay CVar rather than borrowing a renderer debug variable.
	m_pCameraComponent->SetNearPlane(CLAMP(g_playerCameraNearZ, 0.001f, 0.50f));
	// End of Code Modification - Native Camera Near Plane
	// Code Modification - Camera Field of View: Read the console FOV directly when applying the native camera transform.
	m_pCameraComponent->SetFieldOfView(CryTransform::CAngle::FromDegrees(GetCameraFieldOfView()));
	// End of Code Modification - Camera Field of View

	m_lookAngles.x = effectiveCameraPitch;
	m_lookAngles.z = m_cameraYaw;
}
// End of Code Modification - Camera Frame Pipeline Overview
