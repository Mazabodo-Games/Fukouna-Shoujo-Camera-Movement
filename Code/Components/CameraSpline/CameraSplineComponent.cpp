#include "PluginStdAfx.h"
#include "CameraSplineComponent.h"
#include "Debug/ProximityTriggerDebug.h"
#include "Components/Player/PlayerComponent.h"

#include <CryCore/StaticInstanceList.h>
#include <CryMath/Cry_Camera.h>
#include <CryPhysics/physinterface.h>
#include <CryRenderer/IRenderAuxGeom.h>
#include <CrySchematyc/Env/Elements/EnvComponent.h>
#include <CrySchematyc/Env/Elements/EnvFunction.h>
#include <CrySchematyc/Env/Elements/EnvSignal.h>
#include <CrySchematyc/Env/IEnvRegistrar.h>
#include <CrySchematyc/IObject.h>
#include <CrySerialization/Decorators/ActionButton.h>

namespace
{
	CCameraSplineComponent* g_pActiveCameraSpline = nullptr;

	Schematyc::CArray<SCameraSplinePoint> CreateDefaultCameraSplinePoints()
	{
		Schematyc::CArray<SCameraSplinePoint> points;
		points.PushBack(SCameraSplinePoint(Vec3(-5.0f, 0.0f, 2.5f), Vec3(-1.5f, 0.0f, 0.0f), Vec3(3.0f, 0.0f, 0.0f)));
		points.PushBack(SCameraSplinePoint(Vec3(5.0f, 0.0f, 2.5f), Vec3(-3.0f, 0.0f, 0.0f), Vec3(1.5f, 0.0f, 0.0f)));
		return points;
	}

	float SmoothnessToLambda(float smoothness, float fastResponse, float slowResponse)
	{
		// Match the reference prototype: 0 is responsive and 1 is deliberately soft, with useful range across the full slider.
		return fastResponse * powf(slowResponse / fastResponse, CLAMP(smoothness, 0.0f, 1.0f));
	}

