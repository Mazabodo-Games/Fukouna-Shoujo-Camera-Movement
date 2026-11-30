#pragma once

#include <CryMath/Cry_Math.h>

// Code Modification - Camera Direction Contract: Keep the rendered view, gameplay aim, and horizontal movement directions explicit for spline handoffs.
namespace PlayerCamera
{
	struct SCameraBasis
	{
		Vec3 renderForward = Vec3(0.0f, 1.0f, 0.0f);
		Vec3 gameplayAimForward = Vec3(0.0f, 1.0f, 0.0f);
		Vec3 movementForward = Vec3(0.0f, 1.0f, 0.0f);
		Vec3 movementRight = Vec3(1.0f, 0.0f, 0.0f);
	};
}
// End of Code Modification - Camera Direction Contract
