#!/usr/bin/env python3
"""
Sprite Converter for Wandern

Converts Toadlet sprite sequences (txt descriptor + BMP frames) to
Godot SpriteFrames resources.

Usage:
    python sprite_to_godot.py <sprite_dir> <output_dir>
    python sprite_to_godot.py --batch <sprites_root> <output_root>
"""

import argparse
from pathlib import Path
import shutil


def parse_sprite_descriptor(txt_path: Path) -> list:
    """Parse a sprite descriptor .txt file and return list of frame paths."""
    frames = []
    with open(txt_path, 'r') as f:
        for line in f:
            line = line.strip()
            if line and not line.startswith('#'):
                # Extract just the filename
                if '/' in line:
                    frame_file = Path(line).name
                else:
                    frame_file = line
                frames.append(frame_file)
    return frames


def create_sprite_frames_resource(name: str, frames: list, fps: float = 10.0) -> str:
    """Create a Godot SpriteFrames .tres resource file content."""

    # Build frame references
    frame_entries = []
    for i, frame in enumerate(frames):
        frame_entries.append(f'''{{
"duration": 1.0,
"texture": ExtResource("{i + 1}")
}}''')

    frames_array = ', '.join(frame_entries)

    # Build external resource references
    ext_resources = []
    for i, frame in enumerate(frames):
        ext_resources.append(f'[ext_resource type="Texture2D" path="res://assets/sprites/{name}/{frame}" id="{i + 1}"]')

    ext_resources_str = '\n'.join(ext_resources)

    resource = f'''[gd_resource type="SpriteFrames" format=3]

{ext_resources_str}

[resource]
animations = [{{
"frames": [{frames_array}],
"loop": true,
"name": &"default",
"speed": {fps}
}}]
'''
    return resource


def convert_sprite_folder(sprite_dir: Path, output_dir: Path):
    """Convert a single sprite folder."""
    sprite_dir = Path(sprite_dir)
    output_dir = Path(output_dir)

    # Find the .txt descriptor file
    txt_files = list(sprite_dir.glob('*.txt'))
    if not txt_files:
        print(f"No .txt descriptor found in {sprite_dir}")
        return

    txt_file = txt_files[0]
    sprite_name = sprite_dir.name

    # Parse frames
    frames = parse_sprite_descriptor(txt_file)
    if not frames:
        print(f"No frames found in {txt_file}")
        return

    # Create output directory
    out_sprite_dir = output_dir / sprite_name
    out_sprite_dir.mkdir(parents=True, exist_ok=True)

    # Copy frame images
    for frame in frames:
        src = sprite_dir / frame
        if not src.exists():
            # Try case-insensitive match
            for f in sprite_dir.iterdir():
                if f.name.lower() == frame.lower():
                    src = f
                    break

        if src.exists():
            dst = out_sprite_dir / frame
            shutil.copy2(src, dst)
        else:
            print(f"  Warning: Frame not found: {frame}")

    # Create SpriteFrames resource
    resource_content = create_sprite_frames_resource(sprite_name, frames)
    resource_path = out_sprite_dir / f"{sprite_name}.tres"
    with open(resource_path, 'w') as f:
        f.write(resource_content)

    print(f"Converted: {sprite_name} ({len(frames)} frames)")


def convert_batch(sprites_root: Path, output_root: Path):
    """Convert all sprite folders in a directory."""
    sprites_root = Path(sprites_root)
    output_root = Path(output_root)

    sprite_folders = [d for d in sprites_root.iterdir() if d.is_dir()]
    print(f"Found {len(sprite_folders)} sprite folders")

    for folder in sprite_folders:
        try:
            convert_sprite_folder(folder, output_root)
        except Exception as e:
            print(f"Error converting {folder}: {e}")


def main():
    parser = argparse.ArgumentParser(description='Convert sprites to Godot format')
    parser.add_argument('--batch', action='store_true', help='Batch convert all sprite folders')
    parser.add_argument('input', help='Input sprite folder or sprites root directory')
    parser.add_argument('output', help='Output directory')

    args = parser.parse_args()

    if args.batch:
        convert_batch(Path(args.input), Path(args.output))
    else:
        convert_sprite_folder(Path(args.input), Path(args.output))


if __name__ == '__main__':
    main()
