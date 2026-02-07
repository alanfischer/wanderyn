#!/usr/bin/env python3
"""
BSP30 (Half-Life) to glTF Converter for Wanderyn

Converts Half-Life BSP maps to glTF format with textures for viewing in Godot.

Usage:
    python bsp_to_gltf.py <input.bsp> <output.glb> [--wad textures.wad]
"""

import argparse
import struct
import json
import base64
import io
from pathlib import Path

# Try to import PIL for PNG encoding
try:
    from PIL import Image
    HAS_PIL = True
except ImportError:
    HAS_PIL = False


# BSP30 lump indices
LUMP_ENTITIES = 0
LUMP_PLANES = 1
LUMP_TEXTURES = 2
LUMP_VERTICES = 3
LUMP_VISIBILITY = 4
LUMP_NODES = 5
LUMP_TEXINFO = 6
LUMP_FACES = 7
LUMP_LIGHTING = 8
LUMP_CLIPNODES = 9
LUMP_LEAVES = 10
LUMP_MARKSURFACES = 11
LUMP_EDGES = 12
LUMP_SURFEDGES = 13
LUMP_MODELS = 14
HEADER_LUMPS = 15


def read_lump(f, header, lump_id):
    """Read a lump from BSP file."""
    offset = header[lump_id]['offset']
    length = header[lump_id]['length']
    f.seek(offset)
    return f.read(length)


