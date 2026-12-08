#!/usr/bin/env python3
"""
Master Asset Conversion Script for Wanderyn

Converts all wanderyn assets to Godot-compatible formats:
- XMSH meshes -> glTF (.glb)
- BSP maps and their WADs, copied for goldsrc-godot's importer to import in the editor
- Terrain heightmap -> glTF (.glb) mesh
- Copies audio, textures, voices

Usage:
    python convert_all.py                    # Convert everything
    python convert_all.py --only meshes      # Convert only meshes
    python convert_all.py --only maps        # Copy only BSP maps and WADs
    python convert_all.py --only terrain     # Convert only terrain
    python convert_all.py --only audio       # Copy only audio files
"""

import sys
import argparse
import shutil
from pathlib import Path

# Import converters
from xmsh_to_gltf import convert_batch as convert_meshes_batch
from terrain_to_gltf import create_terrain_gltf


# ============================================================
# Configuration - edit these if conversion parameters change
# ============================================================

TERRAIN_HEIGHTMAP = "terrainForMap.bmp"
TERRAIN_TEXTURE = "texture256.bmp"  # what the original loaded
TERRAIN_DETAIL = "detail.bmp"
TERRAIN_SCALE = 1.6
TERRAIN_HEIGHT_SCALE = 4.0



def resolve_paths(args):
    """Resolve source and destination paths."""
    script_dir = Path(__file__).parent
    wanderyn_data = Path(args.data_dir).resolve() if args.data_dir else (script_dir.parent.parent / "wanderyn" / "data").resolve()
    godot_assets = Path(args.assets_dir).resolve() if args.assets_dir else (script_dir.parent / "assets").resolve()
    return wanderyn_data, godot_assets


def copy_files(src_dir: Path, dst_dir: Path, pattern: str, description: str):
    """Copy files matching a pattern from src to dst."""
    dst_dir.mkdir(parents=True, exist_ok=True)
    files = list(src_dir.glob(pattern))
    if not files:
        return
    print(f"  {description}: {len(files)} files")
    for f in files:
        dst = dst_dir / f.name
        if not dst.exists() or f.stat().st_mtime > dst.stat().st_mtime:
            shutil.copy2(f, dst)


def section(title: str):
    print(f"\n{'='*60}")
    print(title)
    print('='*60)


# ============================================================
# Conversion steps
# ============================================================

def do_meshes(wanderyn_data: Path, godot_assets: Path):
    """Convert XMSH meshes to glTF."""
    section("CONVERTING MESHES (XMSH -> glTF)")
    models_src = wanderyn_data / "Models"
    models_dst = godot_assets / "models"
    textures_dir = wanderyn_data / "Textures"

    if not models_src.exists():
        print(f"  Models directory not found: {models_src}")
        return

    # The batch converter checks model folder first, then extra texture dir
    convert_meshes_batch(models_src, models_dst, texture_dir=textures_dir)


def do_maps(wanderyn_data: Path, godot_assets: Path):
    """Copy BSP maps and their WADs; goldsrc-godot imports them (options in each .bsp.import)."""
    section("COPYING MAPS")
    src = wanderyn_data / "Maps"
    dst = godot_assets / "maps"
    if src.exists():
        copy_files(src, dst, "*.bsp", "Maps (BSP)")
        copy_files(src, dst, "*.wad", "Textures (WAD)")
    else:
        print(f"  Maps directory not found: {src}")


def do_terrain(wanderyn_data: Path, godot_assets: Path):
    """Convert terrain heightmap to glTF mesh."""
    section("CONVERTING TERRAIN (Heightmap -> glTF)")
    terrain_src = wanderyn_data / "Terrain"
    terrain_dst = godot_assets / "models" / "maps"

    if not terrain_src.exists():
        print(f"  Terrain directory not found: {terrain_src}")
        return

    terrain_dst.mkdir(parents=True, exist_ok=True)

    heightmap = terrain_src / TERRAIN_HEIGHTMAP
    texture = terrain_src / TERRAIN_TEXTURE
    detail = terrain_src / TERRAIN_DETAIL
    output = terrain_dst / "terrain.glb"

    if not heightmap.exists():
        print(f"  Heightmap not found: {heightmap}")
        return

    kwargs = {}
    if texture.exists():
        kwargs['texture_path'] = texture
    if detail.exists():
        kwargs['detail_path'] = detail

    create_terrain_gltf(
        heightmap_path=heightmap,
        output_path=output,
        scale=TERRAIN_SCALE,
        height_scale=TERRAIN_HEIGHT_SCALE,
        **kwargs
    )


def do_audio(wanderyn_data: Path, godot_assets: Path):
    """Copy music, sounds, and voice files."""
    section("COPYING AUDIO")

    # The game plays only the quiet mono take of each piece: it is copied without the
    # "SoftMono" in its name, and the full and Soft takes are left out.
    src = wanderyn_data / "Music"
    if src.exists():
        dst = godot_assets / "music"
        dst.mkdir(parents=True, exist_ok=True)
        takes = sorted(src.glob("*SoftMono.ogg"))
        for f in takes:
            shutil.copy2(f, dst / f.name.replace("SoftMono", ""))
        print(f"  Music (OGG): {len(takes)} files")
    else:
        print(f"  Music directory not found: {src}")

    for folder, dst_name in [("Sounds", "sounds"), ("Voices", "voices")]:
        src = wanderyn_data / folder
        dst = godot_assets / dst_name
        if src.exists():
            copy_files(src, dst, "*.ogg", f"{folder} (OGG)")
            copy_files(src, dst, "*.wav", f"{folder} (WAV)")
        else:
            print(f"  {folder} directory not found: {src}")


def do_textures(wanderyn_data: Path, godot_assets: Path):
    """Copy global textures."""
    section("COPYING TEXTURES")
    src = wanderyn_data / "Textures"
    dst = godot_assets / "textures"
    if src.exists():
        copy_files(src, dst, "*.bmp", "Textures (BMP)")
        copy_files(src, dst, "*.png", "Textures (PNG)")
    else:
        print(f"  Textures directory not found: {src}")


# ============================================================
# Main
# ============================================================

STEPS = {
    'meshes': do_meshes,
    'maps': do_maps,
    'terrain': do_terrain,
    'audio': do_audio,
    'textures': do_textures,
}

ALL_STEPS = ['meshes', 'maps', 'terrain', 'audio', 'textures']


def main():
    parser = argparse.ArgumentParser(description='Convert all Wanderyn assets to Godot format')
    parser.add_argument('--data-dir', help='Path to wanderyn/data directory')
    parser.add_argument('--assets-dir', help='Path to Godot assets directory')
    parser.add_argument('--only', nargs='+', choices=ALL_STEPS,
                        help='Only run specific conversion steps')

    args = parser.parse_args()
    wanderyn_data, godot_assets = resolve_paths(args)

    print(f"Wanderyn data: {wanderyn_data}")
    print(f"Godot assets:  {godot_assets}")

    if not wanderyn_data.exists():
        print(f"Error: Wanderyn data directory not found: {wanderyn_data}")
        sys.exit(1)

    godot_assets.mkdir(parents=True, exist_ok=True)

    steps = args.only or ALL_STEPS
    for step in steps:
        STEPS[step](wanderyn_data, godot_assets)

    section("CONVERSION COMPLETE")
    print(f"\nAssets written to: {godot_assets}")


if __name__ == '__main__':
    main()
