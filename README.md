# Fukouna Shoujo Camera and Player Movement

C++ source for the player camera and locomotion in Fukouna Shoujo. Camera controls support mouse and gamepad, first- and third-person views, soft lock, sphere-sweep boom collision, and level-authored splines. Spline handoffs keep the horizontal movement direction aligned with the rendered view.

## Source layout

| System | Files |
| --- | --- |
| Camera, control bindings, and camera-relative movement | [PlayerCamera.cpp](Code/Components/Player/PlayerCamera.cpp), [PlayerInput.cpp](Code/Components/Player/PlayerInput.cpp), and [PlayerMovement.cpp](Code/Components/Player/PlayerMovement.cpp) |
| Physics and locomotion | [PlayerMovement.cpp](Code/Components/Player/PlayerMovement.cpp) and [PlayerCollisionQueries.cpp](Code/Components/Player/PlayerCollisionQueries.cpp) |
| MotionTurn, Move2Idle, AimPose, and root motion | [PlayerAnimation.cpp](Code/Components/Player/PlayerAnimation.cpp), [PlayerMannequinProfile.cpp](Code/Components/Player/PlayerMannequinProfile.cpp), and [PlayerProceduralClipMovementMode.cpp](Code/Components/Player/PlayerProceduralClipMovementMode.cpp) |
| Runtime spline and endpoint triggers | [CameraSpline](Code/Components/CameraSpline) |

This export omits the F1 Movement Follow mode, its raycast avoidance sensors, the game's AI modules, and the HUD and custom Sandbox spline interface. Target selection and player collision retain their own physics queries. Optional world-space debug geometry remains available through console variables.

## Integration

Use a compatible copy of Fukouna Shoujo with its original animation assets, including blend spaces, Mannequin definitions, skeletons, and levels. The sources use the game's precompiled header and shared gameplay contracts for targeting, movement constraints, progression, and spawning. The original project manifest names `engine-5.7.2`. Its CMake build is configured for the local `CRYENGINE-5.5.2` fork.

1. Apply [integration.patch](integration.patch) from the game copy's root with `git apply --ignore-space-change <export-path>/integration.patch`. Use the same command with `--check` first. The patch updates the source lists and preserves camera pose loading from legacy saves.
2. On the original game's root CMake route, remove the final `Camera Spline Editor` block that defines, installs, and adds a dependency on the custom Sandbox plugin. Keep the runtime spline component and the game's `UpdateBeforeFinalizeCamera()` callback, which calls `CameraSplineRuntime::UpdateBeforeFinalizeCamera()`.
3. Overlay the exported `Code` directory onto the game copy and build the `Game` target in Profile.
