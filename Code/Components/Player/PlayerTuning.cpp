#include "PluginStdAfx.h"
#include "PlayerTuning.h"

namespace PlayerTuning
{
	// Code Modification - NieR Camera: CVars preserve a zero-cost path for optional physics queries and debug rendering.
	// Code Modification - Player Character Presentation: The animated model is now the default visual, while debug geometry remains available on demand.
	int g_playerCameraDebug = 0;
	// End of Code Modification - Player Character Presentation
	// Code Modification - Player Mannequin Locomotion: Enabled by default for the requested playable Yui while zero retains the original capsule-only path.
	int g_playerAnimatedCharacter = 1;
	// Code Modification - Split Player Mannequin Profiles: Enabled for the requested authored separation; zero preserves the original single-database fast path.
	int g_playerSplitCombatantMannequin = 1;
	// End of Code Modification - Split Player Mannequin Profiles
	// Code Modification - Player Root Motion: Code-driven remains the default while runtime mode one enables animation-authored displacement.
	int g_playerAnimationMovementMode = 0;
	// Code Modification - Player Animation Debug: Disabled by default so text and AuxGeom submission have no retail-frame cost.
	int g_playerAnimationDebug = 0;
	// Code Modification - Health-Scaled Lantern: A real projector is optional because it adds one dynamic light and associated GPU shading while aiming.
	int g_playerLanternDynamicLight = 1;
	// Code Modification - Combatant Emanating Light: The restored-body point light is optional because it adds one dynamic light to nearby surfaces and fog.
	int g_playerCombatantBodyLight = 1;
	// End of Code Modification - Combatant Emanating Light
	float g_playerLanternMinimumStrength = 0.38f;
	float g_playerLanternFullRange = 14.0f;
	float g_playerLanternFullIntensity = 2.4f;
	// End of Code Modification - Health-Scaled Lantern
	// Code Modification - Contextual Lantern Pulse: Defaults make the attack readable without allowing continuous pulse spam.
	int g_playerLanternPulseEnabled = 1;
	float g_playerLanternFadeInTime = 0.18f;
	float g_playerLanternFadeOutTime = 0.42f;
	float g_playerLanternPulseDuration = 0.28f;
	float g_playerLanternPulseCooldown = 2.25f;
	float g_playerLanternPulseRangeScale = 1.45f;
	float g_playerLanternPulseIntensityScale = 1.75f;
	// Code Modification - Lantern Health Burden: Aiming costs 45 percent movement at healthy HP and degrades smoothly to 60 percent at low HP.
	float g_playerLanternMovePenaltyHealthy = 0.45f;
	float g_playerLanternMovePenaltyLowHealth = 0.60f;
	float g_playerLanternLowHealthFadeInScale = 1.75f;
	float g_playerLanternLowHealthPulseCooldownScale = 1.65f;
	float g_playerLanternLowHealthPulsePowerScale = 0.62f;
	float g_playerLanternPulseHealthCost = 1.0f;
	int g_playerRecoveryPrayerEnabled = 1;
	// Code Modification - Recovery Prayer Exit Tuning: Defaults preserve a readable half-exit commitment while returning gradual control before the clip ends.
	float g_playerRecoveryPrayerHealingStart = 0.50f;
	float g_playerRecoveryPrayerEnterPlaybackSpeed = 1.0f;
	float g_playerRecoveryPrayerLeavePlaybackSpeed = 1.0f;
	float g_playerRecoveryPrayerWalkRelease = 0.50f;
	float g_playerRecoveryPrayerSprintRelease = 0.75f;
	float g_playerRecoveryPrayerExitInitialSpeed = 0.20f;
	float g_playerRecoveryPrayerExitSpeedFadeTime = 0.40f;
	// End of Code Modification - Recovery Prayer Exit Tuning
	// End of Code Modification - Lantern Health Burden
	// End of Code Modification - Contextual Lantern Pulse
	float g_playerMotionTurnCodeYawSpeed = 270.0f;
	float g_playerMotionTurnStartAngle = 35.0f;
	float g_playerMotionTurnStopAngle = 5.0f;
	// Code Modification - Locomotion Set Phase Synchronization: Two locomotion combinations overlap only while crossing the front/rear hemisphere boundary.
	float g_playerLocomotionSetBlendTime = 0.50f;
	// End of Code Modification - Locomotion Set Phase Synchronization
	// End of Code Modification - Player Animation Debug
	// End of Code Modification - Player Root Motion
	// End of Code Modification - Player Mannequin Locomotion
	int g_playerCameraCollision = 1;
	// Code Modification - Manual Camera Tuning: Keep the smoothing shared by horizon lock and spline handoff.
	int g_playerCameraHorizonLockManual = 0;
	float g_playerCameraModeTransitionSmoothing = 0.45f;
	// End of Code Modification - Manual Camera Tuning
	// Code Modification - Camera Collision Response: Zero is instant for both transitions; higher values add more smoothing when entering or leaving collision.
	float g_playerCameraCollisionInSmoothing = 0.8f;
	float g_playerCameraCollisionOutSmoothing = 1.5f;
	// End of Code Modification - Camera Collision Response
	// Code Modification - Native Gameplay Tuning: CVars replace editor/Schematyc tuning while keeping iteration available without recompilation.
	float g_playerCameraNearZ = 0.01f;
	// Code Modification - Camera Field of View: Own cl_fov in standalone projects that do not load the legacy GameSDK CVar table.
	float g_playerCameraFieldOfView = 60.0f;
	// End of Code Modification - Camera Field of View
	float g_playerGamepadMoveDeadzone = 0.18f;
	float g_playerGamepadLookDeadzone = 0.16f;
	float g_playerGamepadLookHorizontalSpeed = 150.0f;
	float g_playerGamepadLookVerticalSpeed = 110.0f;
	float g_playerGamepadLookCurve = 1.65f;
	float g_playerDashDuration = 0.18f;
	float g_playerDashRecharge = 1.5f;
	// Code Modification - Global Movement Speed: The current baseline is 0.8 and runtime progression may raise it only as far as 1.1.
	float g_playerMovementSpeedScale = 0.80f;
	// End of Code Modification - Global Movement Speed
	// Code Modification - Crouch Movement Speed: Preserve the existing authored ratio while allowing console tuning without rebuilding the game module.
	float g_playerCrouchSpeedMultiplier = 0.30f;
	// End of Code Modification - Crouch Movement Speed
	float g_playerEvadeDoubleTapWindow = 0.30f;
	float g_playerSteepSlopeAngle = 70.0f;
	int g_playerSteepSlopeSlide = 0;
	int g_playerGamepadRumble = 1;
	// Code Modification - Player Foot IK: Zero preserves animation playback without PoseAligner allocation or ground-contact raycasts.
	int g_playerFootIK = 1;
	// Code Modification - Ramp Ground Contact Hysteresis: Preserve grounded presentation across short living-controller support gaps.
	float g_playerGroundContactGrace = 0.12f;
	// End of Code Modification - Ramp Ground Contact Hysteresis
	// End of Code Modification - Player Foot IK
	// End of Code Modification - Native Gameplay Tuning