	float SmoothStep(float value)
	{
		const float t = CLAMP(value, 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}

	class CCameraSplineResetAction final : public Serialization::IActionButton
	{
	public:
		explicit CCameraSplineResetAction(CCameraSplineComponent* pComponent)
			: m_pComponent(pComponent)
		{}

		virtual void Callback() const override
		{
			if (m_pComponent)
				m_pComponent->ResetEditorCameraTuning();
		}
		virtual const char* Icon() const override { return ""; }
		virtual Serialization::IActionButtonPtr Clone() const override
		{
			return Serialization::IActionButtonPtr(new CCameraSplineResetAction(m_pComponent));
		}

	private:
		CCameraSplineComponent* m_pComponent = nullptr;
	};

	class CCameraSplinePreviewer final : public IEntityComponentPreviewer
	{
	public:
		virtual void SerializeProperties(Serialization::IArchive&) override {}
		virtual void Render(const IEntity&, const IEntityComponent& component, SEntityPreviewContext&) const override
		{
			const_cast<CCameraSplineComponent&>(static_cast<const CCameraSplineComponent&>(component)).DrawSpline(true);
		}
	};
}

// Code Modification - Camera Spline Types: Reflected nested data gives the Sandbox a resizable point list with independently editable endpoints and handles.
void ReflectType(Schematyc::CTypeDesc<ECameraSplineTangentMode>& desc)
{
	desc.SetGUID("{A9D0BC69-A854-478D-9125-699B7622D888}"_cry_guid);
	desc.SetLabel("Camera Spline Tangent Mode");
	desc.SetDefaultValue(ECameraSplineTangentMode::Automatic);
	desc.AddConstant(ECameraSplineTangentMode::Automatic, "Automatic", "Automatic");
	desc.AddConstant(ECameraSplineTangentMode::Aligned, "Aligned", "Aligned");
	desc.AddConstant(ECameraSplineTangentMode::Free, "Free", "Free");
}

void SCameraSplinePoint::ReflectType(Schematyc::CTypeDesc<SCameraSplinePoint>& desc)
{
	desc.SetGUID("{F10F4773-E82F-4E0F-8FC1-8F56481AB644}"_cry_guid);
	desc.SetLabel("Camera Spline Point");
	desc.AddMember(&SCameraSplinePoint::position, 'posi', "Position", "Position", "Local X/Y/Z position in meters relative to the Camera Spline entity root. Moving the root moves every point together.", Vec3(ZERO));
	desc.AddMember(&SCameraSplinePoint::incomingTangent, 'tgin', "IncomingTangent", "Incoming Tangent", "Local Bézier handle entering this point. Direction bends the incoming curve; handle length controls how strongly it bends.", Vec3(-1.0f, 0.0f, 0.0f));
	desc.AddMember(&SCameraSplinePoint::outgoingTangent, 'tgou', "OutgoingTangent", "Outgoing Tangent", "Local Bézier handle leaving this point. Direction bends the outgoing curve; handle length controls how strongly it bends.", Vec3(1.0f, 0.0f, 0.0f));
	desc.AddMember(&SCameraSplinePoint::tangentMode, 'tgmd', "TangentMode", "Tangent Mode", "Automatic derives a smooth handle, Aligned shares one axis, and Free preserves both handles.", ECameraSplineTangentMode::Automatic);
}

void SCameraSplineTrigger::ReflectType(Schematyc::CTypeDesc<SCameraSplineTrigger>& desc)
{
	desc.SetGUID("{FB4DA3E8-2639-4390-91C4-A24BAEC8C279}"_cry_guid);
	desc.SetLabel("Camera Spline Trigger");
	desc.AddMember(&SCameraSplineTrigger::size, 'size', "Size", "Size", "Full local box dimensions in meters: X width, Y depth, Z height. These are full dimensions, not half-extents.", Vec3(1.3f, 1.3f, 2.0f));
	desc.AddMember(&SCameraSplineTrigger::rotationDegrees, 'rota', "Rotation", "Rotation", "Local Euler rotation in degrees around X, Y, and Z. This rotates both detection and debug preview.", Vec3(ZERO));
	desc.AddMember(&SCameraSplineTrigger::endpointOffset, 'offs', "EndpointOffset", "Endpoint Offset", "Local X/Y/Z offset in meters from A or B while the trigger remains attached to that endpoint.", Vec3(ZERO));
	desc.AddMember(&SCameraSplineTrigger::detachedFromEndpoint, 'dtch', "Detached", "Independent From Endpoint", "Keeps this collider fixed relative to the Camera Spline root when point A or B moves.", false);
	desc.AddMember(&SCameraSplineTrigger::detachedPosition, 'dpos', "DetachedPosition", "Independent Position", "Local collider-center position in meters used only while Independent From Endpoint is enabled. Moving the spline root still moves it.", Vec3(ZERO));
}

void ReflectType(Schematyc::CTypeDesc<SCameraSplineTriggerASignal>& desc)
{
	desc.SetGUID("{C070108D-FCF4-4DFD-B36F-AAD3583DB431}"_cry_guid);
	desc.SetLabel("On Trigger A Entered");
}

void ReflectType(Schematyc::CTypeDesc<SCameraSplineTriggerBSignal>& desc)
{
	desc.SetGUID("{50F77F3C-ED6D-4751-8940-E6385526488D}"_cry_guid);
	desc.SetLabel("On Trigger B Entered");
}

void ReflectType(Schematyc::CTypeDesc<SCameraSplineActivatedSignal>& desc)
{
	desc.SetGUID("{DD88E587-54BE-46B0-A710-2E96FE05F33E}"_cry_guid);
	desc.SetLabel("On Camera Spline Activated");
}

void ReflectType(Schematyc::CTypeDesc<SCameraSplineReachedEndSignal>& desc)
{
	desc.SetGUID("{17EE4310-9476-4DE0-A032-F033800016BA}"_cry_guid);
	desc.SetLabel("On Camera Spline Reached End");
}

void ReflectType(Schematyc::CTypeDesc<SCameraSplineDeactivatedSignal>& desc)
{
	desc.SetGUID("{F831BF98-14A6-474B-884C-FCB6B3B917D8}"_cry_guid);
	desc.SetLabel("On Camera Spline Deactivated");
}
// End of Code Modification - Camera Spline Types

CCameraSplineComponent::CCameraSplineComponent()
	: m_points(CreateDefaultCameraSplinePoints())
{}

void CCameraSplineComponent::ReflectType(Schematyc::CTypeDesc<CCameraSplineComponent>& desc)
{
	desc.SetGUID(GetCID());
	desc.SetEditorCategory("Game/Cameras");
	desc.SetLabel("Camera Spline");
	desc.SetDescription("Blends the active player camera onto a virtual point that follows an editable Bézier spline between endpoint triggers.");
	desc.SetIcon("icons:General/Camera.ico");
	desc.SetComponentFlags({ IEntityComponent::EFlags::Singleton, IEntityComponent::EFlags::Socket, IEntityComponent::EFlags::Attach, IEntityComponent::EFlags::ClientOnly });

	desc.AddMember(&CCameraSplineComponent::m_bEnabled, 'enab', "Enabled", "Enabled", "Enables trigger checks and camera override. New Camera Splines start enabled; disabling preserves the original camera fast path.", true);
	const Schematyc::CArray<SCameraSplinePoint> defaultPoints = CreateDefaultCameraSplinePoints();
	desc.AddMember(&CCameraSplineComponent::m_editorPointA, 'edpa', "PointA", "A", "Start endpoint of the Camera Spline.", defaultPoints.At(0));
	desc.AddMember(&CCameraSplineComponent::m_editorExtraPoints, 'edxp', "ExtraPoints", "Extra Points", "Optional numbered points between A and B.", Schematyc::CArray<SCameraSplinePoint>());
	desc.AddMember(&CCameraSplineComponent::m_editorPointB, 'edpb', "PointB", "B", "End endpoint of the Camera Spline.", defaultPoints.At(1));
	// Hidden legacy storage preserves every spline authored before the Inspector separated A, extra points, and B.
	desc.AddMember(&CCameraSplineComponent::m_points, 'pnts', "Points", "^", "Internal compatibility storage.", CreateDefaultCameraSplinePoints());
	desc.AddMember(&CCameraSplineComponent::m_editorPointLayoutVersion, 'epvr', "EditorPointLayoutVersion", "^", "Internal editor layout version.", 0u);
	desc.AddMember(&CCameraSplineComponent::m_bClosedLoop, 'loop', "ClosedLoop", "Closed Loop", "Connects the last control point back to the first.", false);
	desc.AddMember(&CCameraSplineComponent::m_samplesPerSegment, 'smpl', "SamplesPerSegment", "Arc Samples Per Segment", "Samples cached for each Bézier segment. Higher values improve distance accuracy on sharp curves but increase cache rebuild CPU work. Default: 24.", 24u);
	desc.AddMember(&CCameraSplineComponent::m_bFollowPlayerProgress, 'fply', "FollowPlayerProgress", "Follow Player Progress", "Maps real horizontal player travel between Trigger A and Trigger B while keeping the camera behind by Follow Distance.", true);
	desc.AddMember(&CCameraSplineComponent::m_movementSpeed, 'sped', "MovementSpeed", "Automatic Speed", "Rail speed in meters per second, used only when Follow Player Progress is disabled. Zero stops automatic movement. Default: 3 m/s.", 3.0f);
	desc.AddMember(&CCameraSplineComponent::m_railTrailingDistance, 'rtds', "RailTrailingDistance", "Follow Distance", "Desired distance in meters behind the player's real rail progress. It never pushes the camera beyond A or B. Default: 4 m.", 4.0f);
	desc.AddMember(&CCameraSplineComponent::m_cameraEndpointPadding, 'repp', "CameraEndpointPadding", "Camera Endpoint Padding", "Preferred distance reserved inside A and B. When the player approaches the camera, retreat may use this reserved area but still keeps a small physical margin from the exact endpoint. Default: 2 m.", 2.0f);
	desc.AddMember(&CCameraSplineComponent::m_positionFollowDeadZone, 'rfdz', "PositionFollowDeadZone", "Position Follow Dead Zone", "Base rail-space distance the player may move before the camera changes position. Inside it the camera only rotates; it expands off-rail but is bypassed when the player gets physically close to the camera. Default: 2 m.", 2.0f);
	desc.AddMember(&CCameraSplineComponent::m_offRailFollowFalloff, 'roff', "OffRailFollowFalloff", "Off-Rail Follow Falloff", "Perpendicular distance from the A-B rail axis where positional follow response falls to half speed. Farther players move the camera more subtly while rotation still frames them. Default: 6 m.", 6.0f);
	desc.AddMember(&CCameraSplineComponent::m_railPositionSmoothness, 'rpsm', "RailPositionSmoothness", "Rail Position Smoothness", "Controls rail acceleration and deceleration after leaving the Position Follow Dead Zone. 0 accelerates quickly; 1 starts and stops softly. The camera remains on the spline. Default: 0.88.", 0.88f);
	desc.AddMember(&CCameraSplineComponent::m_railRotationSmoothness, 'rrsm', "RailRotationSmoothness", "Rail Rotation Smoothness", "Controls how softly the camera turns toward its look target. 0 turns quickly; 1 turns slowly. It does not affect position. Default: 0.90.", 0.90f);
	desc.AddMember(&CCameraSplineComponent::m_railPredictionTime, 'rptm', "RailPredictionTime", "Prediction Time", "Seconds of horizontal player velocity used to place the future look target. Runtime range: 0 to 3 seconds. It does not move rail progress. Default: 3.", 3.0f);
	desc.AddMember(&CCameraSplineComponent::m_railPredictionStrength, 'rpst', "RailPredictionStrength", "Prediction Strength", "How much the camera looks toward the predicted position. 0 disables prediction; 1 uses the full prediction. It does not move rail progress. Default: 0.7.", 0.7f);
	desc.AddMember(&CCameraSplineComponent::m_maximumPredictionDistance, 'rpmd', "MaximumPredictionDistance", "Maximum Prediction Distance", "Maximum horizontal look-ahead in meters. Near the camera this distance is reduced automatically so the view returns to the character instead of pitching down. Default: 3 m.", 3.0f);
	// Hidden legacy storage preserves authored components while the visible UI exposes direct time values instead of an abstract smoothness.
	desc.AddMember(&CCameraSplineComponent::m_railBlendSmoothness, 'rbsm', "RailBlendSmoothness", "^", "Legacy blend smoothness retained for level compatibility.", 0.78f);
	desc.AddMember(&CCameraSplineComponent::m_blendInTime, 'rbit', "BlendInTime", "Blend In Time", "Seconds used to transition position and rotation together from the normal player camera to the Camera Spline after Trigger A or B activates it. Default: 3 seconds.", 3.0f);
	desc.AddMember(&CCameraSplineComponent::m_blendOutTime, 'rbot', "BlendOutTime", "Blend Out Time", "Seconds used to transition position and rotation together from the Camera Spline back to the normal player camera when it deactivates. Default: 3 seconds.", 3.0f);
	desc.AddMember(&CCameraSplineComponent::m_positionBlend, 'rbps', "PositionBlend", "Position Blend", "Amount of spline position applied at full ownership. 0 keeps the normal player-camera position; 1 places it fully on the spline. Entry and exit still use Blend In/Out Time. Default: 1.", 1.0f);
	desc.AddMember(&CCameraSplineComponent::m_rotationBlend, 'rbrt', "RotationBlend", "Rotation Blend", "Amount of spline look rotation applied at full ownership. 0 keeps normal player-camera rotation; 1 fully looks from the rail toward the spline target. Entry and exit still use Blend In/Out Time. Default: 1.", 1.0f);
	desc.AddMember(&CCameraSplineComponent::m_targetOffset, 'toff', "TargetOffset", "Target Offset", "Target-local look offset in meters: X moves sideways, Y moves forward/back, and Z moves the framing point up/down. The default Z aims near the character's head: 0, 0, 1.65.", Vec3(0.0f, 0.0f, 1.65f));
	desc.AddMember(&CCameraSplineComponent::m_targetEntityName, 'trgt', "TargetEntityName", "Target Entity Name", "Optional explicit target; empty resolves the local GameSDK or project player.", Schematyc::CSharedString());
	desc.AddMember(&CCameraSplineComponent::m_triggerA, 'trga', "TriggerA", "Trigger A", "Start endpoint detection box.", SCameraSplineTrigger());
	desc.AddMember(&CCameraSplineComponent::m_triggerB, 'trgb', "TriggerB", "Trigger B", "End endpoint detection box.", SCameraSplineTrigger());
	desc.AddMember(&CCameraSplineComponent::m_bBidirectional, 'bidi', "Bidirectional", "Bidirectional", "Entering B while inactive starts travel toward A.", true);
	desc.AddMember(&CCameraSplineComponent::m_bDeactivateAtSplineEnd, 'daen', "DeactivateAtEnd", "Deactivate At Spline End", "Blends out automatically on reaching the opposite endpoint instead of waiting for its trigger.", false);
	desc.AddMember(&CCameraSplineComponent::m_bDebugDraw, 'dbug', "DebugDraw", "Editor Preview", "Shows the spline, tangents, follow point, and wireframe trigger boxes only while authoring in the Sandbox.", true);
}

static void RegisterCameraSplineComponent(Schematyc::IEnvRegistrar& registrar)
{
	Schematyc::CEnvRegistrationScope scope = registrar.Scope(IEntity::GetEntityScopeGUID());
	auto pComponent = SCHEMATYC_MAKE_ENV_COMPONENT(CCameraSplineComponent);
	pComponent->SetDescription("Editable camera-follow spline with endpoint triggers and smooth ownership-free blending.");
	Schematyc::CEnvRegistrationScope componentScope = scope.Register(pComponent);

	componentScope.Register(SCHEMATYC_MAKE_ENV_SIGNAL(SCameraSplineTriggerASignal));
	componentScope.Register(SCHEMATYC_MAKE_ENV_SIGNAL(SCameraSplineTriggerBSignal));
	componentScope.Register(SCHEMATYC_MAKE_ENV_SIGNAL(SCameraSplineActivatedSignal));
	componentScope.Register(SCHEMATYC_MAKE_ENV_SIGNAL(SCameraSplineReachedEndSignal));
	componentScope.Register(SCHEMATYC_MAKE_ENV_SIGNAL(SCameraSplineDeactivatedSignal));

	auto pActivateStart = SCHEMATYC_MAKE_ENV_FUNCTION(&CCameraSplineComponent::ActivateFromStart, "{4A9A716F-F9E8-41F9-A4D3-8D52D8CC102E}"_cry_guid, "ActivateFromStart");
	pActivateStart->SetDescription("Activate the rail from endpoint A without requiring a trigger entry.");
	componentScope.Register(pActivateStart);
	auto pActivateEnd = SCHEMATYC_MAKE_ENV_FUNCTION(&CCameraSplineComponent::ActivateFromEnd, "{3AEFD2E9-1A69-430B-B0E0-54676027A42F}"_cry_guid, "ActivateFromEnd");
	pActivateEnd->SetDescription("Activate the rail from endpoint B and travel toward A.");
	componentScope.Register(pActivateEnd);
	auto pDeactivate = SCHEMATYC_MAKE_ENV_FUNCTION(&CCameraSplineComponent::Deactivate, "{E3CB4D0D-1847-45C9-87E8-B91D8703631B}"_cry_guid, "Deactivate");
	pDeactivate->SetDescription("Blend back to the ordinary player camera.");
	componentScope.Register(pDeactivate);
}

CRY_STATIC_AUTO_REGISTER_FUNCTION(&RegisterCameraSplineComponent)


void CCameraSplineComponent::Initialize()
{
	// Upgrade only the original generated default so authored trigger sizes remain untouched.
	const Vec3 legacyDefaultSize(2.0f, 2.0f, 2.5f);
	const Vec3 groundedDefaultSize(1.3f, 1.3f, 2.0f);
	if (m_triggerA.size == legacyDefaultSize)
		m_triggerA.size = groundedDefaultSize;
	if (m_triggerB.size == legacyDefaultSize)
		m_triggerB.size = groundedDefaultSize;
	// Version zero migrates the original all-in-one point array; newer entities rebuild runtime storage from A/Extra Points/B.
	if (m_editorPointLayoutVersion > 0)
		SyncRuntimePointsFromEditorLayout();
	m_previousPointCount = m_points.Size();
	if (m_points.Size() >= 2)
	{
		m_preservedEndpointA = m_points.At(0);
		m_preservedEndpointB = m_points.At(m_points.Size() - 1);
		m_bEndpointSnapshotValid = true;
	}
	NormalizeControlPoints();
	SyncEditorLayoutFromRuntimePoints();
	RebuildSplineCache();
	ResetRuntimeState();
	m_bPreviousTriggerADetached = m_triggerA.detachedFromEndpoint;
	m_bPreviousTriggerBDetached = m_triggerB.detachedFromEndpoint;
	m_pEntity->UpdateComponentEventMask(this);
}

void CCameraSplineComponent::OnShutDown()
{
	if (g_pActiveCameraSpline == this)
		g_pActiveCameraSpline = nullptr;
}

uint64 CCameraSplineComponent::GetEventMask() const
{
	uint64 mask = ENTITY_EVENT_BIT(ENTITY_EVENT_COMPONENT_PROPERTY_CHANGED)
		| ENTITY_EVENT_BIT(ENTITY_EVENT_XFORM) | ENTITY_EVENT_BIT(ENTITY_EVENT_RESET)
		| ENTITY_EVENT_BIT(ENTITY_EVENT_START_GAME);
	// Editor updates keep the global proximity overlay visible for every Camera Spline, not only the selected entity.
	if ((gEnv && gEnv->IsEditor()) || m_bEnabled || m_bFollowing || m_blendWeight > 0.0f)
		mask |= ENTITY_EVENT_BIT(ENTITY_EVENT_UPDATE);
	return mask;
}

void CCameraSplineComponent::ProcessEvent(const SEntityEvent& event)
{
	switch (event.event)
	{
	case ENTITY_EVENT_UPDATE:
		if (!gEnv->IsEditing())
			UpdateRuntime(max(0.0f, event.fParam[0]));
		// The global overlay remains the only Camera Spline diagnostic allowed during gameplay.
		if (ProjectDebug::ShouldDrawProximityTriggers())
			DrawSpline(false);
		break;
	case ENTITY_EVENT_COMPONENT_PROPERTY_CHANGED:
		SyncRuntimePointsFromEditorLayout();
		NormalizeControlPoints();
		SyncEditorLayoutFromRuntimePoints();
		CaptureDetachedTriggerPositions();
		m_bCacheDirty = true;
		if (!m_bEnabled)
		{
			m_bFollowing = false;
			m_blendWeight = 0.0f;
			m_bBlendOutPending = false;
			if (g_pActiveCameraSpline == this)
				g_pActiveCameraSpline = nullptr;
		}
		m_pEntity->UpdateComponentEventMask(this);
		break;
	case ENTITY_EVENT_XFORM:
		m_bCacheDirty = true;
		break;
	case ENTITY_EVENT_RESET:
	case ENTITY_EVENT_START_GAME:
		m_bCacheDirty = true;
		RebuildSplineCache();
		ResetRuntimeState();
		m_pEntity->UpdateComponentEventMask(this);
		break;
	}
}

void CCameraSplineComponent::NormalizeControlPoints()
{
	const float defaultSpacing = 3.0f;
	const uint32 pointCount = m_points.Size();
	if (pointCount == 0)
	{
		// An Inspector array can briefly reach zero; restore the authored endpoints instead of creating a different rail.
		if (m_bEndpointSnapshotValid)
		{
			m_points.PushBack(m_preservedEndpointA);
			m_points.PushBack(m_preservedEndpointB);
		}
		else
		{
			m_points.PushBack(SCameraSplinePoint(Vec3(-defaultSpacing * 0.5f, 0.0f, 2.5f),
				Vec3(-1.0f, 0.0f, 0.0f), Vec3(1.0f, 0.0f, 0.0f)));
			m_points.PushBack(SCameraSplinePoint(Vec3(defaultSpacing * 0.5f, 0.0f, 2.5f),
				Vec3(-1.0f, 0.0f, 0.0f), Vec3(1.0f, 0.0f, 0.0f)));
		}
	}
	else if (pointCount == 1)
	{
		if (m_bEndpointSnapshotValid)
		{
			m_points.At(0) = m_preservedEndpointA;
			m_points.PushBack(m_preservedEndpointB);
		}
		else
		{
			const Vec3 newPosition = m_points.At(0).position + Vec3(defaultSpacing, 0.0f, 0.0f);
			m_points.PushBack(SCameraSplinePoint(newPosition,
				Vec3(-1.0f, 0.0f, 0.0f), Vec3(1.0f, 0.0f, 0.0f)));
		}
	}
	else if (m_bEndpointSnapshotValid && pointCount > m_previousPointCount)
	{
		// The Inspector appends array entries, but B is a permanent endpoint. Insert new controls immediately before B and keep the rail extent unchanged.
		const uint32 insertedPointCount = pointCount - m_previousPointCount;
		const uint32 insertionStart = max(1u, m_previousPointCount - 1);
		const Vec3 insertionOrigin = m_points.At(insertionStart - 1).position;
		const Vec3 insertionEnd = m_preservedEndpointB.position;
		const Vec3 direction = (insertionEnd - insertionOrigin).GetNormalizedSafe(Vec3(1.0f, 0.0f, 0.0f));
		for (uint32 insertedIndex = 0; insertedIndex < insertedPointCount; ++insertedIndex)
		{
			const float fraction = float(insertedIndex + 1) / float(insertedPointCount + 1);
			m_points.At(insertionStart + insertedIndex) = SCameraSplinePoint(insertionOrigin + (insertionEnd - insertionOrigin) * fraction,
				-direction, direction, ECameraSplineTangentMode::Automatic);
		}
		m_points.At(pointCount - 1) = m_preservedEndpointB;
	}
	else if (m_bEndpointSnapshotValid && pointCount < m_previousPointCount)
	{
		// Removing from the array removes the final entry; restore B so the operation removes only the last intermediate point.
		m_points.At(0) = m_preservedEndpointA;
		m_points.At(pointCount - 1) = m_preservedEndpointB;
	}

	m_previousPointCount = m_points.Size();
	m_preservedEndpointA = m_points.At(0);
	m_preservedEndpointB = m_points.At(m_points.Size() - 1);
	m_bEndpointSnapshotValid = true;
}

void CCameraSplineComponent::SyncRuntimePointsFromEditorLayout()
{
	m_points = Schematyc::CArray<SCameraSplinePoint>();
	m_points.PushBack(m_editorPointA);
	for (uint32 extraIndex = 0; extraIndex < m_editorExtraPoints.Size(); ++extraIndex)
		m_points.PushBack(m_editorExtraPoints.At(extraIndex));
	m_points.PushBack(m_editorPointB);
	m_editorPointLayoutVersion = 1;
}

void CCameraSplineComponent::SyncEditorLayoutFromRuntimePoints()
{
	if (m_points.Size() < 2)
		return;
	m_editorPointA = m_points.At(0);
	m_editorExtraPoints = Schematyc::CArray<SCameraSplinePoint>();
	for (uint32 pointIndex = 1; pointIndex + 1 < m_points.Size(); ++pointIndex)
		m_editorExtraPoints.PushBack(m_points.At(pointIndex));
	m_editorPointB = m_points.At(m_points.Size() - 1);
	m_editorPointLayoutVersion = 1;
}

IEntityComponentPreviewer* CCameraSplineComponent::GetPreviewer()
{
	static CCameraSplinePreviewer previewer;
	return &previewer;
}

void CCameraSplineComponent::SerializeProperties(Serialization::IArchive& archive)
{
	if (!archive.isEdit())
		return;
	// Unlike previewer properties, IEntityPropertyGroup is serialized into the component's real Inspector frame in Sandbox 5.5.2.
	CCameraSplineResetAction resetAction(this);
	archive(Serialization::SStruct::forEdit(static_cast<Serialization::IActionButton&>(resetAction)),
		"resetCameraTuning", "^Reset Settings");
}

void CCameraSplineComponent::ResetRuntimeState()
{
	if (g_pActiveCameraSpline == this)
		g_pActiveCameraSpline = nullptr;
	m_followDistance = 0.0f;
	m_followDistanceVelocity = 0.0f;
	m_projectedPlayerDistance = 0.0f;
	m_splineProgress01 = 0.0f;
	m_blendWeight = 0.0f;
	m_endpointSafetyBlend = 0.0f;
	m_entryBlendSourcePosition = ZERO;
	m_entryBlendSourceRotation = IDENTITY;
	m_travelDirection = 1.0f;
	m_bFollowing = false;
	m_bBlendOutPending = false;
	m_bInsideTriggerA = false;
	m_bInsideTriggerB = false;
	m_bTriggerAActivatedOnce = false;
	m_bTriggerBActivatedOnce = false;
	m_bLookInitialized = false;
	m_bRailFilterInitialized = false;
	m_bEntryBlendCommitted = false;
	m_bEntryBlendSourceValid = false;
	m_bPredictionVelocityInitialized = false;
	m_bTargetHistoryInitialized = false;
	m_bReachedEndSignalSent = false;
}

uint32 CCameraSplineComponent::GetSegmentCount() const
{
	const uint32 pointCount = m_points.Size();
	if (pointCount < 2)
		return 0;
	return m_bClosedLoop ? pointCount : pointCount - 1;
}

Vec3 CCameraSplineComponent::GetAutomaticHandle(uint32 pointIndex) const
{
	const uint32 pointCount = m_points.Size();
	if (pointCount < 2 || pointIndex >= pointCount)
		return ZERO;

	if (!m_bClosedLoop && pointIndex == 0)
		return (m_points.At(1).position - m_points.At(0).position) / 3.0f;
	if (!m_bClosedLoop && pointIndex == pointCount - 1)
		return (m_points.At(pointCount - 1).position - m_points.At(pointCount - 2).position) / 3.0f;

	const uint32 previous = pointIndex == 0 ? pointCount - 1 : pointIndex - 1;
	const uint32 next = (pointIndex + 1) % pointCount;
	return (m_points.At(next).position - m_points.At(previous).position) / 6.0f;
}

Vec3 CCameraSplineComponent::GetOutgoingHandle(uint32 pointIndex) const
{
	const SCameraSplinePoint& point = m_points.At(pointIndex);
	return point.tangentMode == ECameraSplineTangentMode::Automatic
		? GetAutomaticHandle(pointIndex) : point.outgoingTangent;
}

Vec3 CCameraSplineComponent::GetIncomingHandle(uint32 pointIndex) const
{
	const SCameraSplinePoint& point = m_points.At(pointIndex);
	if (point.tangentMode == ECameraSplineTangentMode::Automatic)
		return -GetAutomaticHandle(pointIndex);
	if (point.tangentMode == ECameraSplineTangentMode::Aligned)
	{
		const Vec3 outgoing = point.outgoingTangent;
		return outgoing.IsZero(0.0001f) ? point.incomingTangent
			: -outgoing.GetNormalized() * point.incomingTangent.GetLength();
	}
	return point.incomingTangent;
}

Vec3 CCameraSplineComponent::EvaluateSegmentLocal(uint32 segment, float t, Vec3* pTangent) const
{
	const uint32 pointCount = m_points.Size();
	if (pointCount == 0)
		return ZERO;
	const uint32 startIndex = min(segment, pointCount - 1);
	const uint32 endIndex = (startIndex + 1) % pointCount;
	const Vec3 p0 = m_points.At(startIndex).position;
	const Vec3 p1 = p0 + GetOutgoingHandle(startIndex);
	const Vec3 p3 = m_points.At(endIndex).position;
	const Vec3 p2 = p3 + GetIncomingHandle(endIndex);
	const float u = 1.0f - CLAMP(t, 0.0f, 1.0f);
	const float tt = t * t;
	const float uu = u * u;
	if (pTangent)
	{
		*pTangent = 3.0f * uu * (p1 - p0) + 6.0f * u * t * (p2 - p1) + 3.0f * tt * (p3 - p2);
	}
	return uu * u * p0 + 3.0f * uu * t * p1 + 3.0f * u * tt * p2 + tt * t * p3;
}

void CCameraSplineComponent::RebuildSplineCache()
{
	m_samples.clear();
	m_totalLength = 0.0f;
	m_bCacheDirty = false;
	const uint32 segmentCount = GetSegmentCount();
	if (!m_pEntity || segmentCount == 0)
		return;

	const uint32 sampleCount = CLAMP(m_samplesPerSegment, 4u, 128u);
	const Matrix34 worldTM = m_pEntity->GetWorldTM();
	Vec3 previous = worldTM.TransformPoint(EvaluateSegmentLocal(0, 0.0f));
	m_samples.push_back({ 0.0f, 0u, 0.0f, previous });
	for (uint32 segment = 0; segment < segmentCount; ++segment)
	{
		for (uint32 sample = 1; sample <= sampleCount; ++sample)
		{
			const float t = (float)sample / (float)sampleCount;
			const Vec3 position = worldTM.TransformPoint(EvaluateSegmentLocal(segment, t));
			m_totalLength += (position - previous).GetLength();
			m_samples.push_back({ m_totalLength, segment, t, position });
			previous = position;
		}
	}
	m_followDistance = CLAMP(m_followDistance, 0.0f, m_totalLength);
}

Vec3 CCameraSplineComponent::EvaluateDistanceWorld(float distance, Vec3* pTangent) const
{
	if (m_samples.empty() || !m_pEntity)
		return m_pEntity ? m_pEntity->GetWorldPos() : ZERO;
	const float safeDistance = CLAMP(distance, 0.0f, m_totalLength);
	size_t high = 1;
	while (high < m_samples.size() && m_samples[high].distance < safeDistance)
		++high;
	if (high >= m_samples.size())
		high = m_samples.size() - 1;
	const SSplineSample& lower = m_samples[high - 1];
	const SSplineSample& upper = m_samples[high];
	const float sampleSpan = upper.distance - lower.distance;
	const float sampleAlpha = sampleSpan > 0.000001f
		? CLAMP((safeDistance - lower.distance) / sampleSpan, 0.0f, 1.0f) : 0.0f;
	const uint32 segment = upper.segment;
	const float segmentT = lower.segment == upper.segment
		? lower.segmentT + (upper.segmentT - lower.segmentT) * sampleAlpha : upper.segmentT * sampleAlpha;
	Vec3 localTangent;
	const Vec3 localPosition = EvaluateSegmentLocal(segment, segmentT, &localTangent);
	if (pTangent)
		*pTangent = m_pEntity->GetWorldTM().TransformVector(localTangent).GetNormalizedSafe(Vec3(0.0f, 1.0f, 0.0f));
	return m_pEntity->GetWorldTM().TransformPoint(localPosition);
}

float CCameraSplineComponent::ProjectWorldPointToDistance(const Vec3& worldPosition, float referenceDistance, float searchRadius) const
{
	if (m_samples.size() < 2)
		return 0.0f;
	float bestDistanceSquared = FLT_MAX;
	float bestSplineDistance = CLAMP(referenceDistance, 0.0f, m_totalLength);
	for (size_t i = 1; i < m_samples.size(); ++i)
	{
		const Vec3 a = m_samples[i - 1].worldPosition;
		const Vec3 b = m_samples[i].worldPosition;
		const Vec3 segment = b - a;
		const float lengthSquared = segment.GetLengthSquared();
		const float t = lengthSquared > 0.000001f
			? CLAMP((worldPosition - a).dot(segment) / lengthSquared, 0.0f, 1.0f) : 0.0f;
		const float candidateSplineDistance = m_samples[i - 1].distance
			+ (m_samples[i].distance - m_samples[i - 1].distance) * t;
		float continuityDistance = fabsf(candidateSplineDistance - referenceDistance);
		if (m_bClosedLoop && m_totalLength > 0.001f)
			continuityDistance = min(continuityDistance, m_totalLength - continuityDistance);
		if (continuityDistance > max(0.1f, searchRadius))
			continue;
		const Vec3 closest = a + segment * t;
		const float distanceSquared = (worldPosition - closest).GetLengthSquared();
		if (distanceSquared < bestDistanceSquared)
		{
			bestDistanceSquared = distanceSquared;
			bestSplineDistance = candidateSplineDistance;
		}
	}
	return bestSplineDistance;
}

IEntity* CCameraSplineComponent::ResolveTargetEntity() const
{
	if (!gEnv || !gEnv->pEntitySystem)
		return nullptr;
	if (!m_targetEntityName.empty())
	{
		if (IEntity* pNamedTarget = gEnv->pEntitySystem->FindEntityByName(m_targetEntityName.c_str()))
			return pNamedTarget;
	}
	if (gEnv->pGameFramework)
	{
		const EntityId clientActorId = gEnv->pGameFramework->GetClientActorId();
		if (clientActorId != INVALID_ENTITYID)
		{
			if (IEntity* pClientActor = gEnv->pEntitySystem->GetEntity(clientActorId))
				return pClientActor;
		}
	}
	if (IEntity* pLocalPlayer = gEnv->pEntitySystem->GetEntity(LOCAL_PLAYER_ENTITY_ID))
		return pLocalPlayer;
	return gEnv->pEntitySystem->FindEntityByName("Player");
}

Vec3 CCameraSplineComponent::ResolveTargetVelocity(IEntity& targetEntity, float frameTime)
{
	Vec3 velocity = ZERO;
	if (IPhysicalEntity* pPhysics = targetEntity.GetPhysics())
	{
		pe_status_dynamics dynamics;
		if (pPhysics->GetStatus(&dynamics))
			velocity = dynamics.v;
	}
	const Vec3 currentPosition = targetEntity.GetWorldPos();
	if (velocity.IsZero(0.0001f) && m_bTargetHistoryInitialized && frameTime > 0.0001f)
		velocity = (currentPosition - m_lastTargetPosition) / frameTime;
	m_lastTargetPosition = currentPosition;
	m_bTargetHistoryInitialized = true;
	return velocity;
}

Vec3 CCameraSplineComponent::GetTriggerCenterLocal(const SCameraSplineTrigger& trigger, bool startTrigger) const
{
	if (trigger.detachedFromEndpoint)
		return trigger.detachedPosition;
	if (m_points.Size() == 0)
		return Vec3(trigger.endpointOffset.x, trigger.endpointOffset.y,
			max(0.05f, fabsf(trigger.size.z)) * 0.5f + trigger.endpointOffset.z);
	const uint32 pointIndex = startTrigger ? 0u : m_points.Size() - 1;
	Vec3 center = m_points.At(pointIndex).position + trigger.endpointOffset;
	// Endpoint camera points may be high above the ground, so trigger boxes follow their horizontal location while resting on the spline root plane.
	center.z = max(0.05f, fabsf(trigger.size.z)) * 0.5f + trigger.endpointOffset.z;
	return center;
}

Matrix34 CCameraSplineComponent::GetTriggerWorldTM(const SCameraSplineTrigger& trigger, bool startTrigger) const
{
	const Ang3 rotationRadians(DEG2RAD(trigger.rotationDegrees.x), DEG2RAD(trigger.rotationDegrees.y), DEG2RAD(trigger.rotationDegrees.z));
	const Quat localRotation = Quat::CreateRotationXYZ(rotationRadians);
	return m_pEntity->GetWorldTM() * Matrix34::Create(Vec3(1.0f), localRotation, GetTriggerCenterLocal(trigger, startTrigger));
}

Vec3 CCameraSplineComponent::GetEditorPointPosition(uint32 pointIndex) const
{
	return pointIndex < m_points.Size() ? m_points.At(pointIndex).position : ZERO;
}

void CCameraSplineComponent::SetEditorPointPosition(uint32 pointIndex, const Vec3& localPosition)
{
	if (pointIndex >= m_points.Size())
		return;
	m_points.At(pointIndex).position = localPosition;
	if (pointIndex == 0)
		m_preservedEndpointA = m_points.At(pointIndex);
	if (pointIndex == m_points.Size() - 1)
		m_preservedEndpointB = m_points.At(pointIndex);
	m_bEndpointSnapshotValid = true;
	m_bCacheDirty = true;
	SyncEditorLayoutFromRuntimePoints();
}

Vec3 CCameraSplineComponent::GetEditorPointIncomingTangent(uint32 pointIndex) const
{
	return pointIndex < m_points.Size() ? GetIncomingHandle(pointIndex) : ZERO;
}

Vec3 CCameraSplineComponent::GetEditorPointOutgoingTangent(uint32 pointIndex) const
{
	return pointIndex < m_points.Size() ? GetOutgoingHandle(pointIndex) : ZERO;
}

uint8 CCameraSplineComponent::GetEditorPointTangentMode(uint32 pointIndex) const
{
	return pointIndex < m_points.Size() ? uint8(m_points.At(pointIndex).tangentMode) : uint8(ECameraSplineTangentMode::Automatic);
}

void CCameraSplineComponent::SetEditorPointTangents(uint32 pointIndex, const Vec3& incoming, const Vec3& outgoing, uint8 tangentMode)
{
	if (pointIndex >= m_points.Size())
		return;
	SCameraSplinePoint& point = m_points.At(pointIndex);
	point.incomingTangent = incoming;
	point.outgoingTangent = outgoing;
	point.tangentMode = ECameraSplineTangentMode(min(uint8(ECameraSplineTangentMode::Free), tangentMode));
	m_bCacheDirty = true;
	SyncEditorLayoutFromRuntimePoints();
}

Matrix34 CCameraSplineComponent::GetEditorTriggerWorldTM(bool startTrigger) const
{
	return GetTriggerWorldTM(startTrigger ? m_triggerA : m_triggerB, startTrigger);
}

Vec3 CCameraSplineComponent::GetEditorTriggerSize(bool startTrigger) const
{
	return startTrigger ? m_triggerA.size : m_triggerB.size;
}

Vec3 CCameraSplineComponent::GetEditorTriggerRotation(bool startTrigger) const
{
	return startTrigger ? m_triggerA.rotationDegrees : m_triggerB.rotationDegrees;
}

void CCameraSplineComponent::SetEditorTriggerWorldPosition(bool startTrigger, const Vec3& worldPosition)
{
	SCameraSplineTrigger& trigger = startTrigger ? m_triggerA : m_triggerB;
	const Vec3 localPosition = m_pEntity->GetWorldTM().GetInverted().TransformPoint(worldPosition);
	if (trigger.detachedFromEndpoint)
	{
		trigger.detachedPosition = localPosition;
	}
	else
	{
		const uint32 endpointIndex = startTrigger ? 0u : m_points.Size() - 1;
		trigger.endpointOffset.x = localPosition.x - m_points.At(endpointIndex).position.x;
		trigger.endpointOffset.y = localPosition.y - m_points.At(endpointIndex).position.y;
		trigger.endpointOffset.z = localPosition.z - max(0.05f, fabsf(trigger.size.z)) * 0.5f;
	}
}

void CCameraSplineComponent::SetEditorTriggerRotation(bool startTrigger, const Vec3& rotationDegrees)
{
	(startTrigger ? m_triggerA : m_triggerB).rotationDegrees = rotationDegrees;
}

void CCameraSplineComponent::SetEditorTriggerSize(bool startTrigger, const Vec3& size)
{
	SCameraSplineTrigger& trigger = startTrigger ? m_triggerA : m_triggerB;
	trigger.size = Vec3(max(0.1f, fabsf(size.x)), max(0.1f, fabsf(size.y)), max(0.1f, fabsf(size.z)));
}

void CCameraSplineComponent::NotifyEditorPropertyChanged()
{
	SEntityEvent event(ENTITY_EVENT_COMPONENT_PROPERTY_CHANGED);
	m_pEntity->SendEvent(event);
}

void CCameraSplineComponent::ResetEditorCameraTuning()
{
	// Reset motion and composition without destroying authored curve points, endpoint triggers, or the component's enabled state.
	m_bFollowPlayerProgress = true;
	m_movementSpeed = 3.0f;
	m_railTrailingDistance = 4.0f;
	m_cameraEndpointPadding = 2.0f;
	m_positionFollowDeadZone = 2.0f;
	m_offRailFollowFalloff = 6.0f;
	m_railPositionSmoothness = 0.88f;
	m_railRotationSmoothness = 0.90f;
	m_railPredictionTime = 3.0f;
	m_railPredictionStrength = 0.7f;
	m_maximumPredictionDistance = 3.0f;
	m_railBlendSmoothness = 0.78f;
	m_blendInTime = 3.0f;
	m_blendOutTime = 3.0f;
	m_positionBlend = 1.0f;
	m_rotationBlend = 1.0f;
	m_targetOffset = Vec3(0.0f, 0.0f, 1.65f);
	m_targetEntityName = Schematyc::CSharedString();
	m_bBidirectional = true;
	m_bDeactivateAtSplineEnd = false;
	m_samplesPerSegment = 24;
	m_followDistanceVelocity = 0.0f;
	m_projectedPlayerDistance = m_travelDirection > 0.0f ? 0.0f : m_totalLength;
	m_bLookInitialized = false;
	m_bRailFilterInitialized = false;
	m_bPredictionVelocityInitialized = false;
	m_bTargetHistoryInitialized = false;
	m_bCacheDirty = true;
	NotifyEditorPropertyChanged();
}

bool CCameraSplineComponent::IsInsideTrigger(const IEntity& targetEntity, const SCameraSplineTrigger& trigger, bool startTrigger) const
{
	if (!m_pEntity)
		return false;
	const Vec3 halfSize(max(0.05f, fabsf(trigger.size.x)) * 0.5f,
		max(0.05f, fabsf(trigger.size.y)) * 0.5f, max(0.05f, fabsf(trigger.size.z)) * 0.5f);
	const AABB triggerBounds(-halfSize, halfSize);

	// Code Modification - Camera Spline Body Trigger: Entity render bounds can include attached projector lights,
	// particles, weapons, and other distant visual proxies. Physics bounds keep activation tied to the actual body,
	// so gameplay actions such as enabling the flashlight cannot enter a trigger remotely.
	AABB targetWorldBounds;
	pe_status_pos physicsPosition;
	IPhysicalEntity* const pTargetPhysics = targetEntity.GetPhysics();
	if (pTargetPhysics != nullptr && pTargetPhysics->GetStatus(&physicsPosition) != 0)
	{
		targetWorldBounds = AABB(
			physicsPosition.pos + physicsPosition.BBox[0],
			physicsPosition.pos + physicsPosition.BBox[1]);
	}

	if (targetWorldBounds.IsReset() || targetWorldBounds.IsEmpty())
	{
		// Non-physical targets use a conservative human body volume without inheriting visual component bounds.
		const Vec3 feetPosition = targetEntity.GetWorldPos();
		targetWorldBounds = AABB(feetPosition + Vec3(-0.35f, -0.35f, 0.0f),
			feetPosition + Vec3(0.35f, 0.35f, 1.8f));
	}
	// End of Code Modification - Camera Spline Body Trigger

	// Transform the complete player bounds into trigger space so standing overlap works even when the entity origin sits below the floor.
	const AABB targetTriggerLocalBounds = AABB::CreateTransformedAABB(
		GetTriggerWorldTM(trigger, startTrigger).GetInverted(), targetWorldBounds);
	return triggerBounds.IsIntersectBox(targetTriggerLocalBounds);
}

void CCameraSplineComponent::CaptureDetachedTriggerPositions()
{
	// Capture the attached centers directly because GetTriggerCenterLocal already switches to the detached value after the checkbox changes.
	if (m_points.Size() > 0)
	{
		if (m_triggerA.detachedFromEndpoint && !m_bPreviousTriggerADetached)
		{
			m_triggerA.detachedPosition = m_points.At(0).position + m_triggerA.endpointOffset;
			m_triggerA.detachedPosition.z = max(0.05f, fabsf(m_triggerA.size.z)) * 0.5f + m_triggerA.endpointOffset.z;
		}
		if (m_triggerB.detachedFromEndpoint && !m_bPreviousTriggerBDetached)
		{
			m_triggerB.detachedPosition = m_points.At(m_points.Size() - 1).position + m_triggerB.endpointOffset;
			m_triggerB.detachedPosition.z = max(0.05f, fabsf(m_triggerB.size.z)) * 0.5f + m_triggerB.endpointOffset.z;
		}
	}
	m_bPreviousTriggerADetached = m_triggerA.detachedFromEndpoint;
	m_bPreviousTriggerBDetached = m_triggerB.detachedFromEndpoint;
}

void CCameraSplineComponent::UpdateTriggerState(IEntity& targetEntity)
{
	const bool insideA = IsInsideTrigger(targetEntity, m_triggerA, true);
	const bool insideB = IsInsideTrigger(targetEntity, m_triggerB, false);
	const bool enteredA = insideA && !m_bInsideTriggerA;
	const bool enteredB = insideB && !m_bInsideTriggerB;
	m_bInsideTriggerA = insideA;
	m_bInsideTriggerB = insideB;

	if (enteredA)
	{
		m_bTriggerAActivatedOnce = true;
		EmitSignal(SCameraSplineTriggerASignal());
		if (!m_bFollowing)
			ActivateFromStart();
		else if (m_travelDirection < 0.0f)
			Deactivate();
	}
	else if (enteredB)
	{
		m_bTriggerBActivatedOnce = true;
		EmitSignal(SCameraSplineTriggerBSignal());
		if (m_bFollowing && m_travelDirection > 0.0f)
			Deactivate();
		else if (!m_bFollowing && m_bBidirectional)
			ActivateFromEnd();
	}
}

void CCameraSplineComponent::ActivateFromStart()
{
	if (!m_bEnabled || m_totalLength <= 0.001f)
		return;
	if (g_pActiveCameraSpline && g_pActiveCameraSpline != this)
	{
		CCameraSplineComponent* pPrevious = g_pActiveCameraSpline;
		pPrevious->m_bFollowing = false;
		pPrevious->m_blendWeight = 0.0f;
		pPrevious->m_bBlendOutPending = false;
		pPrevious->EmitSignal(SCameraSplineDeactivatedSignal());
	}
	g_pActiveCameraSpline = this;
	m_bFollowing = true;
	m_bBlendOutPending = false;
	m_travelDirection = 1.0f;
	m_followDistance = 0.0f;
	m_followDistanceVelocity = 0.0f;
	m_projectedPlayerDistance = 0.0f;
	m_splineProgress01 = 0.0f;
	m_endpointSafetyBlend = 0.0f;
	m_bReachedEndSignalSent = false;
	m_bLookInitialized = false;
	m_bRailFilterInitialized = false;
	m_bEntryBlendCommitted = false;
	m_bEntryBlendSourceValid = false;
	m_bPredictionVelocityInitialized = false;
	EmitSignal(SCameraSplineActivatedSignal());
	m_pEntity->UpdateComponentEventMask(this);
}

void CCameraSplineComponent::ActivateFromEnd()
{
	if (!m_bEnabled || m_totalLength <= 0.001f)
		return;
	ActivateFromStart();
	if (m_bFollowing)
	{
		m_travelDirection = -1.0f;
		m_followDistance = m_totalLength;
		m_followDistanceVelocity = 0.0f;
		m_projectedPlayerDistance = m_totalLength;
		m_splineProgress01 = 1.0f;
	}
}

void CCameraSplineComponent::Deactivate()
{
	if (!m_bFollowing && m_blendWeight <= 0.0f)
		return;
	m_bFollowing = false;
	m_bBlendOutPending = true;
	m_pEntity->UpdateComponentEventMask(this);
}

void CCameraSplineComponent::CompleteBlendOut()
{
	if (g_pActiveCameraSpline == this)
		g_pActiveCameraSpline = nullptr;
	if (m_bBlendOutPending)
		EmitSignal(SCameraSplineDeactivatedSignal());
	m_bBlendOutPending = false;
	m_bLookInitialized = false;
	m_bRailFilterInitialized = false;
	m_bEntryBlendCommitted = false;
	m_bEntryBlendSourceValid = false;
	m_pEntity->UpdateComponentEventMask(this);
}

void CCameraSplineComponent::UpdateFollower(float frameTime, const Vec3& targetPosition)
{
	if (m_totalLength <= 0.001f)
		return;
	if (m_bFollowPlayerProgress)
	{
		float targetProgress = m_splineProgress01;
		float offRailDistance = 0.0f;
		bool bProximityRetreat = false;
		if (!m_bClosedLoop)
		{
			// The reference deliberately maps player motion onto the stable horizontal Trigger A-to-Trigger B axis instead of searching for the nearest curve point.
			Vec3 pointA = GetTriggerWorldTM(m_triggerA, true).GetTranslation();
			Vec3 pointB = GetTriggerWorldTM(m_triggerB, false).GetTranslation();
			Vec3 playerPosition = targetPosition;
			pointA.z = 0.0f;
			pointB.z = 0.0f;
			playerPosition.z = 0.0f;
			const Vec3 axis = pointB - pointA;
			const float axisLengthSquared = axis.GetLengthSquared();
			if (axisLengthSquared > 0.001f)
			{
				const float playerProgress = CLAMP((playerPosition - pointA).Dot(axis) / axisLengthSquared, 0.0f, 1.0f);
				const Vec3 closestAxisPosition = pointA + axis * playerProgress;
				offRailDistance = (playerPosition - closestAxisPosition).GetLength();
				m_projectedPlayerDistance = playerProgress * m_totalLength;
				// Code Modification - Camera Spline Trailing Follow: Position follows the real player with a rail-space gap; prediction remains exclusive to framing.
				const float trailingProgress = max(0.0f, m_railTrailingDistance) / max(0.001f, m_totalLength);
				targetProgress = playerProgress - m_travelDirection * trailingProgress;
				// End of Code Modification - Camera Spline Trailing Follow
			}
		}

		if (!m_bClosedLoop)
		{
			// Code Modification - Camera Spline Independent Rail Limits: Camera travel uses an inset range and a positional dead zone independent from player Trigger A/B.
			const float endpointPadding = min(max(0.0f, m_cameraEndpointPadding), m_totalLength * 0.45f);
			const float minimumCameraDistance = endpointPadding;
			const float maximumCameraDistance = max(minimumCameraDistance, m_totalLength - endpointPadding);
			float targetCameraDistance = CLAMP(targetProgress * m_totalLength, minimumCameraDistance, maximumCameraDistance);
			// Code Modification - Camera Spline Proximity Retreat: A nearby player overrides the preferred padding/dead zone so the camera can retreat toward a small physical endpoint margin.
			Vec3 horizontalCameraSeparation = m_followPointWorldPosition - targetPosition;
			horizontalCameraSeparation.z = 0.0f;
			const float proximityRetreatDistance = max(1.25f, m_railTrailingDistance);
			bProximityRetreat = m_bRailFilterInitialized
				&& horizontalCameraSeparation.GetLengthSquared() < proximityRetreatDistance * proximityRetreatDistance;
			if (bProximityRetreat)
			{
				const float railSeparation = m_followDistance - m_projectedPlayerDistance;
				const float retreatSide = fabsf(railSeparation) > 0.1f
					? (railSeparation > 0.0f ? 1.0f : -1.0f) : -m_travelDirection;
				const float physicalEndpointMargin = min(0.35f, m_totalLength * 0.1f);
				targetCameraDistance = CLAMP(
					m_projectedPlayerDistance + retreatSide * max(1.25f, m_railTrailingDistance),
					physicalEndpointMargin, max(physicalEndpointMargin, m_totalLength - physicalEndpointMargin));
			}
			else
			{
				// Code Modification - Camera Spline Off-Rail Subtle Follow: Lateral distance expands the positional dead zone without reducing look rotation.
				const float deadZone = max(0.0f, m_positionFollowDeadZone) + offRailDistance * 0.25f;
				// End of Code Modification - Camera Spline Off-Rail Subtle Follow
				const float cameraDistanceDelta = targetCameraDistance - m_followDistance;
				if (fabsf(cameraDistanceDelta) <= deadZone)
					targetCameraDistance = m_followDistance;
				else
					targetCameraDistance -= (cameraDistanceDelta > 0.0f ? deadZone : -deadZone);
				targetCameraDistance = CLAMP(targetCameraDistance, minimumCameraDistance, maximumCameraDistance);
			}
			// End of Code Modification - Camera Spline Proximity Retreat
			targetProgress = targetCameraDistance / max(0.001f, m_totalLength);
			// End of Code Modification - Camera Spline Independent Rail Limits
		}
		else
		{
			// A closed curve has no unique A-to-B axis. Keep the requested loop extension isolated from the reference's open-spline path.
			const float projectedDistance = ProjectWorldPointToDistance(targetPosition,
				m_projectedPlayerDistance, m_totalLength);
			m_projectedPlayerDistance = projectedDistance;
			// Code Modification - Camera Spline Trailing Follow: Closed rails wrap the same authored gap instead of placing camera and player at one sample.
			targetProgress = (projectedDistance - m_travelDirection * max(0.0f, m_railTrailingDistance)) / m_totalLength;
			// End of Code Modification - Camera Spline Trailing Follow
			float progressDelta = targetProgress - m_splineProgress01;
			if (fabsf(progressDelta) > 0.5f)
				progressDelta += progressDelta > 0.0f ? -1.0f : 1.0f;
			targetProgress = m_splineProgress01 + progressDelta;
		}

		if (m_bClosedLoop)
		{
			// Closed loops retain scalar exponential filtering because their wrapped progress has no single finite spring interval.
			const float progressLambda = SmoothnessToLambda(m_railPositionSmoothness, 24.0f, 1.15f);
			const float progressAlpha = 1.0f - expf(-progressLambda * max(0.0f, frameTime));
			m_splineProgress01 += (targetProgress - m_splineProgress01) * progressAlpha;
			while (m_splineProgress01 < 0.0f) m_splineProgress01 += 1.0f;
			while (m_splineProgress01 > 1.0f) m_splineProgress01 -= 1.0f;
			m_followDistance = m_splineProgress01 * m_totalLength;
			m_followDistanceVelocity = 0.0f;
		}
		else
		{
			// Code Modification - Camera Spline Follow Acceleration: A critically damped rail spring starts from zero velocity, accelerates into pursuit, and decelerates without overshoot.
			const float dt = CLAMP(frameTime, 0.0f, 0.05f);
			const float targetDistance = CLAMP(targetProgress * m_totalLength, 0.0f, m_totalLength);
			const float normalizedSmoothness = CLAMP(m_railPositionSmoothness, 0.0f, 1.0f);
			const float smoothTime = 0.12f + normalizedSmoothness * normalizedSmoothness * 0.85f;
			float angularFrequency = 2.0f / max(0.05f, smoothTime);
			// Code Modification - Camera Spline Off-Rail Subtle Follow: Reduce spring acceleration and speed continuously as the player moves perpendicular to the rail.
			const float falloffDistance = max(0.1f, m_offRailFollowFalloff);
			const float normalizedOffRailDistance = offRailDistance / falloffDistance;
			const float offRailResponse = bProximityRetreat
				? 1.0f : max(0.15f, 1.0f / (1.0f + normalizedOffRailDistance * normalizedOffRailDistance));
			angularFrequency *= sqrtf(offRailResponse);
			if (bProximityRetreat)
				angularFrequency *= 1.35f;
			// End of Code Modification - Camera Spline Off-Rail Subtle Follow
			const float distanceError = targetDistance - m_followDistance;
			if (distanceError * m_travelDirection < 0.0f)
				angularFrequency *= 1.35f;
			const float maximumAcceleration = 64.0f * offRailResponse;
			const float springAcceleration = CLAMP(
				distanceError * angularFrequency * angularFrequency - 2.0f * angularFrequency * m_followDistanceVelocity,
				-maximumAcceleration, maximumAcceleration);
			m_followDistanceVelocity += springAcceleration * dt;
			const float maximumFollowSpeed = max(1.5f, max(6.0f, max(0.0f, m_movementSpeed) * 6.0f) * offRailResponse);
			m_followDistanceVelocity = CLAMP(m_followDistanceVelocity, -maximumFollowSpeed, maximumFollowSpeed);
			float nextDistance = m_followDistance + m_followDistanceVelocity * dt;
			if (fabsf(distanceError) > 0.0001f && distanceError * (targetDistance - nextDistance) <= 0.0f)
			{
				nextDistance = targetDistance;
				m_followDistanceVelocity = 0.0f;
			}
			m_followDistance = CLAMP(nextDistance, 0.0f, m_totalLength);
			if ((m_followDistance <= 0.0f && m_followDistanceVelocity < 0.0f)
				|| (m_followDistance >= m_totalLength && m_followDistanceVelocity > 0.0f))
				m_followDistanceVelocity = 0.0f;
			m_splineProgress01 = m_followDistance / m_totalLength;
			// End of Code Modification - Camera Spline Follow Acceleration
		}
	}
	else
	{
		m_followDistanceVelocity = m_travelDirection * max(0.0f, m_movementSpeed);
		m_followDistance += m_followDistanceVelocity * frameTime;
		if (m_bClosedLoop)
		{
			while (m_followDistance < 0.0f) m_followDistance += m_totalLength;
			while (m_followDistance > m_totalLength) m_followDistance -= m_totalLength;
		}
		else
			m_followDistance = CLAMP(m_followDistance, 0.0f, m_totalLength);
		m_splineProgress01 = m_followDistance / m_totalLength;
	}

	const float endTestDistance = m_bFollowPlayerProgress ? m_projectedPlayerDistance : m_followDistance;
	const bool reachedTravelEnd = !m_bClosedLoop
		&& ((m_travelDirection > 0.0f && endTestDistance >= m_totalLength - 0.001f)
			|| (m_travelDirection < 0.0f && endTestDistance <= 0.001f));
	if (reachedTravelEnd && !m_bReachedEndSignalSent)
	{
		m_followDistanceVelocity = 0.0f;
		m_bReachedEndSignalSent = true;
		EmitSignal(SCameraSplineReachedEndSignal());
		if (m_bDeactivateAtSplineEnd)
			Deactivate();
	}

}

void CCameraSplineComponent::UpdateRailPose(float frameTime, IEntity& targetEntity)
{
	Vec3 velocity = ResolveTargetVelocity(targetEntity, frameTime);
	// Vertical velocity must not make the camera surge along the rail when the player jumps.
	velocity.z = 0.0f;
	if (!m_bPredictionVelocityInitialized)
	{
		m_smoothedPredictionVelocity = velocity;
		m_bPredictionVelocityInitialized = true;
	}
	else
	{
		// The HTML feeds an already-smoothed player velocity into prediction. Apply the equivalent filter for generic CRYENGINE targets.
		const float velocityAlpha = 1.0f - expf(-12.0f * max(0.0f, frameTime));
		m_smoothedPredictionVelocity += (velocity - m_smoothedPredictionVelocity) * velocityAlpha;
	}
	const Vec3 targetPosition = targetEntity.GetWorldPos();
	// Code Modification - Camera Spline Prediction Defaults: Keep the runtime range wide enough to honor the authored three-second default.
	const float predictionSeconds = CLAMP(m_railPredictionTime, 0.0f, 3.0f);
	// End of Code Modification - Camera Spline Prediction Defaults
	const float predictionStrength = CLAMP(m_railPredictionStrength, 0.0f, 1.0f);
	// Code Modification - Camera Spline Framing Prediction: Retain velocity prediction but cap its horizontal reach so sprint speed cannot create a distant or inverted subject target.
	Vec3 predictionOffset = m_smoothedPredictionVelocity * predictionSeconds * predictionStrength;
	predictionOffset.z = 0.0f;
	const float maximumPredictionDistance = max(0.0f, m_maximumPredictionDistance);
	if (predictionOffset.GetLengthSquared() > maximumPredictionDistance * maximumPredictionDistance && maximumPredictionDistance > 0.0f)
		predictionOffset = predictionOffset.GetNormalized() * maximumPredictionDistance;
	else if (maximumPredictionDistance <= 0.0f)
		predictionOffset.zero();
	// End of Code Modification - Camera Spline Framing Prediction
	// Progress freezes during blend-out exactly like the reference, while the rail pose keeps filtering until the blend reaches zero.
	if (m_bFollowing)
		UpdateFollower(frameTime, targetPosition);

	const Vec3 desiredRailPosition = EvaluateDistanceWorld(m_followDistance, &m_followPointWorldTangent);

	const Vec3 currentLookTarget = targetPosition + targetEntity.GetWorldRotation() * m_targetOffset;
	// Code Modification - Camera Spline Proximity Framing: Fade look-ahead near the rail camera and return naturally to the character's authored head-height target.
	Vec3 horizontalRailSeparation = targetPosition - desiredRailPosition;
	horizontalRailSeparation.z = 0.0f;
	const float predictionFadeStart = 1.25f;
	const float predictionFadeEnd = max(predictionFadeStart + 0.01f, m_railTrailingDistance);
	const float proximityPredictionWeight = SmoothStep(CLAMP(
		(horizontalRailSeparation.GetLength() - predictionFadeStart) / (predictionFadeEnd - predictionFadeStart), 0.0f, 1.0f));
	Vec3 desiredLookTarget = currentLookTarget + predictionOffset * proximityPredictionWeight;
	// End of Code Modification - Camera Spline Proximity Framing
	// Code Modification - Camera Spline Predictive Crossing: Prediction may lead framing but may never move the look target behind the rail camera.
	const Vec3 cameraToCurrentTarget = currentLookTarget - desiredRailPosition;
	const Vec3 currentTargetDirection = cameraToCurrentTarget.GetNormalizedSafe(m_followPointWorldTangent * m_travelDirection);
	const float minimumPredictedDepth = min(1.25f, max(0.25f, cameraToCurrentTarget.GetLength() * 0.35f));
	const float predictedDepth = (desiredLookTarget - desiredRailPosition).Dot(currentTargetDirection);
	if (predictedDepth < minimumPredictedDepth)
		desiredLookTarget += currentTargetDirection * (minimumPredictedDepth - predictedDepth);
	// End of Code Modification - Camera Spline Predictive Crossing

	// Code Modification - Camera Spline Endpoint Safety Blend: Filter endpoint readiness so small distance changes cannot flicker between spline and normal cameras.
	Vec3 railSeparation = desiredRailPosition - targetPosition;
	railSeparation.z = 0.0f;
	const float minimumEntrySeparation = 0.75f;
	const float fullEntrySeparation = max(minimumEntrySeparation + 0.01f,
		min(max(minimumEntrySeparation, m_railTrailingDistance), max(minimumEntrySeparation, m_cameraEndpointPadding)));
	const float endpointSafetyTarget = SmoothStep(CLAMP(
		(railSeparation.GetLength() - minimumEntrySeparation) / (fullEntrySeparation - minimumEntrySeparation), 0.0f, 1.0f));
	const float endpointSafetyAlpha = 1.0f - expf(-5.0f * max(0.0f, frameTime));
	m_endpointSafetyBlend += (endpointSafetyTarget - m_endpointSafetyBlend) * endpointSafetyAlpha;
	// End of Code Modification - Camera Spline Endpoint Safety Blend
	if (!m_bRailFilterInitialized)
	{
		// Code Modification - Camera Spline Bounded Position: The rail state starts on the curve; the outer camera blend owns the transition from the normal rig.
		m_railPositionSmoothed = desiredRailPosition;
		// End of Code Modification - Camera Spline Bounded Position
		// Code Modification - Camera Spline Synchronized Entry Pose: Resolve the final look direction before blend starts so position and rotation share one timeline.
		m_smoothedLookTarget = desiredLookTarget;
		const Vec3 initialRailDirection = (m_smoothedLookTarget - m_railPositionSmoothed)
			.GetNormalizedSafe(m_followPointWorldTangent * m_travelDirection);
		m_smoothedRailRotation = Quat::CreateRotationVDir(initialRailDirection).GetNormalized();
		// End of Code Modification - Camera Spline Synchronized Entry Pose
		m_bRailFilterInitialized = true;
	}

	const float rotationLambda = SmoothnessToLambda(m_railRotationSmoothness, 28.0f, 1.0f);
	const float rotationAlpha = 1.0f - expf(-rotationLambda * max(0.0f, frameTime));
	// Code Modification - Camera Spline Bounded Position: Never smooth world position through chords or endpoint extensions; progress smoothing above preserves the exact spline constraint.
	m_railPositionSmoothed = desiredRailPosition;
	// End of Code Modification - Camera Spline Bounded Position
	m_smoothedLookTarget += (desiredLookTarget - m_smoothedLookTarget) * rotationAlpha;
	// At project sprint speeds, an unrestricted 90% filter can trail several meters and let the player leave the frame.
	// Limiting only the accumulated target lag preserves the reference response while keeping prediction visibly ahead of the player.
	const Vec3 remainingLookLag = desiredLookTarget - m_smoothedLookTarget;
	const float maximumLookLag = 2.5f;
	if (remainingLookLag.GetLengthSquared() > maximumLookLag * maximumLookLag)
		m_smoothedLookTarget = desiredLookTarget - remainingLookLag.GetNormalized() * maximumLookLag;

	Vec3 desiredAimVector = m_smoothedLookTarget - m_railPositionSmoothed;
	Vec3 horizontalAim(desiredAimVector.x, desiredAimVector.y, 0.0f);
	// Code Modification - Camera Spline Close Crossing: The positional dead zone also defines an angular no-flip radius around the rail point.
	const float minimumStableHorizontalAim = max(0.75f, m_positionFollowDeadZone);
	// End of Code Modification - Camera Spline Close Crossing
	if (horizontalAim.GetLengthSquared() < minimumStableHorizontalAim * minimumStableHorizontalAim)
	{
		// Code Modification - Camera Spline Vertical Aim Stability: Preserve rendered yaw near vertical instead of feeding input-derived prediction back into movement direction.
		const Vec3 currentForward = m_smoothedRailRotation.GetColumn1();
		Vec3 stableHorizontal(currentForward.x, currentForward.y, 0.0f);
		stableHorizontal.NormalizeSafe(Vec3(m_followPointWorldTangent.x, m_followPointWorldTangent.y, 0.0f).GetNormalizedSafe(Vec3(0.0f, 1.0f, 0.0f)));
		desiredAimVector.x = stableHorizontal.x * minimumStableHorizontalAim;
		desiredAimVector.y = stableHorizontal.y * minimumStableHorizontalAim;
		// End of Code Modification - Camera Spline Vertical Aim Stability
	}
	const Vec3 desiredDirection = desiredAimVector.GetNormalizedSafe(m_followPointWorldTangent);
	const Quat desiredRotation = Quat::CreateRotationVDir(desiredDirection);
	// Code Modification - Camera Spline Entry Rotation: Use the authored rotation smoothing during large handoffs instead of accelerating opposite-angle turns.
	m_smoothedRailRotation = Quat::CreateSlerp(m_smoothedRailRotation, desiredRotation, rotationAlpha).GetNormalized();
	// End of Code Modification - Camera Spline Entry Rotation
	m_followPointWorldPosition = m_railPositionSmoothed;
	m_bLookInitialized = true;
}

void CCameraSplineComponent::UpdateRuntime(float frameTime)
{
	if (m_bCacheDirty)
		RebuildSplineCache();
	if (!m_bEnabled)
		return;
	IEntity* pTargetEntity = ResolveTargetEntity();
	if (!pTargetEntity || m_totalLength <= 0.001f)
	{
		if (m_bFollowing)
			Deactivate();
		return;
	}

	UpdateTriggerState(*pTargetEntity);
	if (m_bFollowing || m_blendWeight > 0.0f)
		UpdateRailPose(frameTime, *pTargetEntity);

	// Code Modification - Camera Spline Synchronized Entry Blend: Endpoint readiness gates only the start; once committed, returning near A/B never disables camera ownership.
	if (m_bFollowing && !m_bEntryBlendCommitted && m_endpointSafetyBlend > 0.05f)
		m_bEntryBlendCommitted = true;
	const float blendTarget = m_bFollowing && m_bEntryBlendCommitted ? 1.0f : 0.0f;
	// End of Code Modification - Camera Spline Synchronized Entry Blend
	// Code Modification - Camera Spline Direct Blend Times: Advance a normalized clock in seconds; SmoothStep in ApplyCameraOverride supplies matched ease-in/ease-out for position and rotation.
	const float blendDuration = blendTarget > m_blendWeight ? max(0.001f, m_blendInTime) : max(0.001f, m_blendOutTime);
	const float blendStep = max(0.0f, frameTime) / blendDuration;
	if (blendTarget > m_blendWeight)
		m_blendWeight = min(blendTarget, m_blendWeight + blendStep);
	else if (blendTarget < m_blendWeight)
		m_blendWeight = max(blendTarget, m_blendWeight - blendStep);
	// End of Code Modification - Camera Spline Direct Blend Times
	if (!m_bFollowing && m_blendWeight < 0.002f)
	{
		m_blendWeight = 0.0f;
		CompleteBlendOut();
	}
}

void CCameraSplineComponent::ApplyCameraOverride()
{
	if (!gEnv || !gEnv->pSystem || m_blendWeight <= 0.0f || !m_bEnabled)
		return;
	CCamera camera = gEnv->pSystem->GetViewCamera();
	const Matrix34 normalCameraTM = camera.GetMatrix();
	const float blend = SmoothStep(m_blendWeight);
	const float positionBlend = blend * CLAMP(m_positionBlend, 0.0f, 1.0f);
	const float rotationBlend = blend * CLAMP(m_rotationBlend, 0.0f, 1.0f);
	IEntity* const pTargetEntity = ResolveTargetEntity();
	// Code Modification - Camera Spline Captured Entry Source: Capture the actually rendered source on the first visible blend frame and use it for both position and rotation.
	if (m_bFollowing && !m_bEntryBlendSourceValid)
	{
		m_entryBlendSourcePosition = normalCameraTM.GetTranslation();
		m_entryBlendSourceRotation = Quat(normalCameraTM).GetNormalized();
		m_bEntryBlendSourceValid = true;
	}
	const Vec3 blendSourcePosition = m_bFollowing && m_bEntryBlendSourceValid
		? m_entryBlendSourcePosition : normalCameraTM.GetTranslation();
	const Quat blendSourceRotation = m_bFollowing && m_bEntryBlendSourceValid
		? m_entryBlendSourceRotation : Quat(normalCameraTM).GetNormalized();
	const Vec3 blendedPosition = blendSourcePosition
		+ (m_followPointWorldPosition - blendSourcePosition) * positionBlend;
	const Quat blendedRotation = Quat::CreateSlerp(blendSourceRotation, m_smoothedRailRotation, rotationBlend).GetNormalized();
	// End of Code Modification - Camera Spline Captured Entry Source
	camera.SetMatrix(Matrix34::Create(Vec3(1.0f), blendedRotation, blendedPosition));
	gEnv->pSystem->SetViewCamera(camera);

	// The spline is applied after the player camera, so publish the final basis explicitly; otherwise WASD would follow the invisible normal rig.
	if (pTargetEntity)
	{
		if (CPlayerComponent* pProjectPlayer = pTargetEntity->GetComponent<CPlayerComponent>())
			pProjectPlayer->AdoptExternalCameraView(blendedRotation, m_bFollowing);
	}
}

void CCameraSplineComponent::DrawSpline(bool forcePreview)
{
	if (!m_pEntity || (!forcePreview && !ProjectDebug::ShouldDrawProximityTriggers()))
		return;
	if (m_bCacheDirty)
		RebuildSplineCache();

	// Preserve the ordinary selected-component authoring preview independently from the optional global proximity overlay.
	// Gameplay must never inherit this detailed spline preview because the global CVar owns all in-game proximity diagnostics.
	if (forcePreview && m_bDebugDraw && gEnv->IsEditing())
	{
		IRenderAuxGeom* pAux = gEnv->pAuxGeomRenderer;
		for (size_t i = 1; i < m_samples.size(); ++i)
		{
			pAux->DrawLine(m_samples[i - 1].worldPosition, ColorB(30, 220, 255, 230),
				m_samples[i].worldPosition, ColorB(30, 220, 255, 230), 3.0f);
		}

		const Matrix34 worldTM = m_pEntity->GetWorldTM();
		for (uint32 i = 0; i < m_points.Size(); ++i)
		{
			const Vec3 point = worldTM.TransformPoint(m_points.At(i).position);
			const ColorB pointColor = i == 0 ? ColorB(80, 255, 110, 255)
				: (i == m_points.Size() - 1 ? ColorB(255, 90, 80, 255) : ColorB(30, 220, 255, 255));
			pAux->DrawSphere(point, 0.16f, pointColor);
			if (m_editorSelectedPoint == int32(i))
			{
				const Vec3 incoming = worldTM.TransformPoint(m_points.At(i).position + GetIncomingHandle(i));
				const Vec3 outgoing = worldTM.TransformPoint(m_points.At(i).position + GetOutgoingHandle(i));
				pAux->DrawLine(incoming, ColorB(150, 150, 255, 180), outgoing, ColorB(150, 150, 255, 180), 1.5f);
				pAux->DrawSphere(incoming, 0.075f, ColorB(150, 150, 255, 210));
				pAux->DrawSphere(outgoing, 0.075f, ColorB(150, 150, 255, 210));
			}
		}
		const Vec3 labelLift(0.0f, 0.0f, 0.28f);
		IRenderAuxText::DrawLabelExF(worldTM.TransformPoint(m_points.At(0).position) + labelLift,
			1.25f, ColorF(0.31f, 1.0f, 0.43f, 1.0f), true, true, "A");
		IRenderAuxText::DrawLabelExF(worldTM.TransformPoint(m_points.At(m_points.Size() - 1).position) + labelLift,
			1.25f, ColorF(1.0f, 0.35f, 0.31f, 1.0f), true, true, "B");

		auto DrawWireTrigger = [pAux, this](const SCameraSplineTrigger& trigger, bool startTrigger, const ColorB& color)
		{
			const Vec3 halfSize(max(0.05f, fabsf(trigger.size.x)) * 0.5f,
				max(0.05f, fabsf(trigger.size.y)) * 0.5f, max(0.05f, fabsf(trigger.size.z)) * 0.5f);
			pAux->DrawAABB(AABB(-halfSize, halfSize), GetTriggerWorldTM(trigger, startTrigger), false, color, eBBD_Faceted);
		};
		DrawWireTrigger(m_triggerA, true, ColorB(255, 170, 35, 220));
		DrawWireTrigger(m_triggerB, false, ColorB(255, 95, 35, 220));

		if (m_bFollowing || m_blendWeight > 0.0f)
		{
			pAux->DrawSphere(m_followPointWorldPosition, 0.22f, ColorB(255, 235, 30, 255));
			pAux->DrawLine(m_followPointWorldPosition, ColorB(255, 235, 30, 255),
				m_followPointWorldPosition + m_followPointWorldTangent, ColorB(255, 235, 30, 255), 2.0f);
		}
	}

	if (!ProjectDebug::ShouldDrawProximityTriggers())
		return;
	// Code Modification - Camera Spline Global Rail Debug: The proximity CVar also exposes the complete authored rail in game and editor without enabling detailed authoring helpers.
	if (IRenderAuxGeom* pAux = gEnv->pAuxGeomRenderer)
	{
		const ColorB railColor = m_bFollowing
			? ColorB(80, 255, 100, 245) : ColorB(30, 220, 255, 230);
		for (size_t i = 1; i < m_samples.size(); ++i)
		{
			pAux->DrawLine(m_samples[i - 1].worldPosition, railColor,
				m_samples[i].worldPosition, railColor, 2.5f);
		}
	}
	// End of Code Modification - Camera Spline Global Rail Debug
	// Camera triggers use an amber-led palette; future trigger families must choose visibly different base colors.
	const ProjectDebug::SProximityTriggerPalette cameraSplinePalette(
		ColorB(115, 115, 125, 190), ColorB(255, 170, 35, 225),
		ColorB(80, 255, 100, 245), ColorB(70, 185, 255, 235));

	auto DrawTrigger = [this, &cameraSplinePalette](const SCameraSplineTrigger& trigger, bool startTrigger, bool inside, bool activatedOnce)
	{
		const ProjectDebug::EProximityTriggerState state = !m_bEnabled
			? ProjectDebug::EProximityTriggerState::Inactive
			: (inside ? ProjectDebug::EProximityTriggerState::Active
				: (activatedOnce ? ProjectDebug::EProximityTriggerState::Triggered : ProjectDebug::EProximityTriggerState::Armed));
		ProjectDebug::DrawProximityTrigger(GetTriggerWorldTM(trigger, startTrigger), trigger.size, "CAMERA SPLINE",
			startTrigger ? "TRIGGER A" : "TRIGGER B", state, cameraSplinePalette);
	};
	DrawTrigger(m_triggerA, true, m_bInsideTriggerA, m_bTriggerAActivatedOnce);
	DrawTrigger(m_triggerB, false, m_bInsideTriggerB, m_bTriggerBActivatedOnce);
}

void CCameraSplineComponent::EmitSignal(const SCameraSplineTriggerASignal& signal) const
{
	if (Schematyc::IObject* pObject = m_pEntity->GetSchematycObject()) pObject->ProcessSignal(signal, GetGUID());
}
void CCameraSplineComponent::EmitSignal(const SCameraSplineTriggerBSignal& signal) const
{
	if (Schematyc::IObject* pObject = m_pEntity->GetSchematycObject()) pObject->ProcessSignal(signal, GetGUID());
}
void CCameraSplineComponent::EmitSignal(const SCameraSplineActivatedSignal& signal) const
{
	if (Schematyc::IObject* pObject = m_pEntity->GetSchematycObject()) pObject->ProcessSignal(signal, GetGUID());
}
void CCameraSplineComponent::EmitSignal(const SCameraSplineReachedEndSignal& signal) const
{
	if (Schematyc::IObject* pObject = m_pEntity->GetSchematycObject()) pObject->ProcessSignal(signal, GetGUID());
}
void CCameraSplineComponent::EmitSignal(const SCameraSplineDeactivatedSignal& signal) const
{
	if (Schematyc::IObject* pObject = m_pEntity->GetSchematycObject()) pObject->ProcessSignal(signal, GetGUID());
}

namespace CameraSplineRuntime
{
	void UpdateBeforeFinalizeCamera()
	{
		if (g_pActiveCameraSpline && gEnv && !gEnv->IsEditing())
			g_pActiveCameraSpline->ApplyCameraOverride();
	}
}
// End of Code Modification - Camera Spline
