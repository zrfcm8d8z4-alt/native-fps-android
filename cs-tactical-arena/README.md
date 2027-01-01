# CS Tactical Arena

Offline 3D Android tactical arena prototype built with Godot 4.8 stable and matching export templates. Original scene geometry and articulated characters are generated in GDScript. Original PBR textures are included in assets/materials.

Version 1.2 uses Android user-landscape orientation, allowing 180-degree rotation when device auto-rotate is enabled. The APK manifest is checked in CI.

## Play

Choose CT or T, 0–10 bots and difficulty in the main menu. On Android use the left joystick, drag on the right to look, and use the on-screen buttons. Hold RUN or crouch to move accordingly. The pause button opens settings and the main menu. Tap the minimap to expand or close it. On desktop, press M to toggle the full map. Settings include render scale, shadows, FPS cap, camera sensitivity, game volume, and minimap size and rotation.

Desktop controls are WASD, mouse, left click, Space, Shift, Ctrl, R, Q and Escape.

Rounds last up to 120 seconds. The first team to five wins the match. Bots navigate a grid around obstacles and can seek cover after a short burst.

## Build

Open project.godot in Godot 4.8 stable. Install the matching Android export templates and configure the Android SDK and Java SDK in Editor Settings. Export using the Android preset. The GitHub Actions workflow installs the required tools, runs the headless smoke test, exports an ARM64 debug APK and uploads separate APK and source artifacts.

The CI debug key is generated for each build. Android may require uninstalling an older debug build before installing a newer one. A persistent signing key is needed for seamless updates.

Pixel 6a is the intended target. The 60 FPS cap is configured, but device performance has not been measured. The map is an original layout inspired by desert tactical arenas. Character animation and weapon presentation are procedural prototypes.

## Map and visuals in 1.2

The playable area was rebuilt around Long, Short/Catwalk, Mid and the upper/lower tunnel routes. It includes a raised A area, a lowered Pit, B doors and a framed B window. Terrain collision, the navigation grid and the minimap are generated from the same layout. Stone arches, façades, tunnel roofs and cover are batched by material and spatial sector.

The surface shader uses original tileable color, normal and roughness textures for stone, sand, concrete, wood and metal. The effect shader is used for impact marks and first-person flashes. Character joints animate from movement speed, ground state, crouching, hits and death. Fabric textures are included.

Layout reference: https://laterotate.com/en/maps/dust2 and https://estnn.com/all-popular-dust-2-callouts-in-cs2/ . This is a compact interpretation. Distances, elevations, building silhouettes, door shapes, cover and many smaller positions differ from the original CS2 map. There is no imported Valve map or character model.

The headless checks cover seven routes, terrain collision, bot movement, a ten-bot match and shader uniforms. These checks do not verify the rendered appearance or GPU performance on a Pixel 6a. The character rig uses procedural joint motion rather than motion-capture animation.
