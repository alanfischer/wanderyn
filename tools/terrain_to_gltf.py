#!/usr/bin/env python3
"""
Terrain Heightmap to glTF Converter for Wanderyn

Converts heightmap BMP to a 3D terrain mesh with texture.

Usage:
    python terrain_to_gltf.py <heightmap.bmp> <output.glb> [--texture texture.bmp] [--detail detail.bmp] [--detail-scale 8]
"""

import argparse
import struct
import json
import base64
import io
from pathlib import Path

try:
    from PIL import Image
    HAS_PIL = True
except ImportError:
    HAS_PIL = False
    print("Warning: PIL not available, texture embedding will be limited")


def load_heightmap(filepath: Path) -> tuple:
    """Load heightmap and return (width, height, heights array normalized 0-1)."""
    img = Image.open(filepath)
    width, height = img.size

    # Convert to grayscale if needed
    if img.mode != 'L':
        # For RGB, check if it's grayscale encoded
        if img.mode == 'RGB':
            pixels = list(img.getdata())
            # Use red channel or average
            heights = [p[0] / 255.0 for p in pixels]
        else:
            img = img.convert('L')
            heights = [p / 255.0 for p in img.getdata()]
    else:
        heights = [p / 255.0 for p in img.getdata()]

    return width, height, heights


def blend_textures(base_path: Path, detail_path: Path, detail_scale: int, output_size: int = 1024) -> bytes:
    """Blend base texture with tiled detail texture, return PNG bytes."""
    # Load base texture
    base_img = Image.open(base_path).convert('RGB')

    # Load detail texture (grayscale)
    detail_img = Image.open(detail_path).convert('L')

    # Resize base to output size
    base_img = base_img.resize((output_size, output_size), Image.BILINEAR)

    # Create tiled detail texture at detail_scale times the frequency
    detail_tiled_size = output_size
    detail_tile_size = output_size // detail_scale

    # Resize detail to tile size
    detail_tile = detail_img.resize((detail_tile_size, detail_tile_size), Image.BILINEAR)

    # Create tiled detail image
    detail_tiled = Image.new('L', (detail_tiled_size, detail_tiled_size))
    for y in range(detail_scale):
        for x in range(detail_scale):
            detail_tiled.paste(detail_tile, (x * detail_tile_size, y * detail_tile_size))

    # Blend: multiply base color by detail (normalized around 1.0)
    # Detail values are 0-255, we want them centered around 1.0 for multiplication
    # So we'll use: result = base * (detail / 128) clamped to 0-255
    base_pixels = base_img.load()
    detail_pixels = detail_tiled.load()

    result = Image.new('RGB', (output_size, output_size))
    result_pixels = result.load()

    for y in range(output_size):
        for x in range(output_size):
            r, g, b = base_pixels[x, y]
            d = detail_pixels[x, y]

            # Normalize detail around 1.0 (128 -> 1.0)
            detail_factor = d / 128.0

            # Apply detail - more pronounced effect
            # Range 0.4 to 1.6 for visible detail variation
            blend_factor = 0.4 + 0.6 * detail_factor

            nr = min(255, max(0, int(r * blend_factor)))
            ng = min(255, max(0, int(g * blend_factor)))
            nb = min(255, max(0, int(b * blend_factor)))

            result_pixels[x, y] = (nr, ng, nb)

    buffer = io.BytesIO()
    result.save(buffer, format='PNG')
    return buffer.getvalue()


def texture_to_png_bytes(filepath: Path) -> bytes:
    """Convert texture to PNG bytes."""
    img = Image.open(filepath)
    if img.mode != 'RGB':
        img = img.convert('RGB')

    buffer = io.BytesIO()
    img.save(buffer, format='PNG')
    return buffer.getvalue()


