#pragma once

#include <CryMath/Cry_Math.h>

// Code Modification - Shared Proximity Trigger Debug: A common vocabulary keeps future gameplay trigger boxes distinguishable without coupling their logic.
// Preview contract for every project proximity volume:
// 1. g_draw_proximity_triggers is off by default and is an extra overlay, never a replacement for ordinary Sandbox authoring previews.
// 2. With the CVar off, selected components retain their basic edit-mode preview, while gameplay displays no proximity diagnostics.
// 3. With the CVar on, volumes render in Sandbox edit mode and gameplay regardless of entity selection or editor helper visibility.
// 4. The global overlay draws proximity boxes only; spline lines, control points, tangents, and unrelated component data stay out of it.
// 5. Volumes use a translucent solid plus a readable wireframe so both occupied space and boundaries remain obvious.
// 6. Labels stay above the local top face and use only "SYSTEM | VOLUME | STATE"; entity instance names and unrelated diagnostics are forbidden.
// 7. States are consistent across systems: INACTIVE, ARMED, ACTIVE, and TRIGGERED, with ACTIVE reserved for current overlap.
// 8. Every subsystem must provide a distinct palette so overlapping trigger families remain identifiable before reading their labels.
namespace ProjectDebug
{
	enum class EProximityTriggerState : uint8
	{
		Inactive = 0,
		Armed,
		Active,
		Triggered
	};

	struct SProximityTriggerPalette
	{
		SProximityTriggerPalette(const ColorB& inactiveColor, const ColorB& armedColor,
			const ColorB& activeColor, const ColorB& triggeredColor)
			: inactive(inactiveColor)
			, armed(armedColor)
			, active(activeColor)
			, triggered(triggeredColor)
		{}

		ColorB inactive;
		ColorB armed;
		ColorB active;
		ColorB triggered;
	};

	extern int g_drawProximityTriggers;

	void RegisterProximityTriggerCVars();
	bool ShouldDrawProximityTriggers();
	void DrawProximityTrigger(const Matrix34& worldTransform, const Vec3& size, const char* systemName,
		const char* triggerName, EProximityTriggerState state, const SProximityTriggerPalette& palette);
}
// End of Code Modification - Shared Proximity Trigger Debug
