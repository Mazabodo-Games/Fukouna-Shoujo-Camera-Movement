#include "PluginStdAfx.h"
#include "PlayerComponent.h"
#include "PlayerTuning.h"

using namespace PlayerTuning;

#include <CryRenderer/IRenderAuxGeom.h>

// Code Modification - Player Debug Capsule: Render the temporary avatar and camera vectors without requiring a model asset.
void CPlayerComponent::DrawPlayerDebugGeometry() const
{
	IRenderAuxGeom* pAux = gEnv->pAuxGeomRenderer;
	if (!pAux)
		return;

	// Code Modification - Player Animation Debug: Show the actual submitted AimTarget and MotionTurn state before the camera-debug early-out.
	if (g_playerAnimationDebug)
	{
		const Vec3 playerPosition = m_pEntity->GetWorldPos();
		const Vec3 targetOrigin = playerPosition + Vec3(0.0f, 0.0f, m_bIsCrouching ? 1.0f : 1.35f);
		const Vec3 bodyForward = m_pEntity->GetWorldRotation().GetColumn1().GetNormalizedSafe(Vec3(0.0f, 1.0f, 0.0f));
		const Vec3 aimDirection = (m_animationDebugAimTarget - targetOrigin).GetNormalizedSafe(bodyForward);
		const ColorB aimColor(255, 80, 220, 255);
		const ColorB bodyColor(70, 190, 255, 255);
		pAux->DrawLine(targetOrigin, aimColor, m_animationDebugAimTarget, aimColor, 3.0f);
		pAux->DrawSphere(m_animationDebugAimTarget, 0.18f, ColorB(255, 80, 220, 190));
		pAux->DrawLine(targetOrigin, bodyColor, targetOrigin + bodyForward * 2.0f, bodyColor, 3.0f);
		pAux->DrawCone(targetOrigin + aimDirection * 1.6f, aimDirection, 0.08f, 0.22f, aimColor);
	}
	// End of Code Modification - Player Animation Debug

	if (!g_playerCameraDebug)
		return;

	const Vec3 up(0.0f, 0.0f, 1.0f);
	// Code Modification - Debug Transform Synchronization: Aux geometry follows the entity's render-synchronized transform instead of sampling a physics bounding box from a different simulation step.
	Vec3 playerPosition = m_pEntity->GetWorldPos();
	const float radius = kPlayerCapsuleRadius;
	float fullHeight = m_bIsCrouching ? kPlayerCrouchingVisualHeight : kPlayerStandingVisualHeight;
	// End of Code Modification - Debug Transform Synchronization
	const Vec3 bottomSphereCenter = playerPosition + up * radius;
	const Vec3 topSphereCenter = playerPosition + up * (fullHeight - radius);
	// Code Modification - Visual Ground Support: Debug color reports the same stable support consumed by Mannequin instead of flashing orange on harmless ramp contact gaps.
	const ColorB capsuleColor = m_bAnimationGrounded ? ColorB(65, 180, 255, 115) : ColorB(255, 155, 70, 115);
	// End of Code Modification - Visual Ground Support
	const Vec3 bodyForward = m_pEntity->GetRotation().GetColumn1().GetNormalizedSafe(Vec3(0.0f, 1.0f, 0.0f));
	const Vec3 bodyRight = bodyForward.Cross(up).GetNormalizedSafe(Vec3(1.0f, 0.0f, 0.0f));

	// Code Modification - First-Person Debug Visibility: Do not render the temporary collider around the active eye camera.
	if (!m_bFirstPerson)
	{
		// Code Modification - Oriented Debug Capsule: AuxGeom primitives keep their polygon facets world-aligned, so build one body-local capsule mesh whose complete silhouette rotates with player yaw.
		static const int segmentCount = 12;
		static const int ringCount = 6;
		static const int vertexCount = 2 + segmentCount * ringCount;
		static const int indexCount = segmentCount * 3 * 2 + (ringCount - 1) * segmentCount * 6;
		Vec3 vertices[vertexCount];
		ColorB vertexColors[vertexCount];
		vtx_idx indices[indexCount];
		const float radialFactors[ringCount] = { 0.5f, 0.8660254f, 1.0f, 1.0f, 0.8660254f, 0.5f };
		const float normalHeightFactors[ringCount] = { -0.8660254f, -0.5f, 0.0f, 0.0f, 0.5f, 0.8660254f };
		const float ringHeights[ringCount] =
		{
			bottomSphereCenter.z - radius * 0.8660254f,
			bottomSphereCenter.z - radius * 0.5f,
			bottomSphereCenter.z,
			topSphereCenter.z,
			topSphereCenter.z + radius * 0.5f,
			topSphereCenter.z + radius * 0.8660254f
		};

		// Code Modification - Debug Capsule Shading: Indexed AuxGeom triangles have no normals, so bake a lightweight directional-light response into their vertex colors.
		const Vec3 debugLightDirection = Vec3(-0.40f, -0.32f, 0.86f).GetNormalized();
		auto BuildShadedColor = [&capsuleColor, &debugLightDirection](const Vec3& normal)
		{
			const float diffuse = max(0.0f, normal.GetNormalizedSafe(Vec3(0.0f, 0.0f, 1.0f)).dot(debugLightDirection));
			const float intensity = 0.38f + diffuse * 0.62f;
			return ColorB(
				(uint8)CLAMP((float)capsuleColor.r * intensity, 0.0f, 255.0f),
				(uint8)CLAMP((float)capsuleColor.g * intensity, 0.0f, 255.0f),
				(uint8)CLAMP((float)capsuleColor.b * intensity, 0.0f, 255.0f),
				capsuleColor.a);
		};

		vertices[0] = bottomSphereCenter - up * radius;
		vertexColors[0] = BuildShadedColor(-up);
		for (int ring = 0; ring < ringCount; ++ring)
		{
			for (int segment = 0; segment < segmentCount; ++segment)
			{
				const float angle = gf_PI2 * (float)segment / (float)segmentCount;
				const Vec3 radialDirection = bodyForward * cosf(angle) + bodyRight * sinf(angle);
				const int vertexIndex = 1 + ring * segmentCount + segment;
				vertices[vertexIndex] = Vec3(playerPosition.x, playerPosition.y, ringHeights[ring])
					+ radialDirection * (radius * radialFactors[ring]);
				const Vec3 vertexNormal = radialDirection * radialFactors[ring] + up * normalHeightFactors[ring];
				vertexColors[vertexIndex] = BuildShadedColor(vertexNormal);
			}
		}
		const int topPoleIndex = vertexCount - 1;
		vertices[topPoleIndex] = topSphereCenter + up * radius;
		vertexColors[topPoleIndex] = BuildShadedColor(up);
		// End of Code Modification - Debug Capsule Shading

		int index = 0;
		for (int segment = 0; segment < segmentCount; ++segment)
		{
			const int next = (segment + 1) % segmentCount;
			indices[index++] = 0;
			indices[index++] = (vtx_idx)(1 + segment);
			indices[index++] = (vtx_idx)(1 + next);
		}
		for (int ring = 0; ring < ringCount - 1; ++ring)
		{
			const int lowerStart = 1 + ring * segmentCount;
			const int upperStart = lowerStart + segmentCount;
			for (int segment = 0; segment < segmentCount; ++segment)
			{
				const int next = (segment + 1) % segmentCount;
				indices[index++] = (vtx_idx)(lowerStart + segment);
				indices[index++] = (vtx_idx)(upperStart + segment);
				indices[index++] = (vtx_idx)(lowerStart + next);
				indices[index++] = (vtx_idx)(lowerStart + next);
				indices[index++] = (vtx_idx)(upperStart + segment);
				indices[index++] = (vtx_idx)(upperStart + next);
			}
		}
		const int topRingStart = 1 + (ringCount - 1) * segmentCount;
		for (int segment = 0; segment < segmentCount; ++segment)
		{
			const int next = (segment + 1) % segmentCount;
			indices[index++] = (vtx_idx)topPoleIndex;
			indices[index++] = (vtx_idx)(topRingStart + next);
			indices[index++] = (vtx_idx)(topRingStart + segment);
		}
		pAux->DrawTriangles(vertices, vertexCount, indices, indexCount, vertexColors);
		// End of Code Modification - Oriented Debug Capsule
	}
	// End of Code Modification - First-Person Debug Visibility

	auto DrawDirection = [pAux](const Vec3& origin, const Vec3& direction, float length, float headRadius, float headHeight, const ColorB& color)
	{
		if (direction.IsZero(0.001f))
			return;
		const Vec3 normalizedDirection = direction.GetNormalizedSafe();
		const Vec3 end = origin + normalizedDirection * length;
		pAux->DrawLine(origin, color, end, color, 3.0f);
		pAux->DrawCone(end, normalizedDirection, headRadius, headHeight, color);
	};

	// Code Modification - Capsule Forward Marker: A compact blue arrow at head level makes the body's actual forward direction readable without covering the player.
	if (!m_bFirstPerson)
	{
		// Code Modification - Capsule Orientation Stripe: The rotationally symmetric debug capsule needs a front stripe to make body yaw visible during strafe and lock orbit.
		const Vec3 stripeOffset = bodyForward * (radius + 0.008f);
		pAux->DrawLine(bottomSphereCenter + stripeOffset, ColorB(55, 135, 255, 230),
			topSphereCenter + stripeOffset, ColorB(55, 135, 255, 230), 3.0f);
		// End of Code Modification - Capsule Orientation Stripe
		const Vec3 headArrowOrigin = topSphereCenter + bodyForward * (radius + 0.025f);
		DrawDirection(headArrowOrigin, bodyForward, 0.32f, 0.055f, 0.14f, ColorB(55, 135, 255, 255));
	}
	// End of Code Modification - Capsule Forward Marker

	// Code Modification - Reference Debug Arrows: Ground-level origins and persistent directions reproduce the angularspeedfix visual language.
	const Vec3 arrowOrigin = playerPosition + up * 0.08f;
	DrawDirection(arrowOrigin, m_pEntity->GetRotation().GetColumn1(), m_debugFacingLength,
		min(0.13f, m_debugFacingLength * 0.055f), min(0.42f, m_debugFacingLength * 0.18f), ColorB(255, 220, 65, 255));
	DrawDirection(arrowOrigin + up * 0.04f, m_lastRequestedMovementDirection, 2.3f, 0.11f, 0.35f, ColorB(65, 255, 115, 255));
	DrawDirection(arrowOrigin + up * 0.08f, m_cameraBasis.movementForward, 1.8f, 0.10f, 0.32f, ColorB(80, 220, 255, 255));
	// End of Code Modification - Reference Debug Arrows

	// The ground cone makes the actual Q acquisition angle visible without adding gameplay queries.
	const float coneLength = 8.0f;
	const float coneAngle = DEG2RAD(m_cameraLockAngle);
	const float cameraYaw = DirectionToYaw(m_cameraBasis.movementForward);
	for (int side = -1; side <= 1; side += 2)
	{
		const float yaw = cameraYaw + coneAngle * (float)side;
		const Vec3 coneDirection(-sinf(yaw), cosf(yaw), 0.0f);
		pAux->DrawLine(playerPosition + up * 0.025f, ColorB(77, 166, 255, 105),
			playerPosition + up * 0.025f + coneDirection * coneLength, ColorB(77, 166, 255, 105), 1.0f);
	}

	// Code Modification - Reference Camera Debug Line: Show the actual rendered camera relationship without the obsolete purple boom guide.
	const Vec3 cameraLineTarget = playerPosition + up * min(1.2f, fullHeight * 0.67f);
	pAux->DrawLine(m_cameraWorldPosition, ColorB(100, 184, 255, 145), cameraLineTarget, ColorB(100, 184, 255, 145), 1.5f);
	// End of Code Modification - Reference Camera Debug Line

	Vec3 lockPosition;
	if (GetLockTargetPosition(lockPosition))
	{
		pAux->DrawSphere(lockPosition, 0.28f, ColorB(255, 75, 155, 160));
		pAux->DrawLine(arrowOrigin, ColorB(255, 75, 155, 220), lockPosition, ColorB(255, 75, 155, 220), 2.0f);
	}
}
// End of Code Modification - Player Debug Capsule
