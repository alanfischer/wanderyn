# Wanderyn Port Plan

## Executive Summary

Wanderyn is a 3D adventure game originally built for a VR chamber using the Toadlet engine. This plan outlines porting it to a modern desktop engine while preserving all original resources.

---

## Current Progress

**Phase 1: Resource Viewing - COMPLETE**

All original game assets have been successfully converted and can be viewed in Godot 4:

| Asset Type | Status | Details |
|------------|--------|---------|
| **Models** | ✅ Complete | 28 XMSH meshes → glTF with skeletal animations |
| **Sprites** | ✅ Complete | 18 sprite sequences → Godot SpriteFrames |
| **BSP Maps** | ✅ Complete | 3 maps with WAD textures embedded |
| **Terrain** | ✅ Complete | Heightmap mesh with blended detail texture |
| **Audio** | ✅ Complete | 76 OGG files (music, sounds, voices) |
| **Textures** | ✅ Complete | All BMP textures copied |

**Tools Created:**
- `tools/xmsh_to_gltf.py` - Converts Toadlet XMSH meshes to glTF with animations
- `tools/sprite_to_godot.py` - Converts sprite descriptors to Godot SpriteFrames
- `tools/bsp_to_gltf.py` - Converts BSP30 maps with WAD texture extraction
- `tools/terrain_to_gltf.py` - Converts heightmap terrain with detail blending
- `tools/convert_all.py` - Master conversion script

**Known Fixes Applied:**
- Skeletal mesh bone hierarchy indexing
- Animation track index detection for buggy XMSH files (darkling)
- Scale animation removal for cleaner playback

---

## Resource Inventory

| Resource Type | Format | Count | Notes |
|--------------|--------|-------|-------|
| **Maps** | BSP30 (Half-Life) | 3 | island.bsp, cathedral.bsp, cathedralNostep.bsp |
| **Models** | .xmsh (Toadlet XML mesh) | ~150 files | Skeletal meshes with animations (.smd source) |
| **Sprites** | .txt descriptor + BMP frames | ~150 files | Particle effects, sky elements |
| **Textures** | BMP | 23 | UI screens, materials |
| **Terrain** | BMP heightmaps | 5 | Height + detail textures |
| **Music** | OGG | 12 | Background tracks |
| **Voices** | OGG | 15 | Character dialogue |
| **Sound FX** | OGG | 50+ | Combat, ambient, UI |

## Engine Choice: Godot 4

**Recommended engine: Godot 4**

### Reasons:
1. **BSP Support** - Godot has community plugins for BSP import (Qodot for Quake/Half-Life maps)
2. **Native Formats** - Supports OGG audio, BMP/PNG textures natively
3. **Terrain System** - Built-in heightmap terrain support
4. **Modern & Active** - Well-maintained, great documentation, cross-platform
5. **GDScript + C#** - Easy to port game logic, optional C++ via GDExtension
6. **Open Source** - No licensing issues
7. **Desktop First** - Excellent desktop support without VR complexity

### What Needs Custom Work:
1. **XMSH Mesh Converter** - Convert Toadlet XML mesh to glTF/Godot format
2. **Sprite Converter** - Convert sprite sheets to Godot AnimatedSprite3D
3. **BSP Integration** - Use Qodot or similar for map import

---

## Phase 1: Resource Viewing (First Milestone)

Goal: View all wandern resources in Godot without gameplay.

### 1.1 Project Setup
- Create new Godot 4 project
- Set up folder structure mirroring wandern/data
- Configure project settings for 3D first-person view

### 1.2 Texture Import (Easiest)
- Copy BMP textures directly (Godot reads BMP)
- Or batch convert to PNG for smaller size
- Test: View all textures in Godot inspector

### 1.3 Audio Import (Easy)
- Copy OGG files directly (Godot native support)
- Set up AudioStreamPlayer nodes for testing
- Test: Play all music, voices, and sound effects

### 1.4 Terrain Import (Medium)
- Import heightmap BMPs as Image resources
- Create Godot Terrain3D or use heightmap mesh
- Apply detail textures
- Test: Walk around terrain

### 1.5 XMSH Mesh Converter (Complex)
Create a Python converter tool: `xmsh_to_gltf.py`

**XMSH Format Analysis:**
- XML-based mesh format from Toadlet
- Contains: vertices, indices, materials, skeleton bones, animation sequences
- Source files (.ms3d, .smd) also available as fallback

