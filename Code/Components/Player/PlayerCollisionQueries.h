#pragma once

#include <CryEntitySystem/IEntity.h>

// Code Modification - Player Collision Query Boundary: Reusable world tests remain independent from locomotion state so future abilities can share safe stance transitions.
namespace PlayerCollisionQueries
{
	bool HasVerticalExpansionSpace(const IEntity& player, float capsuleRadius, float currentTop, float desiredTop);
}
// End of Code Modification - Player Collision Query Boundary
