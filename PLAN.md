# Wanderyn Godot Port

Porting the original Wanderyn VR chamber game from toadlet engine to Godot 4.

## Current Status

### Completed

**Phase 1: Asset Conversion**
- XMSH mesh converter (`tools/xmsh_to_gltf.py`)
- BSP30 map converter (`tools/bsp_to_gltf.py`) with textures, entity extraction
- Terrain heightmap converter (`tools/terrain_to_gltf.py`) with detail texture blending
- Sprite converter (`tools/sprite_to_godot.py`)
- Master conversion script (`tools/convert_all.py`)

**Phase 2: Level Scenes**
- Island level (`scenes/levels/island.tscn`) - working with terrain, BSP, water, sky
- Cathedral level (`scenes/levels/cathedral.tscn`) - basic setup with BSP

**Phase 3: Player Controller**
- First-person CharacterBody3D player (`scripts/player.gd`)
- WASD movement, mouse look, jump, sprint
- Fly mode (F key) for debugging
- Player scene (`scenes/player.tscn`) with capsule collision

**Phase 4: Environment**
- Sky system with day/night cycle (`scripts/sky.gd`)
- Water with animated waves (`scripts/water.gd`)
- Runtime mesh collision generation (`scripts/mesh_collider.gd`)

### Scale Configuration

These values work correctly together:

| Asset | Scale | Notes |
|-------|-------|-------|
| BSP maps | 0.025 | Converts HL inches to meters, player feels correct size |
| Terrain | 1.6 | Units per pixel, matches BSP width (~203 units) |
| Terrain height | 10.0 | Height multiplier for visible hills |
| Terrain Y offset | -6 | In scene, aligns with BSP floor |
| Water level | -6.0 | Matches terrain base |
| Water waves | 0.1 amplitude, 0.2 frequency | Subtle effect |

### Key Files

```
scenes/
  levels/
    island.tscn      # Main outdoor level
    cathedral.tscn   # Indoor level
  player.tscn        # Player prefab

scripts/
  player.gd          # First-person controller
  mesh_collider.gd   # Runtime collision from glTF meshes
  water.gd           # Animated water plane
  sky.gd             # Day/night sky system
  level_loader.gd    # Entity spawning (not currently used)

tools/
  bsp_to_gltf.py     # BSP30 -> glTF with --scale 0.025
  terrain_to_gltf.py # Heightmap -> glTF with --scale 1.6 --height-scale 10.0
  convert_all.py     # Batch converter

assets/models/maps/
  island.glb              # Converted BSP
  island.entities.json    # Extracted entities with spawn points
  terrain.glb             # Converted terrain
  cathedralNostep.glb     # Cathedral BSP
```

### Terrain Conversion Command

```bash
python3 terrain_to_gltf.py \
  /path/to/wanderyn/data/Terrain/terrainForMap.bmp \
  /path/to/wanderyn-godot/assets/models/maps/terrain.glb \
  --texture /path/to/wanderyn/data/Terrain/texture256.bmp \
  --detail /path/to/wanderyn/data/Terrain/detail.bmp \
  --scale 1.6 --height-scale 10.0 --detail-scale 16
```

### BSP Conversion Command

```bash
python3 bsp_to_gltf.py \
  /path/to/wanderyn/data/Maps/island.bsp \
  /path/to/wanderyn-godot/assets/models/maps/island.glb \
  --wad /path/to/wanderyn/data/Maps/textures.wad \
  --scale 0.025
```

## Next Steps

### Priority
1. **Entity spawning** - Use `island.entities.json` to spawn player at `info_player_start`
2. **Level transitions** - Load cathedral when reaching exit trigger
3. **Creature/NPC spawning** - Instantiate monsters from entity data

### Future
- Import character models (soldier, darkling, golem, etc.)
- Combat system
- Inventory/items
- Story triggers and dialogue
- Sound/music playback
- VR support (original was a VR game)

## Notes

- Original data lives in `../wanderyn/data/`
- Use `terrainForMap.bmp` (128x128) not `terrain256.bmp` for heightmap
- BSP coordinate system is Z-up, Godot is Y-up - converter handles this
- Entity origins are converted: `(x, y, z) -> (x * scale, z * scale, -y * scale)`
