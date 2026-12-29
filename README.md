# Двор 01 — Android visual prototype

Original offline Russian neighborhood, Android ARM64. Native C++20 simulation and collision queries via Jolt Physics, Recast walkability grid scaffold, Filament 1.56.0 on Vulkan (Android Java platform bridge); no Godot, Unity or web view.

## Build
Public GitHub Actions workflow builds a signed Android debug APK, uploads an artifact and publishes a prerelease. No paid services or game server required. Assets are generated and included in the APK at build time. For a local Android SDK environment: `python3 tools/build_scene.py`, then `gradle :app:assembleDebug`.

## Controls
Landscape. Left thumb controls movement relative to camera (right = right). Drag the right side to look around. Camera button switches first / third person. Sprint button increases speed. The visual test is a walking sandbox, not yet a full driving or police simulation.

## Assets
Original procedural urban geometry and character placeholder. Optional CC0 asphalt, concrete and grass textures and street props automatically pulled from Poly Haven at build time. See generated credits. All downloaded files are embedded, no app network requests. Future replacement with higher-fidelity licensed models is planned.

Additional optional game-ready models (CC0, bundled offline only if the build-time download is available): Innerscene / MakeHuman animated civilian and two original unbranded sedans with interiors. See credits in settings. Vehicles remain parked in this prototype. The procedural models are fallbacks rather than promises of photographic realism.
