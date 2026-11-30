#include "PluginStdAfx.h"
#include "PlayerCollisionQueries.h"

#include <CryPhysics/physinterface.h>

bool PlayerCollisionQueries::HasVerticalExpansionSpace(const IEntity& player, float capsuleRadius, float currentTop, float desiredTop)
{
	if (!gEnv || !gEnv->pPhysicalWorld || desiredTop <= currentTop)
		return false;

	const float addedHeight = max(0.02f, desiredTop - currentTop);
	primitives::capsule headroomCapsule;
	headroomCapsule.center = player.GetWorldPos() + Vec3(0.0f, 0.0f, currentTop + addedHeight * 0.5f);
	headroomCapsule.axis = Vec3(0.0f, 0.0f, 1.0f);
	headroomCapsule.r = max(0.05f, capsuleRadius - 0.025f);
	headroomCapsule.hh = max(0.0f, addedHeight * 0.5f - headroomCapsule.r);

	IPhysicalEntity* skipEntities[1] = { player.GetPhysics() };
	geom_contact* contact = nullptr;
	const float intersection = gEnv->pPhysicalWorld->PrimitiveWorldIntersection(
		headroomCapsule.type, &headroomCapsule, ZERO,
		ent_static | ent_terrain | ent_rigid | ent_sleeping_rigid | ent_living,
		&contact, 0, (geom_colltype_player << rwi_colltype_bit) | rwi_stop_at_pierceable,
		nullptr, nullptr, 0, skipEntities, skipEntities[0] ? 1 : 0);
	return intersection <= 0.0f;
}
// End of Code Modification - Player Collision Query Boundary
