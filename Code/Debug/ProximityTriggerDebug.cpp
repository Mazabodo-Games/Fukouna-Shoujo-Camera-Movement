#include "PluginStdAfx.h"
#include "ProximityTriggerDebug.h"

#include <CryRenderer/IRenderAuxGeom.h>

// Code Modification - Shared Proximity Trigger Debug: One opt-in CVar and labeled state colors make unrelated trigger systems readable in the same scene.
namespace ProjectDebug
{
	// Debug volumes remain opt-in because ordinary play should not display authoring helpers or pay their draw cost.
	int g_drawProximityTriggers = 0;

	void RegisterProximityTriggerCVars()
	{
		if (gEnv && gEnv->pConsole && !gEnv->pConsole->GetCVar("g_draw_proximity_triggers"))
		{
			REGISTER_CVAR2("g_draw_proximity_triggers", &g_drawProximityTriggers, g_drawProximityTriggers, VF_NULL,
				"Draw labeled project proximity trigger volumes in game and editor. 0 = fast path off, 1 = draw all registered proximity triggers.");
		}
	}

	bool ShouldDrawProximityTriggers()
	{
		return g_drawProximityTriggers != 0 && gEnv && gEnv->pAuxGeomRenderer;
	}

	namespace
	{
		ColorB GetStateColor(EProximityTriggerState state, const SProximityTriggerPalette& palette)
		{
			switch (state)
			{
			case EProximityTriggerState::Inactive:  return palette.inactive;
			case EProximityTriggerState::Active:    return palette.active;
			case EProximityTriggerState::Triggered: return palette.triggered;
			case EProximityTriggerState::Armed:
			default:                                return palette.armed;
			}
		}

		const char* GetStateLabel(EProximityTriggerState state)
		{
			switch (state)
			{
			case EProximityTriggerState::Inactive:  return "INACTIVE";
			case EProximityTriggerState::Active:    return "ACTIVE";
			case EProximityTriggerState::Triggered: return "TRIGGERED";
			case EProximityTriggerState::Armed:
			default:                                return "ARMED";
			}
		}
	}

	void DrawProximityTrigger(const Matrix34& worldTransform, const Vec3& size, const char* systemName,
		const char* triggerName, EProximityTriggerState state, const SProximityTriggerPalette& palette)
	{
		if (!ShouldDrawProximityTriggers())
			return;

		const Vec3 halfSize(max(0.05f, fabsf(size.x)) * 0.5f,
			max(0.05f, fabsf(size.y)) * 0.5f, max(0.05f, fabsf(size.z)) * 0.5f);
		const ColorB color = GetStateColor(state, palette);
		IRenderAuxGeom& auxGeom = *gEnv->pAuxGeomRenderer;
		const SAuxGeomRenderFlags previousFlags = auxGeom.GetRenderFlags();
		auxGeom.SetRenderFlags(e_Mode3D | e_AlphaBlended | e_DrawInFrontOff | e_FillModeSolid
			| e_CullModeNone | e_DepthWriteOff | e_DepthTestOn);
		auxGeom.DrawAABB(AABB(-halfSize, halfSize), worldTransform, true,
			ColorB(color.r, color.g, color.b, 55), eBBD_Faceted);
		auxGeom.SetRenderFlags(previousFlags);
		auxGeom.DrawAABB(AABB(-halfSize, halfSize), worldTransform, false,
			ColorB(color.r, color.g, color.b, 235), eBBD_Faceted);

		// Keep labels above the local top face so neither camera angle nor rotated volumes place diagnostic text inside the trigger.
		const Vec3 labelPosition = worldTransform.TransformPoint(Vec3(0.0f, 0.0f, halfSize.z + 0.35f));
		const ColorF labelColor(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f, 1.0f);
		IRenderAuxText::DrawLabelExF(labelPosition, 1.2f, labelColor, true, true, "%s | %s | %s",
			systemName ? systemName : "PROXIMITY", triggerName ? triggerName : "TRIGGER", GetStateLabel(state));
	}
}
// End of Code Modification - Shared Proximity Trigger Debug
