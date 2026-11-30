#pragma once

#include "CameraSplineTypes.h"

#include <CryEntitySystem/IEntityComponent.h>
#include <CrySchematyc/Utils/Array.h>
#include <CrySchematyc/Utils/SharedString.h>

#include <vector>

// Code Modification - Camera Spline: The rail owns curve evaluation and a virtual follow point while the existing player camera remains the underlying view.
struct SCameraSplineTriggerASignal {};
struct SCameraSplineTriggerBSignal {};
struct SCameraSplineActivatedSignal {};
struct SCameraSplineReachedEndSignal {};
struct SCameraSplineDeactivatedSignal {};

void ReflectType(Schematyc::CTypeDesc<SCameraSplineTriggerASignal>& desc);
void ReflectType(Schematyc::CTypeDesc<SCameraSplineTriggerBSignal>& desc);
void ReflectType(Schematyc::CTypeDesc<SCameraSplineActivatedSignal>& desc);
void ReflectType(Schematyc::CTypeDesc<SCameraSplineReachedEndSignal>& desc);
void ReflectType(Schematyc::CTypeDesc<SCameraSplineDeactivatedSignal>& desc);

class CCameraSplineComponent final : public IEntityComponent, public IEntityPropertyGroup
{
public:
	CCameraSplineComponent();
	virtual ~CCameraSplineComponent() = default;

	virtual void Initialize() override;
	virtual void OnShutDown() override;
	virtual uint64 GetEventMask() const override;
	virtual void ProcessEvent(const SEntityEvent& event) override;
	virtual IEntityComponentPreviewer* GetPreviewer() override;
	virtual IEntityPropertyGroup* GetPropertyGroup() override { return this; }

	// IEntityPropertyGroup is serialized inside the actual component Inspector before the reflected tuning values.
	virtual const char* GetLabel() const override { return "Camera Spline Actions"; }
	virtual void SerializeProperties(Serialization::IArchive& archive) override;

	static void ReflectType(Schematyc::CTypeDesc<CCameraSplineComponent>& desc);
	static CryGUID GetCID() { return "{2B458623-594E-4E87-88C6-4F7BB2518819}"_cry_guid; }

	void ActivateFromStart();
	void ActivateFromEnd();
	void Deactivate();
	void DrawSpline(bool forcePreview);
	void ApplyCameraOverride();

	// Keep authoring operations available for entity properties and native spline previews.
	IEntity& GetCameraSplineEntity() const { return *m_pEntity; }
	uint32 GetEditorPointCount() const { return m_points.Size(); }
	Vec3 GetEditorPointPosition(uint32 pointIndex) const;
	void SetEditorPointPosition(uint32 pointIndex, const Vec3& localPosition);
	Vec3 GetEditorPointIncomingTangent(uint32 pointIndex) const;
	Vec3 GetEditorPointOutgoingTangent(uint32 pointIndex) const;
	uint8 GetEditorPointTangentMode(uint32 pointIndex) const;
	void SetEditorPointTangents(uint32 pointIndex, const Vec3& incoming, const Vec3& outgoing, uint8 tangentMode);
	Matrix34 GetEditorTriggerWorldTM(bool startTrigger) const;
	Vec3 GetEditorTriggerSize(bool startTrigger) const;
	Vec3 GetEditorTriggerRotation(bool startTrigger) const;
	void SetEditorTriggerWorldPosition(bool startTrigger, const Vec3& worldPosition);
	void SetEditorTriggerRotation(bool startTrigger, const Vec3& rotationDegrees);
	void SetEditorTriggerSize(bool startTrigger, const Vec3& size);
	void SetEditorSelectedPoint(int32 pointIndex) { m_editorSelectedPoint = pointIndex; }
	void DrawEditorAuthoringPreview() { DrawSpline(true); }
	void ResetEditorCameraTuning();
	void NotifyEditorPropertyChanged();

private:
	struct SSplineSample
	{
		float distance = 0.0f;
		uint32 segment = 0;
		float segmentT = 0.0f;
		Vec3 worldPosition = ZERO;
	};

	void ResetRuntimeState();
	void RebuildSplineCache();
	void UpdateRuntime(float frameTime);
	void UpdateFollower(float frameTime, const Vec3& targetPosition);
	void UpdateRailPose(float frameTime, IEntity& targetEntity);
	void UpdateTriggerState(IEntity& targetEntity);
	void CompleteBlendOut();
	void EmitSignal(const SCameraSplineTriggerASignal& signal) const;
	void EmitSignal(const SCameraSplineTriggerBSignal& signal) const;
	void EmitSignal(const SCameraSplineActivatedSignal& signal) const;
	void EmitSignal(const SCameraSplineReachedEndSignal& signal) const;
	void EmitSignal(const SCameraSplineDeactivatedSignal& signal) const;

	IEntity* ResolveTargetEntity() const;
	Vec3 ResolveTargetVelocity(IEntity& targetEntity, float frameTime);
	Vec3 EvaluateSegmentLocal(uint32 segment, float t, Vec3* pTangent = nullptr) const;
	Vec3 EvaluateDistanceWorld(float distance, Vec3* pTangent = nullptr) const;
	float ProjectWorldPointToDistance(const Vec3& worldPosition, float referenceDistance, float searchRadius) const;
	Vec3 GetAutomaticHandle(uint32 pointIndex) const;
	Vec3 GetIncomingHandle(uint32 pointIndex) const;
	Vec3 GetOutgoingHandle(uint32 pointIndex) const;
	uint32 GetSegmentCount() const;
	Vec3 GetTriggerCenterLocal(const SCameraSplineTrigger& trigger, bool startTrigger) const;
	Matrix34 GetTriggerWorldTM(const SCameraSplineTrigger& trigger, bool startTrigger) const;
	bool IsInsideTrigger(const IEntity& targetEntity, const SCameraSplineTrigger& trigger, bool startTrigger) const;
	void CaptureDetachedTriggerPositions();
	void NormalizeControlPoints();
	void SyncRuntimePointsFromEditorLayout();
	void SyncEditorLayoutFromRuntimePoints();