	// Code Modification - Shared Player Dimensions: Physics and debug rendering consume the same native capsule constants.
	const float kPlayerCapsuleRadius = 0.43f;
	const float kPlayerStandingColliderHeight = 0.90f;
	const float kPlayerStandingColliderHalfHeight = 0.47f;
	const float kPlayerStandingVisualHeight = 1.80f;
	const float kPlayerCrouchingColliderHeight = 0.50f;
	const float kPlayerCrouchingColliderHalfHeight = 0.07f;
	const float kPlayerCrouchingVisualHeight = 1.00f;
	// End of Code Modification - Shared Player Dimensions
	// End of Code Modification - NieR Camera

	float ExpSmoothingAlpha(float response, float frameTime)
	{
		return 1.0f - expf(-max(0.0f, response) * max(0.0f, frameTime));
	}

	float DirectionToYaw(const Vec3& direction)
	{
		return atan2f(-direction.x, direction.y);
	}

	float SmoothYaw(float current, float target, float response, float frameTime)
	{
		float delta = target - current;
		while (delta > gf_PI) delta -= gf_PI2;
		while (delta < -gf_PI) delta += gf_PI2;
		return current + delta * ExpSmoothingAlpha(response, frameTime);
	}

	// Code Modification - GameSDK MotionTurn Bias: Larger stationary turns accelerate both authored footwork and code yaw by the same factor.
	float CalculateMotionTurnSpeedBias(float absoluteTurnAngleRadians)
	{
		const float minimumBiasAngle = DEG2RAD(45.0f);
		const float maximumBiasAngle = gf_PI;
		const float turnFraction = CLAMP((absoluteTurnAngleRadians - minimumBiasAngle)
			/ (maximumBiasAngle - minimumBiasAngle), 0.0f, 1.0f);
		return 1.0f + turnFraction * 0.5f;
	}
	// End of Code Modification - GameSDK MotionTurn Bias

