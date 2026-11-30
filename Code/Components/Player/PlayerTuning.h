#pragma once

#include <CryMath/Cry_Math.h>

// Code Modification - Player Refactor: Shared tuning declarations keep split player systems on one authoritative set of runtime values.
namespace PlayerTuning
{
	void RegisterPlayerCVars();
	float GetCameraFieldOfView();
	void SetCameraFieldOfView(float fieldOfViewDegrees);

	extern int g_playerCameraDebug;
	// Code Modification - Player Mannequin Locomotion: Zero preserves the original capsule-only fast path and avoids character animation cost.
	extern int g_playerAnimatedCharacter;
	// Code Modification - Split Player Mannequin Profiles: Zero keeps the original single Horror database and avoids the one-time post-Mother controller reload.
	extern int g_playerSplitCombatantMannequin;
	// End of Code Modification - Split Player Mannequin Profiles
	// Code Modification - Player Root Motion: Zero keeps code-driven movement; one lets extracted animation deltas drive the living controller.
	extern int g_playerAnimationMovementMode;
	// Code Modification - Player Animation Debug: Optional world-space guides follow the submitted Mannequin aim target.
	extern int g_playerAnimationDebug;
	// Code Modification - Health-Scaled Lantern: Zero preserves the original no-projector GPU path while gameplay stimulus can remain active.
	extern int g_playerLanternDynamicLight;
	// Code Modification - Combatant Emanating Light: Zero preserves the previous no-aura GPU fast path.
	extern int g_playerCombatantBodyLight;
	// End of Code Modification - Combatant Emanating Light
	extern float g_playerLanternMinimumStrength;
	extern float g_playerLanternFullRange;
	extern float g_playerLanternFullIntensity;
	// End of Code Modification - Health-Scaled Lantern
	// Code Modification - Contextual Lantern Pulse: Runtime controls keep the new pulse optional and make its envelope independently tunable.
	extern int g_playerLanternPulseEnabled;
	extern float g_playerLanternFadeInTime;
	extern float g_playerLanternFadeOutTime;
	extern float g_playerLanternPulseDuration;
	extern float g_playerLanternPulseCooldown;
	extern float g_playerLanternPulseRangeScale;
	extern float g_playerLanternPulseIntensityScale;
	// Code Modification - Lantern Health Burden: Health and mastery independently tune mobility, charge, pulse impact, and optional self-cost.
	extern float g_playerLanternMovePenaltyHealthy;
	extern float g_playerLanternMovePenaltyLowHealth;
	extern float g_playerLanternLowHealthFadeInScale;
	extern float g_playerLanternLowHealthPulseCooldownScale;
	extern float g_playerLanternLowHealthPulsePowerScale;
	extern float g_playerLanternPulseHealthCost;
	extern int g_playerRecoveryPrayerEnabled;
	// Code Modification - Recovery Prayer Exit Tuning: Runtime values are shared by gameplay and the Skill Tree debug panel so animation release behavior has one authority.
	extern float g_playerRecoveryPrayerHealingStart;
	extern float g_playerRecoveryPrayerEnterPlaybackSpeed;
	extern float g_playerRecoveryPrayerLeavePlaybackSpeed;
	extern float g_playerRecoveryPrayerWalkRelease;
	extern float g_playerRecoveryPrayerSprintRelease;
	extern float g_playerRecoveryPrayerExitInitialSpeed;
	extern float g_playerRecoveryPrayerExitSpeedFadeTime;
	// End of Code Modification - Recovery Prayer Exit Tuning
	// Keep the original project's optional skill overlay disabled when integrating this component.
	constexpr int g_playerSkillDebugUI = 0;
	// End of Code Modification - Lantern Health Burden
	// End of Code Modification - Contextual Lantern Pulse
	extern float g_playerMotionTurnCodeYawSpeed;
	extern float g_playerMotionTurnStartAngle;
	extern float g_playerMotionTurnStopAngle;
	// Code Modification - Locomotion Set Phase Synchronization: Runtime authoring controls only the brief Forward/Backward crossfade, leaving every other fragment transition unchanged.
	extern float g_playerLocomotionSetBlendTime;
	// End of Code Modification - Locomotion Set Phase Synchronization
	// End of Code Modification - Player Animation Debug
	extern int g_playerFootIK;
	// Code Modification - Ramp Ground Contact Hysteresis: Runtime tuning controls animation-only support smoothing.
	extern float g_playerGroundContactGrace;
	// End of Code Modification - Ramp Ground Contact Hysteresis
	// End of Code Modification - Player Root Motion
	// End of Code Modification - Player Mannequin Locomotion
	extern int g_playerCameraCollision;
	extern int g_playerCameraHorizonLockManual;
	extern float g_playerCameraModeTransitionSmoothing;
	extern float g_playerCameraCollisionInSmoothing;
	extern float g_playerCameraCollisionOutSmoothing;
	extern float g_playerCameraNearZ;
	extern float g_playerGamepadMoveDeadzone;
	extern float g_playerGamepadLookDeadzone;
	extern float g_playerGamepadLookHorizontalSpeed;
	extern float g_playerGamepadLookVerticalSpeed;
	extern float g_playerGamepadLookCurve;
	extern float g_playerDashDuration;
	extern float g_playerDashRecharge;
	// Code Modification - Global Movement Speed: Scale every ordinary player movement state from one runtime tuning value while preserving their relative walk, sprint, and crouch differences.
	extern float g_playerMovementSpeedScale;
	// End of Code Modification - Global Movement Speed
	// Code Modification - Crouch Movement Speed: Expose the stance-relative multiplier independently from the global movement scale for live gameplay tuning.
	extern float g_playerCrouchSpeedMultiplier;
	// End of Code Modification - Crouch Movement Speed
	extern float g_playerEvadeDoubleTapWindow;
	extern float g_playerSteepSlopeAngle;
	extern int g_playerSteepSlopeSlide;
	extern int g_playerGamepadRumble;

	extern const float kPlayerCapsuleRadius;
	extern const float kPlayerStandingColliderHeight;
	extern const float kPlayerStandingColliderHalfHeight;
	extern const float kPlayerStandingVisualHeight;
	extern const float kPlayerCrouchingColliderHeight;
	extern const float kPlayerCrouchingColliderHalfHeight;
	extern const float kPlayerCrouchingVisualHeight;

	float ExpSmoothingAlpha(float response, float frameTime);
	float DirectionToYaw(const Vec3& direction);
	float SmoothYaw(float current, float target, float response, float frameTime);
	Vec2 ApplyRadialDeadzone(const Vec2& input, float deadzone);
	Vec2 ApplyRadialResponseCurve(const Vec2& input, float exponent);
	float MoveYawAtSpeed(float current, float target, float maxRadiansPerSecond, float frameTime);
	float CalculateMotionTurnSpeedBias(float absoluteTurnAngleRadians);
}
// End of Code Modification - Player Refactor