	Schematyc::CArray<SCameraSplinePoint> m_points;
	SCameraSplinePoint m_editorPointA;
	Schematyc::CArray<SCameraSplinePoint> m_editorExtraPoints;
	SCameraSplinePoint m_editorPointB;
	uint32 m_editorPointLayoutVersion = 0;
	SCameraSplineTrigger m_triggerA;
	SCameraSplineTrigger m_triggerB;
	Schematyc::CSharedString m_targetEntityName;
	// Target-local aim offset in meters; Z raises the framing point above the entity origin.
	Vec3 m_targetOffset = Vec3(0.0f, 0.0f, 1.65f);
	// Rail travel speed in meters per second when automatic movement owns progress.
	float m_movementSpeed = 3.0f;
	// Desired rail-space gap in meters behind the player's real progress.
	float m_railTrailingDistance = 4.0f;
	// Reserved distance in meters between the usable camera range and authored endpoints A/B.
	float m_cameraEndpointPadding = 2.0f;
	// Rail-space movement threshold in meters inside which the camera only rotates.
	float m_positionFollowDeadZone = 2.0f;
	// Perpendicular player distance in meters at which positional follow response falls to half speed.
	float m_offRailFollowFalloff = 6.0f;
	// Normalized positional softness: zero reacts quickly and one reacts slowly.
	float m_railPositionSmoothness = 0.88f;
	// Normalized look-rotation softness independent from positional progress.
	float m_railRotationSmoothness = 0.90f;
	// Seconds of horizontal velocity sampled for the predicted look target.
	float m_railPredictionTime = 3.0f;
	// Normalized mix from the current target position to the predicted target position.
	float m_railPredictionStrength = 0.7f;
	// Maximum horizontal look-ahead in meters before proximity framing reduces it further.
	float m_maximumPredictionDistance = 3.0f;
	// Hidden legacy value retained only so previously serialized components remain compatible.
	float m_railBlendSmoothness = 0.78f;
	// Duration in seconds from the normal player camera to full spline ownership.
	float m_blendInTime = 3.0f;
	// Duration in seconds from spline ownership back to the normal player camera.
	float m_blendOutTime = 3.0f;
	// Normalized amount of the spline rail position applied at full ownership.
	float m_positionBlend = 1.0f;
	// Normalized amount of the spline look rotation applied at full ownership.
	float m_rotationBlend = 1.0f;
	// Number of cached arc-length samples per Bézier segment; higher values improve precision at a CPU/cache cost during rebuilds.
	uint32 m_samplesPerSegment = 24;
	bool m_bEnabled = true;
	bool m_bFollowPlayerProgress = true;
	bool m_bBidirectional = true;
	bool m_bClosedLoop = false;
	bool m_bDeactivateAtSplineEnd = false;
	bool m_bDebugDraw = true;

	std::vector<SSplineSample> m_samples;
	float m_totalLength = 0.0f;
	float m_followDistance = 0.0f;
	float m_followDistanceVelocity = 0.0f;
	float m_projectedPlayerDistance = 0.0f;
	float m_splineProgress01 = 0.0f;
	float m_blendWeight = 0.0f;
	float m_endpointSafetyBlend = 0.0f;
	Vec3 m_entryBlendSourcePosition = ZERO;
	Quat m_entryBlendSourceRotation = IDENTITY;
	float m_travelDirection = 1.0f;
	Vec3 m_followPointWorldPosition = ZERO;
	Vec3 m_followPointWorldTangent = Vec3(0.0f, 1.0f, 0.0f);
	Vec3 m_railPositionSmoothed = ZERO;
	Vec3 m_smoothedLookTarget = ZERO;
	Vec3 m_smoothedPredictionVelocity = ZERO;
	Vec3 m_lastTargetPosition = ZERO;
	Quat m_smoothedRailRotation = IDENTITY;
	bool m_bFollowing = false;
	bool m_bBlendOutPending = false;
	bool m_bInsideTriggerA = false;
	bool m_bInsideTriggerB = false;
	bool m_bTriggerAActivatedOnce = false;
	bool m_bTriggerBActivatedOnce = false;
	bool m_bLookInitialized = false;
	bool m_bRailFilterInitialized = false;
	bool m_bEntryBlendCommitted = false;
	bool m_bEntryBlendSourceValid = false;
	bool m_bPredictionVelocityInitialized = false;
	bool m_bTargetHistoryInitialized = false;
	bool m_bReachedEndSignalSent = false;
	bool m_bCacheDirty = true;
	bool m_bPreviousTriggerADetached = false;
	bool m_bPreviousTriggerBDetached = false;
	uint32 m_previousPointCount = 2;
	SCameraSplinePoint m_preservedEndpointA;
	SCameraSplinePoint m_preservedEndpointB;
	bool m_bEndpointSnapshotValid = false;
	int32 m_editorSelectedPoint = -1;
};

namespace CameraSplineRuntime
{
	void UpdateBeforeFinalizeCamera();
}
// End of Code Modification - Camera Spline