	// Code Modification - Xbox Controller Input: A radial deadzone keeps diagonal response circular and rescales the usable range to zero through one.
	Vec2 ApplyRadialDeadzone(const Vec2& input, float deadzone)
	{
		const float inputLength = min(1.0f, input.GetLength());
		const float clampedDeadzone = CLAMP(deadzone, 0.0f, 0.95f);
		if (inputLength <= clampedDeadzone)
			return ZERO;

		const float outputLength = (inputLength - clampedDeadzone) / (1.0f - clampedDeadzone);
		return input.GetNormalizedSafe() * outputLength;
	}
	// End of Code Modification - Xbox Controller Input

	// Code Modification - Gamepad Look Response: Curve only the radial magnitude so fine aim gains precision without distorting diagonal direction.
	Vec2 ApplyRadialResponseCurve(const Vec2& input, float exponent)
	{
		const float magnitude = min(1.0f, input.GetLength());
		if (magnitude <= 0.0f)
			return ZERO;
		return input.GetNormalizedSafe() * powf(magnitude, max(1.0f, exponent));
	}
	// End of Code Modification - Gamepad Look Response

	// Code Modification - Player Body Turn Speed: Limit rotation toward the movement direction to the configured angular speed.
	float MoveYawAtSpeed(float current, float target, float maxRadiansPerSecond, float frameTime)
	{
		float delta = target - current;
		while (delta > gf_PI) delta -= gf_PI2;
		while (delta < -gf_PI) delta += gf_PI2;
		const float maximumStep = max(0.0f, maxRadiansPerSecond) * max(0.0f, frameTime);
		return current + CLAMP(delta, -maximumStep, maximumStep);
	}
	// End of Code Modification - Player Body Turn Speed

	// Code Modification - Camera Field of View: The camera reads the same clamped value exposed to the console.
	float GetCameraFieldOfView()
	{
		ICVar* pFieldOfViewCVar = gEnv && gEnv->pConsole ? gEnv->pConsole->GetCVar("cl_fov") : nullptr;
		const float requestedFieldOfView = pFieldOfViewCVar
			? pFieldOfViewCVar->GetFVal() : g_playerCameraFieldOfView;
		const float clampedFieldOfView = CLAMP(requestedFieldOfView, 45.0f, 120.0f);
		if (pFieldOfViewCVar && fabsf(requestedFieldOfView - clampedFieldOfView) > 0.001f)
			pFieldOfViewCVar->Set(clampedFieldOfView);
		g_playerCameraFieldOfView = clampedFieldOfView;
		return clampedFieldOfView;
	}

	void SetCameraFieldOfView(float fieldOfViewDegrees)
	{
		g_playerCameraFieldOfView = CLAMP(fieldOfViewDegrees, 45.0f, 120.0f);
		if (ICVar* pFieldOfViewCVar = gEnv && gEnv->pConsole ? gEnv->pConsole->GetCVar("cl_fov") : nullptr)
			pFieldOfViewCVar->Set(g_playerCameraFieldOfView);
	}
	// End of Code Modification - Camera Field of View