def parse_wad(filepath: Path) -> dict:
    """Parse a WAD3 (Half-Life) texture file."""
    textures = {}

    with open(filepath, 'rb') as f:
        # Read header
        magic = f.read(4)
        if magic != b'WAD3':
            print(f"Warning: WAD magic is {magic}, expected WAD3")
            return textures

        num_entries, dir_offset = struct.unpack('<II', f.read(8))

        # Read directory
        f.seek(dir_offset)
        entries = []
        for _ in range(num_entries):
            offset, disk_size, size, entry_type, compression, pad1, pad2 = struct.unpack('<IIIbbbb', f.read(16))
            name = f.read(16).split(b'\x00')[0].decode('ascii', errors='ignore').lower()
            entries.append({
                'offset': offset,
                'disk_size': disk_size,
                'size': size,
                'type': entry_type,
                'name': name
            })

        # Read textures (type 0x43 = miptex)
        for entry in entries:
            if entry['type'] != 0x43:
                continue

            f.seek(entry['offset'])

            # Read miptex header
            tex_name = f.read(16).split(b'\x00')[0].decode('ascii', errors='ignore')
            width, height = struct.unpack('<II', f.read(8))
            mip_offsets = struct.unpack('<IIII', f.read(16))

            if width == 0 or height == 0:
                continue

            # Read mip0 (full resolution) pixel data
            f.seek(entry['offset'] + mip_offsets[0])
            pixels = f.read(width * height)

            # Read palette (at end of mip data)
            # Calculate where palette starts: after all 4 mip levels
            mip_sizes = [
                width * height,
                (width // 2) * (height // 2),
                (width // 4) * (height // 4),
                (width // 8) * (height // 8)
            ]
            palette_offset = entry['offset'] + mip_offsets[3] + mip_sizes[3] + 2  # +2 for padding
            f.seek(palette_offset)
            palette_data = f.read(256 * 3)

            if len(palette_data) < 256 * 3:
                # Try without padding
                palette_offset = entry['offset'] + mip_offsets[3] + mip_sizes[3]
                f.seek(palette_offset)
                palette_data = f.read(256 * 3)

            if len(palette_data) >= 256 * 3:
                # Build palette
                palette = []
                for i in range(256):
                    r = palette_data[i * 3]
                    g = palette_data[i * 3 + 1]
                    b = palette_data[i * 3 + 2]
                    palette.append((r, g, b))

                textures[entry['name']] = {
                    'name': tex_name,
                    'width': width,
                    'height': height,
                    'pixels': pixels,
                    'palette': palette
                }

    return textures


def texture_to_png_bytes(tex_data: dict) -> bytes:
    """Convert indexed texture to PNG bytes."""
    width = tex_data['width']
    height = tex_data['height']
    pixels = tex_data['pixels']
    palette = tex_data['palette']

    if HAS_PIL:
        # Use PIL for proper PNG encoding
        img = Image.new('RGB', (width, height))
        img_pixels = img.load()

        for y in range(height):
            for x in range(width):
                idx = pixels[y * width + x]
                img_pixels[x, y] = palette[idx]

        buffer = io.BytesIO()
        img.save(buffer, format='PNG')
        return buffer.getvalue()
    else:
        # Fallback: create raw PNG manually (basic implementation)
        import zlib

        def png_chunk(chunk_type, data):
            chunk = chunk_type + data
            crc = zlib.crc32(chunk) & 0xffffffff
            return struct.pack('>I', len(data)) + chunk + struct.pack('>I', crc)

        # PNG signature
        png_data = b'\x89PNG\r\n\x1a\n'

        # IHDR chunk
        ihdr = struct.pack('>IIBBBBB', width, height, 8, 2, 0, 0, 0)
        png_data += png_chunk(b'IHDR', ihdr)

        # IDAT chunk (image data)
        raw_data = b''
        for y in range(height):
            raw_data += b'\x00'  # Filter type: None
            for x in range(width):
                idx = pixels[y * width + x]
                r, g, b = palette[idx]
                raw_data += bytes([r, g, b])

        compressed = zlib.compress(raw_data, 9)
        png_data += png_chunk(b'IDAT', compressed)

        # IEND chunk
        png_data += png_chunk(b'IEND', b'')

        return png_data


def parse_entities(entity_data: bytes) -> list:
    """Parse the entity lump into a list of entity dictionaries."""
    entities = []
    text = entity_data.decode('ascii', errors='ignore')

    current_entity = {}
    in_entity = False

    i = 0
    while i < len(text):
        c = text[i]

        if c == '{':
            in_entity = True
            current_entity = {}
            i += 1
        elif c == '}':
            if current_entity:
                entities.append(current_entity)
            current_entity = {}
            in_entity = False
            i += 1
        elif c == '"' and in_entity:
            # Parse key
            end = text.find('"', i + 1)
            key = text[i+1:end]
            i = end + 1

            # Skip whitespace
            while i < len(text) and text[i] in ' \t\n\r':
                i += 1

            # Parse value
            if i < len(text) and text[i] == '"':
                end = text.find('"', i + 1)
                value = text[i+1:end]
                i = end + 1
                current_entity[key] = value
        else:
            i += 1

    return entities


def parse_bsp(filepath: Path, scale: float = 1.0) -> dict:
    """Parse a BSP30 file."""
    with open(filepath, 'rb') as f:
        # Read header
        version = struct.unpack('<I', f.read(4))[0]
        if version != 30:
            print(f"Warning: BSP version {version}, expected 30 (Half-Life)")

        # Read lump directory
        header = {}
        for i in range(HEADER_LUMPS):
            offset, length = struct.unpack('<II', f.read(8))
            header[i] = {'offset': offset, 'length': length}

        # Read vertices
        vertex_data = read_lump(f, header, LUMP_VERTICES)
        num_vertices = len(vertex_data) // 12
        vertices = []
        for i in range(num_vertices):
            x, y, z = struct.unpack('<fff', vertex_data[i*12:(i+1)*12])
            vertices.append([x, y, z])

        # Read edges
        edge_data = read_lump(f, header, LUMP_EDGES)
        num_edges = len(edge_data) // 4
        edges = []
        for i in range(num_edges):
            v0, v1 = struct.unpack('<HH', edge_data[i*4:(i+1)*4])
            edges.append([v0, v1])

        # Read surfedges (signed edge indices)
        surfedge_data = read_lump(f, header, LUMP_SURFEDGES)
        num_surfedges = len(surfedge_data) // 4
        surfedges = []
        for i in range(num_surfedges):
            se = struct.unpack('<i', surfedge_data[i*4:(i+1)*4])[0]
            surfedges.append(se)

        # Read texinfo
        texinfo_data = read_lump(f, header, LUMP_TEXINFO)
        num_texinfo = len(texinfo_data) // 40
        texinfos = []
        for i in range(num_texinfo):
            ti_data = texinfo_data[i*40:(i+1)*40]
            s = struct.unpack('<ffff', ti_data[0:16])
            t = struct.unpack('<ffff', ti_data[16:32])
            miptex, flags = struct.unpack('<iI', ti_data[32:40])
            texinfos.append({'s': s, 't': t, 'miptex': miptex, 'flags': flags})

        # Read faces
        face_data = read_lump(f, header, LUMP_FACES)
        num_faces = len(face_data) // 20
        faces = []
        for i in range(num_faces):
            fd = face_data[i*20:(i+1)*20]
            plane, side = struct.unpack('<HH', fd[0:4])
            first_edge = struct.unpack('<I', fd[4:8])[0]
            num_edges_f = struct.unpack('<H', fd[8:10])[0]
            texinfo_idx = struct.unpack('<H', fd[10:12])[0]
            styles = fd[12:16]
            lightofs = struct.unpack('<I', fd[16:20])[0]

            faces.append({
                'first_edge': first_edge,
                'num_edges': num_edges_f,
                'texinfo': texinfo_idx,
                'plane': plane,
                'side': side
            })

        # Read texture lump for texture info
        texture_data = read_lump(f, header, LUMP_TEXTURES)
        textures = []
        embedded_textures = {}  # Textures embedded in BSP

        if len(texture_data) > 4:
            num_textures = struct.unpack('<I', texture_data[0:4])[0]
            offsets = []
            for i in range(num_textures):
                off = struct.unpack('<i', texture_data[4+i*4:8+i*4])[0]
                offsets.append(off)

            for tex_idx, off in enumerate(offsets):
                if off < 0:
                    textures.append({'name': 'missing', 'width': 64, 'height': 64})
                    continue

                # Read miptex header
                name = texture_data[off:off+16].split(b'\x00')[0].decode('ascii', errors='ignore')
                width, height = struct.unpack('<II', texture_data[off+16:off+24])
                mip_offsets = struct.unpack('<IIII', texture_data[off+24:off+40])

                textures.append({'name': name, 'width': width, 'height': height})

                # Check if texture data is embedded (mip_offsets[0] != 0)
                if mip_offsets[0] != 0 and width > 0 and height > 0:
                    # Read pixel data
                    pixel_start = off + mip_offsets[0]
                    pixels = texture_data[pixel_start:pixel_start + width * height]

                    # Read palette (after all mip levels)
                    mip_sizes = [
                        width * height,
                        (width // 2) * (height // 2),
                        (width // 4) * (height // 4),
                        (width // 8) * (height // 8)
                    ]
                    palette_offset = off + mip_offsets[3] + mip_sizes[3] + 2
                    palette_data = texture_data[palette_offset:palette_offset + 256 * 3]

                    if len(palette_data) >= 256 * 3 and len(pixels) >= width * height:
                        palette = []
                        for i in range(256):
                            r = palette_data[i * 3]
                            g = palette_data[i * 3 + 1]
                            b = palette_data[i * 3 + 2]
                            palette.append((r, g, b))

                        embedded_textures[name.lower()] = {
                            'name': name,
                            'width': width,
                            'height': height,
                            'pixels': pixels,
                            'palette': palette
                        }

        # Read planes for normals
        plane_data = read_lump(f, header, LUMP_PLANES)
        num_planes = len(plane_data) // 20
        planes = []
        for i in range(num_planes):
            pd = plane_data[i*20:(i+1)*20]
            nx, ny, nz, dist = struct.unpack('<ffff', pd[0:16])
            planes.append({'normal': [nx, ny, nz], 'dist': dist})

        # Read entities
        entity_data = read_lump(f, header, LUMP_ENTITIES)
        entities = parse_entities(entity_data)

    # Apply scale and coordinate conversion (BSP Z-up to Godot Y-up)
    # BSP: X=right, Y=forward, Z=up
    # Godot: X=right, Y=up, Z=back
    # Transform: (x, y, z) -> (x * scale, z * scale, -y * scale)
    vertices = [[v[0] * scale, v[2] * scale, -v[1] * scale] for v in vertices]

    # Also convert plane normals
    planes = [{'normal': [p['normal'][0], p['normal'][2], -p['normal'][1]], 'dist': p['dist']} for p in planes]

    return {
        'vertices': vertices,
        'edges': edges,
        'surfedges': surfedges,
        'faces': faces,
        'texinfos': texinfos,
        'textures': textures,
        'planes': planes,
        'embedded_textures': embedded_textures,
        'entities': entities,
        'scale': scale
    }


def create_gltf(bsp_data: dict, output_path: Path, wad_textures: dict = None):
    """Create a glTF file from parsed BSP data with textures."""

    scale = bsp_data.get('scale', 1.0)

    # Merge texture sources (WAD takes priority over embedded)
    all_textures = dict(bsp_data.get('embedded_textures', {}))
    if wad_textures:
        all_textures.update(wad_textures)

    # Group faces by texture
    faces_by_texture = {}
    vertices = bsp_data['vertices']
    edges = bsp_data['edges']
    surfedges = bsp_data['surfedges']
    planes = bsp_data['planes']
    texinfos = bsp_data['texinfos']
    textures = bsp_data['textures']

    for face in bsp_data['faces']:
        ti_idx = face.get('texinfo', 0)
        if ti_idx < len(texinfos):
            tex_idx = texinfos[ti_idx]['miptex']
            if tex_idx >= 0 and tex_idx < len(textures):
                tex_name = textures[tex_idx]['name'].lower()
            else:
                tex_name = '_default'
        else:
            tex_name = '_default'

        # Skip sky and trigger textures
        if tex_name.startswith('sky') or tex_name.startswith('trigger') or tex_name.startswith('aaatrigger'):
            continue

        if tex_name not in faces_by_texture:
            faces_by_texture[tex_name] = []
        faces_by_texture[tex_name].append(face)

    # Build gltf structure
    gltf = {
        "asset": {"version": "2.0", "generator": "wanderyn-bsp-converter"},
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
            "magFilter": 9729,  # LINEAR
            "minFilter": 9987,  # LINEAR_MIPMAP_LINEAR
            "wrapS": 10497,     # REPEAT
            "wrapT": 10497      # REPEAT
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

    # Create materials and textures
    material_indices = {}

    for tex_name in faces_by_texture.keys():
        mat_idx = len(gltf["materials"])
        material_indices[tex_name] = mat_idx

        material = {
            "name": tex_name,
            "pbrMetallicRoughness": {
                "metallicFactor": 0.0,
                "roughnessFactor": 0.9
            }
        }

        # Add texture if available
        if tex_name in all_textures:
            tex_data = all_textures[tex_name]
            png_bytes = texture_to_png_bytes(tex_data)

            # Add image as embedded data URI
            img_idx = len(gltf["images"])
            gltf["images"].append({
                "uri": f"data:image/png;base64,{base64.b64encode(png_bytes).decode('ascii')}"
            })

            # Add texture reference
            tex_idx = len(gltf["textures"])
            gltf["textures"].append({
                "sampler": 0,
                "source": img_idx
            })

            material["pbrMetallicRoughness"]["baseColorTexture"] = {"index": tex_idx}
        else:
            # No texture, use a default color
            material["pbrMetallicRoughness"]["baseColorFactor"] = [0.6, 0.6, 0.6, 1.0]

        gltf["materials"].append(material)

    # Build geometry for each texture group
    primitives = []

    for tex_name, tex_faces in faces_by_texture.items():
        all_positions = []
        all_normals = []
        all_texcoords = []
        all_indices = []
        vertex_index = 0

        for face in tex_faces:
            # Get face vertices from surfedges
            face_verts = []
            for i in range(face['num_edges']):
                se_idx = face['first_edge'] + i
                if se_idx >= len(surfedges):
                    continue
                se = surfedges[se_idx]
                if se >= 0:
                    edge = edges[se]
                    face_verts.append(vertices[edge[0]])
                else:
                    edge = edges[-se]
                    face_verts.append(vertices[edge[1]])

            if len(face_verts) < 3:
                continue

            # Get normal from plane
            plane_idx = face.get('plane', 0)
            if plane_idx < len(planes):
                normal = planes[plane_idx]['normal']
                if face.get('side', 0):
                    normal = [-n for n in normal]
            else:
                normal = [0, 0, 1]

            # Get texture info for UVs
            ti_idx = face.get('texinfo', 0)
            if ti_idx < len(texinfos):
                ti = texinfos[ti_idx]
                tex_idx = ti['miptex']
                if tex_idx >= 0 and tex_idx < len(textures):
                    tex_w = textures[tex_idx]['width'] or 64
                    tex_h = textures[tex_idx]['height'] or 64
                else:
                    tex_w, tex_h = 64, 64
            else:
                ti = {'s': (1/64, 0, 0, 0), 't': (0, 1/64, 0, 0)}
                tex_w, tex_h = 64, 64

            # Triangulate the face (fan triangulation)
            base_idx = vertex_index
            for v in face_verts:
                all_positions.extend(v)
                all_normals.extend(normal)

                # Calculate UV
                # Vertices have been transformed: BSP(x,y,z) -> Godot(x*s, z*s, -y*s)
                # Texture info vectors are in BSP coordinate space, so convert back:
                # BSP_x = godot_x / scale
                # BSP_y = -godot_z / scale
                # BSP_z = godot_y / scale
                bsp_x = v[0] / scale
                bsp_y = -v[2] / scale
                bsp_z = v[1] / scale
                u = (bsp_x * ti['s'][0] + bsp_y * ti['s'][1] + bsp_z * ti['s'][2] + ti['s'][3]) / tex_w
                vt = (bsp_x * ti['t'][0] + bsp_y * ti['t'][1] + bsp_z * ti['t'][2] + ti['t'][3]) / tex_h
                all_texcoords.extend([u, vt])
                vertex_index += 1

            # Create triangles (reversed winding for Y-up coordinate system)
            for i in range(1, len(face_verts) - 1):
                all_indices.extend([base_idx, base_idx + i + 1, base_idx + i])

        if not all_indices:
            continue

        num_vertices = len(all_positions) // 3

        # Calculate bounds
        pos_min = [min(all_positions[i::3]) for i in range(3)]
        pos_max = [max(all_positions[i::3]) for i in range(3)]

        # Add position buffer
        pos_bytes = struct.pack(f'{len(all_positions)}f', *all_positions)
        pos_view = add_buffer_view(pos_bytes, 34962)
        pos_acc = add_accessor(pos_view, 5126, num_vertices, "VEC3", pos_min, pos_max)

        # Add normal buffer
        norm_bytes = struct.pack(f'{len(all_normals)}f', *all_normals)
        norm_view = add_buffer_view(norm_bytes, 34962)
        norm_acc = add_accessor(norm_view, 5126, num_vertices, "VEC3")

        # Add texcoord buffer
        tex_bytes = struct.pack(f'{len(all_texcoords)}f', *all_texcoords)
        tex_view = add_buffer_view(tex_bytes, 34962)
        tex_acc = add_accessor(tex_view, 5126, num_vertices, "VEC2")

        # Add index buffer
        idx_bytes = struct.pack(f'{len(all_indices)}I', *all_indices)
        idx_view = add_buffer_view(idx_bytes, 34963)
        idx_acc = add_accessor(idx_view, 5125, len(all_indices), "SCALAR")

        primitives.append({
            "attributes": {
                "POSITION": pos_acc,
                "NORMAL": norm_acc,
                "TEXCOORD_0": tex_acc
            },
            "indices": idx_acc,
            "material": material_indices[tex_name]
        })

    if not primitives:
        print("Warning: No geometry extracted from BSP")
        return

    # Create mesh with all primitives
    gltf["meshes"].append({
        "name": output_path.stem,
        "primitives": primitives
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

    total_verts = sum(p["attributes"]["POSITION"] for p in primitives)
    total_tris = sum(gltf["accessors"][p["indices"]]["count"] // 3 for p in primitives)

    print(f"Created: {output_path}")
    print(f"  Materials: {len(gltf['materials'])}")
    print(f"  Textures loaded: {len(gltf['images'])}")
    print(f"  Primitives: {len(primitives)}")


def convert_bsp(input_path: Path, output_path: Path, wad_path: Path = None, scale: float = 0.05):
    """Convert a BSP file to glTF."""
    print(f"Converting: {input_path}")
    print(f"  Scale: {scale}")

    # Parse WAD if provided
    wad_textures = None
    if wad_path and wad_path.exists():
        print(f"Loading textures from: {wad_path}")
        wad_textures = parse_wad(wad_path)
        print(f"  Found {len(wad_textures)} textures in WAD")

    bsp_data = parse_bsp(input_path, scale)
    create_gltf(bsp_data, output_path, wad_textures)

    # Save entities to JSON
    entities = bsp_data.get('entities', [])
    if entities:
        entity_path = output_path.with_suffix('.entities.json')

        # Scale entity positions and convert coordinates (BSP Z-up to Godot Y-up)
        scaled_entities = []
        for ent in entities:
            scaled_ent = dict(ent)
            if 'origin' in scaled_ent:
                # Parse origin "x y z" and scale/convert
                parts = scaled_ent['origin'].split()
                if len(parts) >= 3:
                    x, y, z = float(parts[0]), float(parts[1]), float(parts[2])
                    # Transform: (x, y, z) -> (x * scale, z * scale, -y * scale)
                    gx, gy, gz = x * scale, z * scale, -y * scale
                    scaled_ent['origin'] = f"{gx} {gy} {gz}"
                    scaled_ent['origin_vec'] = [gx, gy, gz]
            scaled_entities.append(scaled_ent)

        with open(entity_path, 'w') as f:
            json.dump(scaled_entities, f, indent=2)

        # Find spawn points
        spawns = [e for e in scaled_entities if e.get('classname') in ('info_player_start', 'info_player_deathmatch')]
        print(f"  Entities: {len(entities)}")
        print(f"  Spawn points: {len(spawns)}")
        if spawns:
            print(f"    First spawn: {spawns[0].get('origin', 'unknown')}")


def main():
    parser = argparse.ArgumentParser(description='Convert BSP30 to glTF with textures')
    parser.add_argument('input', help='Input BSP file')
    parser.add_argument('output', help='Output GLB file')
    parser.add_argument('--wad', help='WAD file for textures')
    parser.add_argument('--scale', type=float, default=0.05,
                        help='Scale factor (default: 0.05, converts ~inches to meters)')

    args = parser.parse_args()

    wad_path = Path(args.wad) if args.wad else None
    convert_bsp(Path(args.input), Path(args.output), wad_path, args.scale)


if __name__ == '__main__':
    main()
