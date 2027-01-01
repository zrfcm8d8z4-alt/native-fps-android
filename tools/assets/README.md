# Bundled scene assets

The build embeds these CC0 assets. No download is needed for the models or surface maps.

- `sedan.glb.gz`: Family Sedan v1 LOD1, https://tevy.dev/models/family-sedan — CC0 1.0.
- `player.glb.gz`: Casual Walker v1 LOD1, https://tevy.dev/models/casual-walker — CC0 1.0. Converted to a static pose.
- `inspector.glb.gz`: Traffic Police Officer, https://mint.gg/free-3d-models/traffic-police-officer — CC0 1.0. Converted to a static mesh.
- `surfaces.zip`: Poly Haven CC0 PBR maps for asphalt_02, concrete_wall_001, brick_wall_001 and grass_path_2. Source pages are at https://polyhaven.com/a/ followed by the asset name. Maps were resized to 768 px.

The sedan and walker were decompressed and their KTX2 textures converted to PNG. The human meshes were baked in Blender. The car is recolored per instance by the scene generator. Original source checksums:

- Sedan LOD1: 888340c9d14c2076639f40a339c4fe10913bd6afa5897538cdb6f6d58c314681
- Casual Walker LOD1: ed578eebe688843f684391719158a08bf454665fd63f16df6b4745a57cffda9f
- Traffic Police Officer: c94e99e751fe70b6130a90111206765a6f6a110e424e75a2c9c19ea796811438

- `player-cycle.glb.gz`: eight baked walk-cycle frames and an idle pose derived from Casual Walker v1. The source walk animation and model are CC0. Vertex poses were baked in Blender so the Android runtime does not need skinning for these actors.

## Character motion

`kinemiq.zip` contains the KinemIQ Free Animation Pack, derived from
Quaternius Universal Animation Library and distributed under CC0 1.0.
Source: https://kinemiq.app/free-game-animations/
License: https://creativecommons.org/publicdomain/zero/1.0/
The build retargets selected clips onto the existing character meshes.