def create_terrain_gltf(heightmap_path: Path, output_path: Path,
                        texture_path: Path = None,
                        detail_path: Path = None,
                        detail_scale: int = 8,
                        scale: float = 10.0,
                        height_scale: float = 1.0):
    """Create a glTF terrain mesh from heightmap."""

    print(f"Loading heightmap: {heightmap_path}")
    width, height, heights = load_heightmap(heightmap_path)
    print(f"  Size: {width}x{height}")

    # Calculate actual dimensions
    # Scale determines how big each cell is in world units
    terrain_width = (width - 1) * scale
    terrain_depth = (height - 1) * scale

    # Find height range
    min_h = min(heights)
    max_h = max(heights)
    print(f"  Height range: {min_h:.3f} - {max_h:.3f}")

    # Build vertex data
    positions = []
    normals = []
    texcoords = []

    def get_height(x, y):
        """Get height at grid position, clamped to bounds."""
        x = max(0, min(width - 1, x))
        y = max(0, min(height - 1, y))
        # Center around 0.5 so middle gray = Y zero
        return (heights[y * width + x] - 0.5) * height_scale * scale

    # Generate vertices
    for y in range(height):
        for x in range(width):
            # Position - center the terrain
            px = x * scale - terrain_width / 2
            py = get_height(x, y)
            pz = y * scale - terrain_depth / 2
            positions.extend([px, py, pz])

            # Calculate normal using central differences
            hL = get_height(x - 1, y)
            hR = get_height(x + 1, y)
            hD = get_height(x, y - 1)
            hU = get_height(x, y + 1)

            # Normal = cross product of tangent vectors
            nx = hL - hR
            ny = 2.0 * scale
            nz = hD - hU

            # Normalize
            length = (nx*nx + ny*ny + nz*nz) ** 0.5
            if length > 0:
                nx /= length
                ny /= length
                nz /= length
            else:
                nx, ny, nz = 0, 1, 0

            normals.extend([nx, ny, nz])

            # Texture coordinates
            u = x / (width - 1)
            v = y / (height - 1)
            texcoords.extend([u, v])

    # Generate triangle indices
    indices = []
    for y in range(height - 1):
        for x in range(width - 1):
            # Two triangles per quad
            i00 = y * width + x
            i10 = y * width + (x + 1)
            i01 = (y + 1) * width + x
            i11 = (y + 1) * width + (x + 1)

            # First triangle
            indices.extend([i00, i01, i10])
            # Second triangle
            indices.extend([i10, i01, i11])

    num_vertices = width * height
    num_triangles = len(indices) // 3

    print(f"  Vertices: {num_vertices}")
    print(f"  Triangles: {num_triangles}")

    # Build glTF
    gltf = {
        "asset": {"version": "2.0", "generator": "wanderyn-terrain-converter"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"name": output_path.stem, "mesh": 0}],
        "meshes": [],
        "accessors": [],
        "bufferViews": [],
        "buffers": [],
        "materials": [],
        "textures": [],
        "images": [],
        "samplers": [{
            "magFilter": 9729,
            "minFilter": 9987,
            "wrapS": 10497,
            "wrapT": 10497
        }]
    }

    binary_data = bytearray()

    def add_buffer_view(data_bytes: bytes, target: int = None) -> int:
        while len(binary_data) % 4 != 0:
            binary_data.append(0)
        offset = len(binary_data)
        binary_data.extend(data_bytes)
        view = {"buffer": 0, "byteOffset": offset, "byteLength": len(data_bytes)}
        if target:
            view["target"] = target
        gltf["bufferViews"].append(view)
        return len(gltf["bufferViews"]) - 1

    def add_accessor(buffer_view: int, component_type: int, count: int,
                     accessor_type: str, min_vals=None, max_vals=None) -> int:
        accessor = {
            "bufferView": buffer_view,
            "componentType": component_type,
            "count": count,
            "type": accessor_type
        }
        if min_vals:
            accessor["min"] = min_vals
        if max_vals:
            accessor["max"] = max_vals
        gltf["accessors"].append(accessor)
        return len(gltf["accessors"]) - 1

    # Create material
    material = {
        "name": "terrain_material",
        "pbrMetallicRoughness": {
            "metallicFactor": 0.0,
            "roughnessFactor": 0.9
        }
    }

    # Add texture if provided
    if texture_path and texture_path.exists():
        if detail_path and detail_path.exists():
            print(f"Loading texture: {texture_path}")
            print(f"Blending with detail: {detail_path} (scale: {detail_scale}x)")
            png_bytes = blend_textures(texture_path, detail_path, detail_scale)
        else:
            print(f"Loading texture: {texture_path}")
            png_bytes = texture_to_png_bytes(texture_path)

        gltf["images"].append({
            "uri": f"data:image/png;base64,{base64.b64encode(png_bytes).decode('ascii')}"
        })

        gltf["textures"].append({
            "sampler": 0,
            "source": 0
        })

        material["pbrMetallicRoughness"]["baseColorTexture"] = {"index": 0}
    else:
        # Default green-brown terrain color
        material["pbrMetallicRoughness"]["baseColorFactor"] = [0.3, 0.5, 0.2, 1.0]

    gltf["materials"].append(material)

    # Calculate bounds
    pos_min = [
        min(positions[i::3]) for i in range(3)
    ]
    pos_max = [
        max(positions[i::3]) for i in range(3)
    ]

    # Add position buffer
    pos_bytes = struct.pack(f'{len(positions)}f', *positions)
    pos_view = add_buffer_view(pos_bytes, 34962)
    pos_acc = add_accessor(pos_view, 5126, num_vertices, "VEC3", pos_min, pos_max)

    # Add normal buffer
    norm_bytes = struct.pack(f'{len(normals)}f', *normals)
    norm_view = add_buffer_view(norm_bytes, 34962)
    norm_acc = add_accessor(norm_view, 5126, num_vertices, "VEC3")

    # Add texcoord buffer
    tex_bytes = struct.pack(f'{len(texcoords)}f', *texcoords)
    tex_view = add_buffer_view(tex_bytes, 34962)
    tex_acc = add_accessor(tex_view, 5126, num_vertices, "VEC2")

    # Add index buffer (use 32-bit indices for large terrains)
    idx_bytes = struct.pack(f'{len(indices)}I', *indices)
    idx_view = add_buffer_view(idx_bytes, 34963)
    idx_acc = add_accessor(idx_view, 5125, len(indices), "SCALAR")

    # Create mesh
    gltf["meshes"].append({
        "name": output_path.stem,
        "primitives": [{
            "attributes": {
                "POSITION": pos_acc,
                "NORMAL": norm_acc,
                "TEXCOORD_0": tex_acc
            },
            "indices": idx_acc,
            "material": 0
        }]
    })

    # Finalize buffer
    gltf["buffers"] = [{"byteLength": len(binary_data)}]

    # Write GLB
    gltf_json = json.dumps(gltf, separators=(',', ':'))
    while len(gltf_json) % 4 != 0:
        gltf_json += ' '
    json_bytes = gltf_json.encode('utf-8')

    glb_header = struct.pack('<4sII', b'glTF', 2, 12 + 8 + len(json_bytes) + 8 + len(binary_data))
    json_chunk = struct.pack('<II', len(json_bytes), 0x4E4F534A)
    bin_chunk = struct.pack('<II', len(binary_data), 0x004E4942)

    with open(output_path, 'wb') as f:
        f.write(glb_header)
        f.write(json_chunk)
        f.write(json_bytes)
        f.write(bin_chunk)
        f.write(binary_data)

    print(f"Created: {output_path}")
    print(f"  Terrain size: {terrain_width:.1f} x {terrain_depth:.1f} units")
    print(f"  Height range: {pos_min[1]:.1f} - {pos_max[1]:.1f} units")


def main():
    parser = argparse.ArgumentParser(description='Convert heightmap to glTF terrain')
    parser.add_argument('heightmap', help='Input heightmap BMP file')
    parser.add_argument('output', help='Output GLB file')
    parser.add_argument('--texture', help='Terrain texture BMP file')
    parser.add_argument('--detail', help='Detail texture BMP file')
    parser.add_argument('--detail-scale', type=int, default=8,
                        help='Detail texture tiling factor (default: 8)')
    parser.add_argument('--scale', type=float, default=10.0,
                        help='Scale factor for terrain (units per pixel)')
    parser.add_argument('--height-scale', type=float, default=1.0,
                        help='Height multiplier')

    args = parser.parse_args()

    texture_path = Path(args.texture) if args.texture else None
    detail_path = Path(args.detail) if args.detail else None
    create_terrain_gltf(
        Path(args.heightmap),
        Path(args.output),
        texture_path,
        detail_path,
        args.detail_scale,
        args.scale,
        args.height_scale
    )


if __name__ == '__main__':
    main()