**Converter Tasks:**
1. Parse XMSH XML structure
2. Extract vertex data (position, normal, UV, bone weights)
3. Extract skeleton hierarchy
4. Extract animation sequences
5. Export as glTF 2.0 (Godot's preferred format)

**Fallback Option:**
- Use Milkshape 3D or Blender to batch convert .ms3d/.smd source files
- Many .smd files exist in Models/ directories

### 1.6 Sprite Converter (Medium)
Create converter: `sprite_to_sheet.py`

**Wandern Sprite Format:**
```
# Example sprite descriptor (txt file)
frame: smoke1.bmp
frame: smoke2.bmp
...
fps: 15
loop: true
```

**Converter Tasks:**
1. Parse .txt descriptors
2. Load BMP frame sequence
3. Generate sprite sheet (combined image)
4. Generate Godot SpriteFrames resource (.tres)

### 1.7 BSP Map Import (Complex)
**Option A: Qodot Plugin**
- Install Qodot addon for Godot
- Configure for Half-Life BSP30 format
- Import island.bsp, cathedral.bsp

**Option B: Custom BSP Converter**
- Write Python tool to extract BSP geometry
- Export as glTF scenes with embedded textures
- Handle lightmaps as secondary UV layer

**WAD Texture Extraction:**
- BSP maps reference .wad texture files
- Extract textures from wandern or Half-Life WAD files
- Or use embedded textures from BSP

### 1.8 Resource Viewer Scene
Create a simple viewer application:
- Model viewer: Load any .glb, rotate/zoom camera
- Sprite viewer: Play sprite animations
- Map viewer: Walk through BSP levels
- Audio player: Play any track
- Menu to switch between resources

---

## Phase 2: Core Systems Port

### 2.1 Player Controller
- First-person camera (replacing VR head tracking)
- WASD movement + mouse look
- Item pickup/drop/use system
- Replace `gWorldHeadTransformation` with camera transform
- Replace `gWorldWandTransformation` with raycast from camera center

### 2.2 Entity System
Port `TadpoleEntity` hierarchy to Godot nodes:
- `TadpoleEntity` → `CharacterBody3D` or `Node3D`
- `Creature` → Custom class with health, actions, targeting
- `Player` → Extends Creature with inventory
- `Item` → Area3D with collision for pickup

### 2.3 Animation System
Port `AnimationAction` to Godot AnimationPlayer:
- Fade in/out → AnimationPlayer blend
- Timed callbacks → AnimationPlayer method tracks
- Multiple controllers → AnimationTree with blend nodes

### 2.4 Story System
Port `Story` singleton:
- State machine with 37+ states
- Entity registry by name
- StoryPoints as marker nodes
- Dialogue sequence management

### 2.5 Audio System
- Positional audio via AudioStreamPlayer3D
- Music via AudioStreamPlayer
- Voice playback with dialogue system

---

## Phase 3: Creature & AI Port

### 3.1 Base Creature AI
Port `Creature::think()` and `Creature::update()`:
- NavigationAgent3D for pathfinding
- State machine for behavior
- Target tracking
- Attack/damage system

### 3.2 Individual Creatures
| Creature | Key Behaviors |
|----------|---------------|
| Soldier (Bob, Jeff, Fred) | Dialogue, sword combat, eye tracking |
| Darkling | Rolling attack, meteor throw |
| Golem | Rock throw, roar, boss mechanics |
| Frog | Hop movement, idle |

### 3.3 Items
| Item | Functionality |
|------|---------------|
| Sword | Melee attack with AoE |
| Oar | Melee + boat interaction |
| Crossbow | Projectile weapon |
| Lifeboat | Interactive object |

---

## Phase 4: Level Integration

### 4.1 Level 1 - Island
- BSP: island.bsp
- Terrain overlay
- Sky system (sun/moon cycle, clouds, stars)
- Water plane with animated texture
- NPCs: Bob, Jeff, Fred soldiers
- Ambient: Frogs, butterflies, birds
- Music: Lord of the Rings theme

### 4.2 Level 2 - Cathedral
- BSP: cathedralNostep.bsp
- Golem boss fight
- Portal mechanics
- Music transitions

### 4.3 Dynamic Sky
Port `Sky` class:
- Sun/moon positioning based on time
- Cloud generation (Perlin noise)
- Star sprites
- Sky color interpolation

---

## Converter Tool Specifications

### xmsh_to_gltf.py

```python
# Input: wandern/data/Models/*/model.xmsh
# Output: godot_project/models/*/model.glb

Features:
- Parse XMSH XML
- Extract mesh geometry (positions, normals, UVs, indices)
- Extract materials (texture references, colors)
- Extract skeleton bone hierarchy
- Extract animation sequences from .smd files
- Output glTF 2.0 binary (.glb)
```

### sprite_to_godot.py

```python
# Input: wandern/data/Sprites/*/descriptor.txt + *.bmp
# Output: godot_project/sprites/*/*.tres + sheet.png

Features:
- Parse sprite descriptor txt files
- Load BMP frames
- Generate sprite sheet image
- Generate Godot SpriteFrames resource
```

### bsp_to_gltf.py (if not using Qodot)

```python
# Input: wandern/data/Maps/*.bsp
# Output: godot_project/maps/*.glb + textures/

Features:
- Parse BSP30 structure
- Extract brush geometry
- Extract lightmaps
- Extract or reference textures from WAD
- Export as glTF scene
```

---

## File Structure for Godot Project

```
wandern-godot/
├── project.godot
├── tools/                    # Converter scripts
│   ├── xmsh_to_gltf.py
│   ├── sprite_to_godot.py
│   └── requirements.txt
├── assets/
│   ├── models/              # Converted from XMSH
│   ├── sprites/             # Converted sprite sheets
│   ├── maps/                # Imported BSP
│   ├── textures/            # Copied/converted BMP
│   ├── terrain/             # Heightmaps
│   ├── music/               # OGG files (direct copy)
│   ├── sounds/              # OGG files (direct copy)
│   └── voices/              # OGG files (direct copy)
├── scenes/
│   ├── main.tscn
│   ├── player/
│   ├── creatures/
│   ├── items/
│   └── levels/
├── scripts/
│   ├── player.gd
│   ├── creature.gd
│   ├── story.gd
│   └── ...
└── addons/
    └── qodot/               # BSP import plugin
```

---

## Implementation Order

### Phase 1 - Resource Viewing (COMPLETE)
1. [x] Create Godot 4 project - `wanderyn-godot/`
2. [x] Copy audio files (OGG) - 14 music, 48 sounds, 14 voices
3. [x] Copy texture files (BMP) - all textures copied
4. [x] Write XMSH converter tool - `tools/xmsh_to_gltf.py`
5. [x] Convert all models to glTF - 28 models with skeletal animations
6. [x] Write sprite converter tool - `tools/sprite_to_godot.py`
7. [x] Convert all sprites - 18 sprite sequences
8. [x] Write BSP converter with textures - `tools/bsp_to_gltf.py` (custom, not Qodot)
9. [x] Convert BSP maps with WAD textures - 3 maps (island, cathedral, cathedralNostep)
10. [x] Write terrain converter - `tools/terrain_to_gltf.py`
11. [x] Convert terrain with detail texture blending - terrain.glb
12. [x] Create resource viewer scene - `scenes/main.tscn`

### Phase 2 - Core Systems (NEXT)
13. [ ] Implement player controller (first-person WASD + mouse look)
14. [ ] Port entity system (Node3D-based hierarchy)
15. [ ] Port story state machine
16. [ ] Implement basic NPC dialogue system

### Phase 3 - Creatures & Items
17. [ ] Port creature AI base class
18. [ ] Implement Soldier NPCs (Bob, Jeff, Fred)
19. [ ] Implement Darkling enemy
20. [ ] Implement Golem boss
21. [ ] Implement items (sword, crossbow, oar)

### Phase 4 - Level Integration
22. [ ] Integrate island level with terrain + BSP
23. [ ] Implement sky system (sun/moon, clouds, stars)
24. [ ] Implement water plane
25. [ ] Integrate cathedral level
26. [ ] Final polish and testing

---

## Risk Assessment

| Risk | Mitigation |
|------|------------|
| XMSH format too complex | Use .ms3d/.smd source files instead |
| BSP textures missing | Extract from WAD or recreate |
| Animation timing differs | Adjust in Godot AnimationPlayer |
| Skeleton binding issues | Manual rigging cleanup in Blender |
| Performance on desktop | Godot has good optimization options |

---

## Alternatives Considered

| Engine | Pros | Cons |
|--------|------|------|
| **Godot 4** | BSP plugins, native OGG, open source | Need mesh converter |
| Unity | Broad format support | Heavier, licensing concerns |
| Three.js | Web-based, runs anywhere | Need all custom loaders |
| Bevy | Modern ECS, Rust | Need all custom loaders |
| Update Toadlet | All loaders exist | Old codebase, hard to build |

**Recommendation: Godot 4** offers the best balance of existing format support and modern development experience.

---

## Next Steps

**Phase 1 Complete!** All resources viewable in Godot.

**Next: Phase 2 - Core Systems**

1. **Player Controller** - First-person movement with WASD + mouse look
   - Create CharacterBody3D with camera
   - Implement collision and gravity
   - Add interaction raycast (replacing VR wand)

2. **Entity Base System** - Port TadpoleEntity hierarchy
   - Create base Entity class with health, transform
   - Create Creature class with AI state machine
   - Create Item class with pickup/use mechanics

3. **Story System** - Port the Story singleton
   - State machine with ~37 story states
   - Entity registry for named lookups
   - StoryPoint markers in levels
   - Dialogue trigger system

4. **Level Scene Setup** - Combine assets into playable level
   - Place terrain + BSP together for island
   - Add spawn points
   - Test walking around the environment