	// Code Modification - Player Refactor: Register the complete player tuning surface from the module that owns its storage.
	void RegisterPlayerCVars()
	{
	// Code Modification - NieR Camera: Register optional cost switches once even if a player is revived or recreated.
	// Code Modification - Player Mannequin Locomotion: The startup switch avoids model, skinning, and ActionController work entirely when disabled.
	if (!gEnv->pConsole->GetCVar("pl_animated_character"))
		REGISTER_CVAR2("pl_animated_character", &g_playerAnimatedCharacter, 1, VF_NULL, "Load and animate Yui; zero preserves the original capsule-only fast path. Applied when the player initializes.");
		// Code Modification - Split Player Mannequin Profiles: The optional one-time reload occurs only when progression crosses the MotherRestored boundary.
		REGISTER_CVAR2("pl_split_combatant_mannequin", &g_playerSplitCombatantMannequin, 1, VF_NULL, "Use the separate post-Mother Combatant Mannequin: 0 = original Horror database for all phases, 1 = switch at MotherRestored.");
		// End of Code Modification - Split Player Mannequin Profiles
	// Code Modification - Player Root Motion: Switching modes is immediate because extraction stays active in both paths while only physics consumption changes.
	if (!gEnv->pConsole->GetCVar("pl_animation_movement_mode"))
		REGISTER_CVAR2("pl_animation_movement_mode", &g_playerAnimationMovementMode, 0, VF_NULL, "Player movement source: 0 = code-driven velocity, 1 = animation root motion through PE_LIVING.");
	// Code Modification - Player Animation Debug: Draw the same target that the movement update submitted to Mannequin.
	if (!gEnv->pConsole->GetCVar("pl_animation_debug"))
		REGISTER_CVAR2("pl_animation_debug", &g_playerAnimationDebug, 0, VF_NULL, "Draw the player AimPose target and facing directions.");
	// Code Modification - Health-Scaled Lantern: Runtime controls expose both the GPU toggle and the strength curve without changing AI code.
	if (!gEnv->pConsole->GetCVar("pl_lantern_dynamic_light"))
		REGISTER_CVAR2("pl_lantern_dynamic_light", &g_playerLanternDynamicLight, 1, VF_NULL, "Render Yui's health-scaled projector while aiming; zero preserves the original no-light GPU fast path.");
	// Code Modification - Combatant Emanating Light: This independent toggle never re-enables the retired lantern item or its directed beam.
	if (!gEnv->pConsole->GetCVar("pl_combatant_body_light"))
		REGISTER_CVAR2("pl_combatant_body_light", &g_playerCombatantBodyLight, 1, VF_NULL, "Render a health-scaled point light emitted by restored Yui; zero preserves the previous no-aura GPU fast path.");
	// End of Code Modification - Combatant Emanating Light
	if (!gEnv->pConsole->GetCVar("pl_lantern_minimum_strength"))
		REGISTER_CVAR2("pl_lantern_minimum_strength", &g_playerLanternMinimumStrength, 0.38f, VF_NULL, "Lantern gameplay and rendered strength retained at zero HP, from zero to one.");
	if (!gEnv->pConsole->GetCVar("pl_lantern_full_range"))
		REGISTER_CVAR2("pl_lantern_full_range", &g_playerLanternFullRange, 14.0f, VF_NULL, "Projector range in metres at full player health.");
	if (!gEnv->pConsole->GetCVar("pl_lantern_full_intensity"))
		REGISTER_CVAR2("pl_lantern_full_intensity", &g_playerLanternFullIntensity, 2.4f, VF_NULL, "Projector diffuse intensity at full player health.");
	// End of Code Modification - Health-Scaled Lantern
	// Code Modification - Contextual Lantern Pulse: Zero preserves the previous aim-plus-melee behavior and avoids pulse-specific gameplay work.
	if (!gEnv->pConsole->GetCVar("pl_lantern_pulse_enabled"))
		REGISTER_CVAR2("pl_lantern_pulse_enabled", &g_playerLanternPulseEnabled, 1, VF_NULL, "Enable contextual light pulse on attack while aiming outside melee range; zero preserves the previous attack path.");
	if (!gEnv->pConsole->GetCVar("pl_lantern_fade_in_time"))
		REGISTER_CVAR2("pl_lantern_fade_in_time", &g_playerLanternFadeInTime, 0.18f, VF_NULL, "Seconds for the held lantern beam to reach its health-scaled power.");
	if (!gEnv->pConsole->GetCVar("pl_lantern_fade_out_time"))
		REGISTER_CVAR2("pl_lantern_fade_out_time", &g_playerLanternFadeOutTime, 0.42f, VF_NULL, "Seconds for the lantern beam to extinguish after aim is released.");
	if (!gEnv->pConsole->GetCVar("pl_lantern_pulse_duration"))
		REGISTER_CVAR2("pl_lantern_pulse_duration", &g_playerLanternPulseDuration, 0.28f, VF_NULL, "Seconds the contextual lantern impact remains active for AI and rendering.");
	if (!gEnv->pConsole->GetCVar("pl_lantern_pulse_cooldown"))
		REGISTER_CVAR2("pl_lantern_pulse_cooldown", &g_playerLanternPulseCooldown, 2.25f, VF_NULL, "Minimum seconds between contextual lantern pulses.");
	if (!gEnv->pConsole->GetCVar("pl_lantern_pulse_range_scale"))
		REGISTER_CVAR2("pl_lantern_pulse_range_scale", &g_playerLanternPulseRangeScale, 1.45f, VF_NULL, "Range multiplier applied only during a lantern pulse.");
	if (!gEnv->pConsole->GetCVar("pl_lantern_pulse_intensity_scale"))
		REGISTER_CVAR2("pl_lantern_pulse_intensity_scale", &g_playerLanternPulseIntensityScale, 1.75f, VF_NULL, "Rendered intensity multiplier applied only during a lantern pulse.");
	// Code Modification - Lantern Health Burden: Runtime controls allow balancing the full HP curve without rebuilding gameplay code.
	if (!gEnv->pConsole->GetCVar("pl_lantern_move_penalty_healthy"))
		REGISTER_CVAR2("pl_lantern_move_penalty_healthy", &g_playerLanternMovePenaltyHealthy, 0.45f, VF_NULL, "Movement penalty while aiming at 95 percent or more health.");
	if (!gEnv->pConsole->GetCVar("pl_lantern_move_penalty_low_health"))
		REGISTER_CVAR2("pl_lantern_move_penalty_low_health", &g_playerLanternMovePenaltyLowHealth, 0.60f, VF_NULL, "Movement penalty while aiming at 20 percent or less health.");
	if (!gEnv->pConsole->GetCVar("pl_lantern_low_health_fade_in_scale"))
		REGISTER_CVAR2("pl_lantern_low_health_fade_in_scale", &g_playerLanternLowHealthFadeInScale, 1.75f, VF_NULL, "Fade-in duration multiplier reached at 20 percent health.");
	if (!gEnv->pConsole->GetCVar("pl_lantern_low_health_pulse_cooldown_scale"))
		REGISTER_CVAR2("pl_lantern_low_health_pulse_cooldown_scale", &g_playerLanternLowHealthPulseCooldownScale, 1.65f, VF_NULL, "Pulse cooldown multiplier reached at 20 percent health.");
	if (!gEnv->pConsole->GetCVar("pl_lantern_low_health_pulse_power_scale"))
		REGISTER_CVAR2("pl_lantern_low_health_pulse_power_scale", &g_playerLanternLowHealthPulsePowerScale, 0.62f, VF_NULL, "Additional pulse power and range scale reached at 20 percent health.");
	if (!gEnv->pConsole->GetCVar("pl_lantern_pulse_health_cost"))
		REGISTER_CVAR2("pl_lantern_pulse_health_cost", &g_playerLanternPulseHealthCost, 1.0f, VF_NULL, "Maximum-health percentage consumed by one pulse; zero disables self-cost.");
	if (!gEnv->pConsole->GetCVar("pl_recovery_prayer_enabled"))
		REGISTER_CVAR2("pl_recovery_prayer_enabled", &g_playerRecoveryPrayerEnabled, 1, VF_NULL, "Enable stationary healing during the recovery animation.");
	// Code Modification - Recovery Prayer Exit Tuning: These values remain editable by console even when the prototype Skill Tree panel is disabled.
	if (!gEnv->pConsole->GetCVar("pl_recovery_prayer_healing_start"))
		REGISTER_CVAR2("pl_recovery_prayer_healing_start", &g_playerRecoveryPrayerHealingStart, 0.50f, VF_NULL, "Normalized visible Prayer Enter progress at which healing and energy consumption begin; playback speed is already accounted for.");
	if (!gEnv->pConsole->GetCVar("pl_recovery_prayer_enter_speed"))
		REGISTER_CVAR2("pl_recovery_prayer_enter_speed", &g_playerRecoveryPrayerEnterPlaybackSpeed, 1.0f, VF_NULL, "Playback-speed multiplier for RecoveryPrayerEnter.");
	if (!gEnv->pConsole->GetCVar("pl_recovery_prayer_leave_speed"))
		REGISTER_CVAR2("pl_recovery_prayer_leave_speed", &g_playerRecoveryPrayerLeavePlaybackSpeed, 1.0f, VF_NULL, "Playback-speed multiplier for RecoveryPrayerLeave.");
	if (!gEnv->pConsole->GetCVar("pl_recovery_prayer_walk_release"))
		REGISTER_CVAR2("pl_recovery_prayer_walk_release", &g_playerRecoveryPrayerWalkRelease, 0.50f, VF_NULL, "Normalized Prayer Leave time that permits walking and blends to Move.");
	if (!gEnv->pConsole->GetCVar("pl_recovery_prayer_sprint_release"))
		REGISTER_CVAR2("pl_recovery_prayer_sprint_release", &g_playerRecoveryPrayerSprintRelease, 0.75f, VF_NULL, "Normalized Prayer Leave time represented by the post-exit sprint lock.");
	if (!gEnv->pConsole->GetCVar("pl_recovery_prayer_exit_initial_speed"))
		REGISTER_CVAR2("pl_recovery_prayer_exit_initial_speed", &g_playerRecoveryPrayerExitInitialSpeed, 0.20f, VF_NULL, "Movement speed fraction granted when Prayer Leave releases walking.");
	if (!gEnv->pConsole->GetCVar("pl_recovery_prayer_exit_speed_fade_time"))
		REGISTER_CVAR2("pl_recovery_prayer_exit_speed_fade_time", &g_playerRecoveryPrayerExitSpeedFadeTime, 0.40f, VF_NULL, "Seconds used to restore movement from the initial exit speed to full speed.");
	// End of Code Modification - Recovery Prayer Exit Tuning
	// End of Code Modification - Lantern Health Burden
	// End of Code Modification - Contextual Lantern Pulse
	if (!gEnv->pConsole->GetCVar("pl_motion_turn_code_yaw_speed"))
		REGISTER_CVAR2("pl_motion_turn_code_yaw_speed", &g_playerMotionTurnCodeYawSpeed, 270.0f, VF_NULL, "Code-driven MotionTurn yaw speed in degrees per second; root-motion fragments ignore this value.");
	if (!gEnv->pConsole->GetCVar("pl_motion_turn_start_angle"))
		REGISTER_CVAR2("pl_motion_turn_start_angle", &g_playerMotionTurnStartAngle, 35.0f, VF_NULL, "Stationary aiming angle in degrees required to start MotionTurn.");
	if (!gEnv->pConsole->GetCVar("pl_motion_turn_stop_angle"))
		REGISTER_CVAR2("pl_motion_turn_stop_angle", &g_playerMotionTurnStopAngle, 5.0f, VF_NULL, "Remaining stationary aiming angle in degrees below which MotionTurn returns to Idle.");
	// Code Modification - Locomotion Set Phase Synchronization: Zero requests an immediate phase-matched switch; larger values retain both combinations only for the requested crossfade.
	if (!gEnv->pConsole->GetCVar("pl_locomotion_set_blend_time"))
		REGISTER_CVAR2("pl_locomotion_set_blend_time", &g_playerLocomotionSetBlendTime, 0.50f, VF_NULL, "Seconds used to crossfade phase-matched Forward/Backward locomotion combinations; zero switches immediately.");
	// End of Code Modification - Locomotion Set Phase Synchronization
	// End of Code Modification - Player Animation Debug
	// End of Code Modification - Player Root Motion
	// End of Code Modification - Player Mannequin Locomotion
	if (!gEnv->pConsole->GetCVar("pl_camera_debug"))
		REGISTER_CVAR2("pl_camera_debug", &g_playerCameraDebug, 0, VF_NULL, "Draw the optional player capsule and camera diagnostics.");
	if (!gEnv->pConsole->GetCVar("pl_camera_collision"))
		REGISTER_CVAR2("pl_camera_collision", &g_playerCameraCollision, 1, VF_NULL, "Enable third-person camera boom sphere sweeps.");
	// Code Modification - Manual Camera Tuning: Keep the existing CVar names for saved console settings.
	if (!gEnv->pConsole->GetCVar("pl_camera_horizon_lock_mode1"))
		REGISTER_CVAR2("pl_camera_horizon_lock_mode1", &g_playerCameraHorizonLockManual, 0, VF_NULL, "Level the pitch of the manual camera.");
	if (!gEnv->pConsole->GetCVar("pl_camera_mode_transition_smoothing"))
		REGISTER_CVAR2("pl_camera_mode_transition_smoothing", &g_playerCameraModeTransitionSmoothing, 0.45f, VF_NULL, "Smoothing in seconds for spline handoff and manual horizon lock.");
	// End of Code Modification - Manual Camera Tuning
	// Code Modification - Camera Collision Response: Both transitions use the same convention: zero is instant and higher values are smoother.
	if (!gEnv->pConsole->GetCVar("pl_camera_collision_in_smoothing"))
		REGISTER_CVAR2("pl_camera_collision_in_smoothing", &g_playerCameraCollisionInSmoothing, 0.8f, VF_NULL, "Smoothing while camera collision pulls the boom in; zero is instant and higher values are smoother.");
	if (!gEnv->pConsole->GetCVar("pl_camera_collision_out_smoothing"))
		REGISTER_CVAR2("pl_camera_collision_out_smoothing", &g_playerCameraCollisionOutSmoothing, 1.5f, VF_NULL, "Smoothing while the boom moves out after collision; zero is instant and higher values are smoother.");
	// End of Code Modification - Camera Collision Response
	// Code Modification - Native Gameplay Tuning: Console values are the supported non-UI runtime tuning path for controller feel and short gameplay timings.
	if (!gEnv->pConsole->GetCVar("pl_camera_nearz"))
		REGISTER_CVAR2("pl_camera_nearz", &g_playerCameraNearZ, 0.01f, VF_NULL, "Camera near plane in meters.");
	// Code Modification - Camera Field of View: The project supplies the familiar GameSDK name when no other loaded module owns it.
	if (!gEnv->pConsole->GetCVar("cl_fov"))
		REGISTER_CVAR2("cl_fov", &g_playerCameraFieldOfView, 60.0f, VF_NULL, "Gameplay camera vertical field of view in degrees, clamped from 45 to 120.");
	// End of Code Modification - Camera Field of View
	if (!gEnv->pConsole->GetCVar("pl_gamepad_move_deadzone"))
		REGISTER_CVAR2("pl_gamepad_move_deadzone", &g_playerGamepadMoveDeadzone, 0.18f, VF_NULL, "Radial left-stick deadzone from zero to 0.95.");
	if (!gEnv->pConsole->GetCVar("pl_gamepad_look_deadzone"))
		REGISTER_CVAR2("pl_gamepad_look_deadzone", &g_playerGamepadLookDeadzone, 0.16f, VF_NULL, "Radial right-stick deadzone from zero to 0.95.");
	if (!gEnv->pConsole->GetCVar("pl_gamepad_look_speed_x"))
		REGISTER_CVAR2("pl_gamepad_look_speed_x", &g_playerGamepadLookHorizontalSpeed, 150.0f, VF_NULL, "Maximum horizontal right-stick camera speed in degrees per second.");
	if (!gEnv->pConsole->GetCVar("pl_gamepad_look_speed_y"))
		REGISTER_CVAR2("pl_gamepad_look_speed_y", &g_playerGamepadLookVerticalSpeed, 110.0f, VF_NULL, "Maximum vertical right-stick camera speed in degrees per second.");
	if (!gEnv->pConsole->GetCVar("pl_gamepad_look_curve"))
		REGISTER_CVAR2("pl_gamepad_look_curve", &g_playerGamepadLookCurve, 1.65f, VF_NULL, "Right-stick radial response exponent; one is linear and higher values improve fine aim.");
	if (!gEnv->pConsole->GetCVar("pl_dash_duration"))
		REGISTER_CVAR2("pl_dash_duration", &g_playerDashDuration, 0.18f, VF_NULL, "Dash movement duration in seconds.");
	if (!gEnv->pConsole->GetCVar("pl_dash_recharge"))
		REGISTER_CVAR2("pl_dash_recharge", &g_playerDashRecharge, 1.5f, VF_NULL, "Independent recharge duration for each dash slot in seconds.");
	// Code Modification - Global Movement Speed: Keep all ordinary entity movement proportionally tunable without changing animation playback or dash displacement.
	if (!gEnv->pConsole->GetCVar("pl_movement_speed_scale"))
		REGISTER_CVAR2("pl_movement_speed_scale", &g_playerMovementSpeedScale, 0.80f, VF_NULL, "Global player movement multiplier; runtime movement clamps it from zero to the authored maximum of 1.1.");
	// End of Code Modification - Global Movement Speed
	// Code Modification - Crouch Movement Speed: Keep crouch speed independently authorable while still respecting the shared global speed and progression multipliers.
	if (!gEnv->pConsole->GetCVar("pl_crouch_speed_multiplier"))
		REGISTER_CVAR2("pl_crouch_speed_multiplier", &g_playerCrouchSpeedMultiplier, 0.30f, VF_NULL, "Crouch movement multiplier relative to ordinary movement; runtime range is zero to 1.5.");
	// End of Code Modification - Crouch Movement Speed
	// Code Modification - Double-Tap Spin Evade: Keep the input timing tunable without coupling it to dash duration or animation assets.
	if (!gEnv->pConsole->GetCVar("pl_evade_double_tap_window"))
		REGISTER_CVAR2("pl_evade_double_tap_window", &g_playerEvadeDoubleTapWindow, 0.30f, VF_NULL, "Maximum seconds between two neutral evade presses to trigger the spin variant.");
	// End of Code Modification - Double-Tap Spin Evade
	// Code Modification - Steep Slope Control: Keep ordinary ramps stable while retaining configurable PE_LIVING sliding on extreme slopes.
	if (!gEnv->pConsole->GetCVar("pl_player_steep_slope_slide"))
		REGISTER_CVAR2("pl_player_steep_slope_slide", &g_playerSteepSlopeSlide, 0, VF_NULL, "Enable automatic PE_LIVING sliding/falling on steep slopes; applied on player revive.");
	if (!gEnv->pConsole->GetCVar("pl_player_steep_slope_angle"))
		REGISTER_CVAR2("pl_player_steep_slope_angle", &g_playerSteepSlopeAngle, 70.0f, VF_NULL, "Minimum angle in degrees for automatic PE_LIVING slide/fall; applied on player revive.");
	// End of Code Modification - Steep Slope Control
	if (!gEnv->pConsole->GetCVar("pl_gamepad_rumble"))
		REGISTER_CVAR2("pl_gamepad_rumble", &g_playerGamepadRumble, 1, VF_NULL, "Enable native gamepad rumble feedback for player actions.");
	// Code Modification - Player Foot IK: Runtime disable releases PoseAligner ownership and stops its ground-contact queries.
	if (!gEnv->pConsole->GetCVar("pl_foot_ik"))
		REGISTER_CVAR2("pl_foot_ik", &g_playerFootIK, 1, VF_NULL, "Enable PoseAligner foot IK and pelvis ground alignment; zero disables its physics raycasts and pose modifiers.");
	// Code Modification - Ramp Ground Contact Hysteresis: Zero retains the original raw PE_LIVING grounded state for comparison.
	if (!gEnv->pConsole->GetCVar("pl_ground_contact_grace"))
		REGISTER_CVAR2("pl_ground_contact_grace", &g_playerGroundContactGrace, 0.12f, VF_NULL, "Seconds that preserve grounded animation across brief PE_LIVING contact gaps on ramps; zero uses raw bFlying state.");
	// End of Code Modification - Ramp Ground Contact Hysteresis
	// End of Code Modification - Player Foot IK
	// End of Code Modification - Native Gameplay Tuning
	// End of Code Modification - NieR Camera
	}
	// End of Code Modification - Player Refactor

}
