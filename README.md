# Двор 01 — Android visual prototype

Original offline Russian neighborhood, Android ARM64. Native C++20 simulation and collision queries via Jolt Physics, Recast walkability grid scaffold, Filament 1.66.0 on OpenGL ES (Android Java platform bridge); no Godot, Unity or web view.

## Build
Public GitHub Actions workflow builds a signed Android debug APK, uploads an artifact and publishes a prerelease. No paid services or game server required. Assets are generated and included in the APK at build time. For a local Android SDK environment: `python3 tools/build_scene.py`, then `gradle :app:assembleDebug`.

## Controls
Landscape. Left thumb controls movement relative to camera (right = right). Drag the right side to look around. Camera button switches first / third person. Sprint button increases speed. Walk to the silver sedan on the right, tap СЕСТЬ, then use steering, gas and brake buttons; stop before exiting. Speed and fuel are displayed. Vehicle physics are simplified collision queries, not a full damage or traffic simulation.

## Assets
Original procedural urban geometry and character placeholder. Optional CC0 asphalt, concrete and grass textures and street props automatically pulled from Poly Haven at build time. See generated credits. All downloaded files are embedded, no app network requests. Future replacement with higher-fidelity licensed models is planned.

Optional animated Microsoft Rocketbox character, MIT license, converted by Rohit Biradar, embedded only after validation. The original generic cars are deliberately unbranded. No police or other NPC behavior is implemented yet. This is a new visual prototype, not a recreation of another game.
