#pragma once

#include <CryMath/Cry_Math.h>
#include <CrySchematyc/Reflection/TypeDesc.h>
#include <CrySerialization/IArchive.h>

// Code Modification - Camera Spline: Authorable Bézier data keeps rail geometry independent from the active player camera implementation.
enum class ECameraSplineTangentMode : uint8
{
	Automatic = 0,
	Aligned,
	Free
};

void ReflectType(Schematyc::CTypeDesc<ECameraSplineTangentMode>& desc);

struct SCameraSplinePoint
{
	SCameraSplinePoint() = default;
	SCameraSplinePoint(const Vec3& pointPosition, const Vec3& incoming, const Vec3& outgoing,
		ECameraSplineTangentMode mode = ECameraSplineTangentMode::Automatic)
		: position(pointPosition)
		, incomingTangent(incoming)
		, outgoingTangent(outgoing)
		, tangentMode(mode)
	{}

	static void ReflectType(Schematyc::CTypeDesc<SCameraSplinePoint>& desc);

	// The dynamic Schematyc array uses archive serialization to expose its plus/minus element editor and persist every authored handle.
	void Serialize(Serialization::IArchive& archive)
	{
		archive(position, "position", "Position");
		archive(incomingTangent, "incomingTangent", "Incoming Tangent");
		archive(outgoingTangent, "outgoingTangent", "Outgoing Tangent");
		archive(tangentMode, "tangentMode", "Tangent Mode");
	}

	bool operator==(const SCameraSplinePoint& other) const
	{
		return position == other.position && incomingTangent == other.incomingTangent
			&& outgoingTangent == other.outgoingTangent && tangentMode == other.tangentMode;
	}
	bool operator!=(const SCameraSplinePoint& other) const { return !(*this == other); }

	// Local-space point position in meters relative to the Camera Spline entity root.
	Vec3 position = ZERO;
	// Local-space Bézier handle entering this point; its direction and length control the curve before the point.
	Vec3 incomingTangent = Vec3(-1.0f, 0.0f, 0.0f);
	// Local-space Bézier handle leaving this point; its direction and length control the curve after the point.
	Vec3 outgoingTangent = Vec3(1.0f, 0.0f, 0.0f);
	// Determines whether handles are generated, axis-linked, or edited independently.
	ECameraSplineTangentMode tangentMode = ECameraSplineTangentMode::Automatic;
};

struct SCameraSplineTrigger
{
	static void ReflectType(Schematyc::CTypeDesc<SCameraSplineTrigger>& desc);

	bool operator==(const SCameraSplineTrigger& other) const
	{
		return size == other.size && endpointOffset == other.endpointOffset
			&& detachedPosition == other.detachedPosition && rotationDegrees == other.rotationDegrees
			&& detachedFromEndpoint == other.detachedFromEndpoint;
	}
	bool operator!=(const SCameraSplineTrigger& other) const { return !(*this == other); }

	// Full local collider dimensions in meters, not half-extents.
	Vec3 size = Vec3(1.3f, 1.3f, 2.0f);
	// Local offset from endpoint A or B while the trigger remains attached.
	Vec3 endpointOffset = ZERO;
	// Local center used after Independent From Endpoint detaches the trigger from A or B.
	Vec3 detachedPosition = ZERO;
	// Local Euler rotation in degrees around X, Y, and Z.
	Vec3 rotationDegrees = ZERO;
	// Keeps the trigger under the spline root while preventing endpoint edits from moving it.
	bool detachedFromEndpoint = false;
};
// End of Code Modification - Camera Spline
