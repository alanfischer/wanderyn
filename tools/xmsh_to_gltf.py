#!/usr/bin/env python3
"""
XMSH to glTF Converter for Wandern

Converts Toadlet Engine XMSH (XML mesh) files to glTF 2.0 format
for use in Godot and other modern game engines.

Usage:
    python xmsh_to_gltf.py <input.xmsh> <output.glb>
    python xmsh_to_gltf.py --batch <input_dir> <output_dir>
"""

import argparse
import json
import struct
import xml.etree.ElementTree as ET
from pathlib import Path
from typing import Optional
import shutil
import math

try:
    from PIL import Image
    HAS_PIL = True
except ImportError:
    HAS_PIL = False


def combine_color_and_alpha(color_path: Path, alpha_path: Path, output_path: Path) -> bool:
    """Combine a color BMP and alpha BMP into a single RGBA PNG."""
    if not HAS_PIL:
        print(f"Warning: PIL not available, cannot combine alpha texture")
        return False

    try:
        color_img = Image.open(color_path).convert('RGB')
        alpha_img = Image.open(alpha_path).convert('L')

        # Ensure same size
        if color_img.size != alpha_img.size:
            alpha_img = alpha_img.resize(color_img.size)

        # Combine into RGBA
        rgba_img = Image.new('RGBA', color_img.size)
        rgba_img.paste(color_img, (0, 0))
        rgba_img.putalpha(alpha_img)

        rgba_img.save(output_path, 'PNG')
        return True
    except Exception as e:
        print(f"Warning: Failed to combine textures: {e}")
        return False


def quat_to_matrix(q):
    """Convert quaternion [x, y, z, w] to 4x4 rotation matrix (column-major)."""
    x, y, z, w = q

    # Normalize quaternion
    length = math.sqrt(x*x + y*y + z*z + w*w)
    if length > 0:
        x, y, z, w = x/length, y/length, z/length, w/length

    xx, yy, zz = x*x, y*y, z*z
    xy, xz, yz = x*y, x*z, y*z
    wx, wy, wz = w*x, w*y, w*z

    return [
        1 - 2*(yy + zz), 2*(xy + wz), 2*(xz - wy), 0,
        2*(xy - wz), 1 - 2*(xx + zz), 2*(yz + wx), 0,
        2*(xz + wy), 2*(yz - wx), 1 - 2*(xx + yy), 0,
        0, 0, 0, 1
    ]


def make_transform_matrix(translate, rotate, scale):
    """Create a 4x4 transform matrix from TRS components (column-major for glTF)."""
    # Start with rotation matrix
    m = quat_to_matrix(rotate)

    # Apply scale
    m[0] *= scale[0]; m[1] *= scale[0]; m[2] *= scale[0]
    m[4] *= scale[1]; m[5] *= scale[1]; m[6] *= scale[1]
    m[8] *= scale[2]; m[9] *= scale[2]; m[10] *= scale[2]

    # Set translation
    m[12] = translate[0]
    m[13] = translate[1]
    m[14] = translate[2]

    return m


def multiply_matrices(a, b):
    """Multiply two 4x4 column-major matrices."""
    result = [0] * 16
    for col in range(4):
        for row in range(4):
            result[col * 4 + row] = sum(
                a[k * 4 + row] * b[col * 4 + k] for k in range(4)
            )
    return result


def invert_matrix(m):
    """Invert a 4x4 column-major matrix."""
    # For a transform matrix, we can use the property that:
    # inverse = transpose(rotation) with negated translation transformed by that rotation

    # Extract 3x3 rotation/scale part
    inv = [0] * 16

    # Calculate determinant of 3x3 part
    det = (m[0] * (m[5] * m[10] - m[6] * m[9]) -
           m[4] * (m[1] * m[10] - m[2] * m[9]) +
           m[8] * (m[1] * m[6] - m[2] * m[5]))

    if abs(det) < 1e-10:
        # Return identity if not invertible
        return [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]

    inv_det = 1.0 / det

    # Calculate inverse of 3x3 part
    inv[0] = (m[5] * m[10] - m[6] * m[9]) * inv_det
    inv[1] = (m[2] * m[9] - m[1] * m[10]) * inv_det
    inv[2] = (m[1] * m[6] - m[2] * m[5]) * inv_det
    inv[3] = 0

    inv[4] = (m[6] * m[8] - m[4] * m[10]) * inv_det
    inv[5] = (m[0] * m[10] - m[2] * m[8]) * inv_det
    inv[6] = (m[2] * m[4] - m[0] * m[6]) * inv_det
    inv[7] = 0

    inv[8] = (m[4] * m[9] - m[5] * m[8]) * inv_det
    inv[9] = (m[1] * m[8] - m[0] * m[9]) * inv_det
    inv[10] = (m[0] * m[5] - m[1] * m[4]) * inv_det
    inv[11] = 0

    # Transform and negate translation
    inv[12] = -(inv[0] * m[12] + inv[4] * m[13] + inv[8] * m[14])
    inv[13] = -(inv[1] * m[12] + inv[5] * m[13] + inv[9] * m[14])
    inv[14] = -(inv[2] * m[12] + inv[6] * m[13] + inv[10] * m[14])
    inv[15] = 1

    return inv


def parse_vertex_line(line: str, vertex_type: str):
    """Parse a single vertex line from XMSH format."""
    parts = line.strip().split()

    result = {
        'position': [0.0, 0.0, 0.0],
        'normal': [0.0, 0.0, 0.0],
        'texcoord': [0.0, 0.0],
        'joints': [0, 0, 0, 0],
        'weights': [0.0, 0.0, 0.0, 0.0]
    }

    idx = 0

    # Position (always present) - comma-separated
    if idx < len(parts):
        pos_parts = parts[idx].split(',')
        result['position'] = [float(x) for x in pos_parts[:3]]
        idx += 1

    # Normal (if in type)
    if 'Normal' in vertex_type and idx < len(parts):
        norm_parts = parts[idx].split(',')
        result['normal'] = [float(x) for x in norm_parts[:3]]
        idx += 1

    # TexCoord (if in type)
    if 'TexCoord' in vertex_type and idx < len(parts):
        tex_parts = parts[idx].split(',')
        u, v = float(tex_parts[0]), float(tex_parts[1])
        # Flip V coordinate (glTF uses bottom-left origin, original may use top-left)
        result['texcoord'] = [u, 1.0 - v]
        idx += 1

    # Bone (joint index and weight)
    if 'Bone' in vertex_type and idx < len(parts):
        bone_parts = parts[idx].split(',')
        if len(bone_parts) >= 2:
            result['joints'][0] = int(bone_parts[0])
            result['weights'][0] = float(bone_parts[1])

    return result


def parse_xmsh(filepath: Path) -> dict:
    """Parse an XMSH file and return structured data."""
    tree = ET.parse(filepath)
    root = tree.getroot()

    data = {
        'meshes': [],
        'skeleton': None,
        'sequences': []
    }

    # Parse each Mesh element
    for mesh_elem in root.findall('.//Mesh'):
        mesh_data = {
            'transform': {
                'translate': [0, 0, 0],
                'rotate': [0, 0, 0, 1],
                'scale': [1, 1, 1]
            },
            'vertices': [],
            'submeshes': []
        }

        # Parse transform
        transform = mesh_elem.find('Transform')
        if transform is not None:
            translate = transform.find('Translate')
            if translate is not None and translate.text:
                mesh_data['transform']['translate'] = [float(x) for x in translate.text.split(',')]
            rotate = transform.find('Rotate')
            if rotate is not None and rotate.text:
                mesh_data['transform']['rotate'] = [float(x) for x in rotate.text.split(',')]
            scale = transform.find('Scale')
            if scale is not None and scale.text:
                mesh_data['transform']['scale'] = [float(x) for x in scale.text.split(',')]

        # Parse vertices
        vertexes = mesh_elem.find('Vertexes')
        if vertexes is not None:
            vertex_type = vertexes.get('Type', 'Position,Normal,TexCoord')
            vertex_lines = vertexes.text.strip().split('\n') if vertexes.text else []

            for line in vertex_lines:
                line = line.strip()
                if line:
                    vertex = parse_vertex_line(line, vertex_type)
                    mesh_data['vertices'].append(vertex)

        # Parse submeshes
        for submesh in mesh_elem.findall('SubMesh'):
            submesh_data = {
                'indices': [],
                'material': None
            }

            indexes = submesh.find('Indexes')
            if indexes is not None and indexes.text:
                submesh_data['indices'] = [int(x) for x in indexes.text.strip().split()]

            material = submesh.find('Material')
            if material is not None:
                submesh_data['material'] = material.get('File')

            mesh_data['submeshes'].append(submesh_data)

        data['meshes'].append(mesh_data)

    # Parse skeleton
    skeleton = root.find('.//Skeleton')
    if skeleton is not None:
        bones = []
        for bone in skeleton.findall('Bone'):
            bone_data = {
                'index': int(bone.get('Index', 0)),
                'parent': int(bone.get('Parent', -1)),
                'name': bone.get('Name', f'bone_{len(bones)}'),
                'translate': [0, 0, 0],
                'rotate': [0, 0, 0, 1],
                'scale': [1, 1, 1]
            }

            translate = bone.find('Translate')
            if translate is not None and translate.text:
                bone_data['translate'] = [float(x) for x in translate.text.split(',')]
            rotate = bone.find('Rotate')
            if rotate is not None and rotate.text:
                bone_data['rotate'] = [float(x) for x in rotate.text.split(',')]
            scale = bone.find('Scale')
            if scale is not None and scale.text:
                bone_data['scale'] = [float(x) for x in scale.text.split(',')]

            bones.append(bone_data)

        data['skeleton'] = bones

    # Parse animation sequences
    for sequence in root.findall('.//Sequence'):
        seq_data = {
            'name': sequence.get('Name', 'animation'),
            'length': float(sequence.get('Length', 0)),
            'tracks': []
        }

        # Check if all tracks have the same index (buggy XMSH files)
        tracks = sequence.findall('Track')
        track_indices = [int(t.get('Index', 0)) for t in tracks]
        all_same_index = len(set(track_indices)) <= 1 and len(tracks) > 1

        for track_num, track in enumerate(tracks):
            # Use track position if all indices are the same (workaround for buggy data)
            if all_same_index:
                bone_index = track_num
            else:
                bone_index = int(track.get('Index', 0))

            track_data = {
                'bone_index': bone_index,
                'keyframes': []
            }

            for keyframe in track.findall('KeyFrame'):
                kf_data = {
                    'time': float(keyframe.get('Time', 0)),
                    'translate': [0, 0, 0],
                    'rotate': [0, 0, 0, 1],
                    'scale': [1, 1, 1]
                }

                translate = keyframe.find('Translate')
                if translate is not None and translate.text:
                    kf_data['translate'] = [float(x) for x in translate.text.split(',')]
                rotate = keyframe.find('Rotate')
                if rotate is not None and rotate.text:
                    kf_data['rotate'] = [float(x) for x in rotate.text.split(',')]
                scale = keyframe.find('Scale')
                if scale is not None and scale.text:
                    # Handle malformed scale values (NaN, huge numbers)
                    try:
                        scale_vals = []
                        for x in scale.text.split(','):
                            try:
                                val = float(x)
                                if abs(val) > 1000 or 'QNAN' in x.upper() or 'INF' in x.upper():
                                    val = 1.0
                            except:
                                val = 1.0
                            scale_vals.append(val)
                        kf_data['scale'] = scale_vals[:3] if len(scale_vals) >= 3 else [1, 1, 1]
                    except:
                        kf_data['scale'] = [1, 1, 1]

                track_data['keyframes'].append(kf_data)

            seq_data['tracks'].append(track_data)

        data['sequences'].append(seq_data)

    return data


def create_gltf(xmsh_data: dict, output_path: Path, texture_dir: Optional[Path] = None, extra_texture_dir: Optional[Path] = None):
    """Create a glTF file from parsed XMSH data."""

    gltf = {
        "asset": {"version": "2.0", "generator": "wandern-xmsh-converter"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [],
        "meshes": [],
        "accessors": [],
        "bufferViews": [],
        "buffers": [],
        "materials": [],
        "textures": [],
        "images": [],
        "samplers": [{"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 10497}]
    }

    # Binary data buffer
    binary_data = bytearray()

    def add_buffer_view(data_bytes: bytes, target: Optional[int] = None) -> int:
        """Add a buffer view and return its index."""
        # Align to 4 bytes
        while len(binary_data) % 4 != 0:
            binary_data.append(0)

        offset = len(binary_data)
        binary_data.extend(data_bytes)

        view = {
            "buffer": 0,
            "byteOffset": offset,
            "byteLength": len(data_bytes)
        }
        if target is not None:
            view["target"] = target

        gltf["bufferViews"].append(view)
        return len(gltf["bufferViews"]) - 1

    def add_accessor(buffer_view: int, component_type: int, count: int,
                     accessor_type: str, min_vals: list = None, max_vals: list = None) -> int:
        """Add an accessor and return its index."""
        accessor = {
            "bufferView": buffer_view,
            "componentType": component_type,
            "count": count,
            "type": accessor_type
        }
        if min_vals is not None:
            accessor["min"] = min_vals
        if max_vals is not None:
            accessor["max"] = max_vals

        gltf["accessors"].append(accessor)
        return len(gltf["accessors"]) - 1

    # Track materials by texture file
    material_map = {}

    def get_or_create_material(texture_file: Optional[str]) -> int:
        """Get or create a material for a texture file."""
        if texture_file is None:
            texture_file = "_default_"

        if texture_file in material_map:
            return material_map[texture_file]

        mat_index = len(gltf["materials"])

        material = {
            "name": texture_file.replace('.bmp', '').replace('.BMP', ''),
            "pbrMetallicRoughness": {
                "metallicFactor": 0.0,
                "roughnessFactor": 0.8
            }
        }

        # If we have a texture file, reference it
        if texture_file != "_default_" and texture_dir is not None:
            # Look for the texture file in primary texture dir
            tex_path = texture_dir / texture_file
            if not tex_path.exists():
                tex_path = texture_dir / texture_file.lower()
            if not tex_path.exists():
                tex_path = texture_dir / texture_file.upper()
            # Also check extra texture dir (e.g., global Textures folder)
            if not tex_path.exists() and extra_texture_dir is not None:
                tex_path = extra_texture_dir / texture_file
                if not tex_path.exists():
                    tex_path = extra_texture_dir / texture_file.lower()
                if not tex_path.exists():
                    tex_path = extra_texture_dir / texture_file.upper()

            if tex_path.exists():
                # Check for separate alpha texture (e.g., texture_alpha.bmp)
                base_name = tex_path.stem
                alpha_path = tex_path.parent / f"{base_name}_alpha.bmp"
                if not alpha_path.exists():
                    alpha_path = tex_path.parent / f"{base_name}_alpha.BMP"

                final_texture_name = texture_file
                has_alpha = False

                if alpha_path.exists() and HAS_PIL:
                    # Combine color and alpha into PNG
                    png_name = base_name + ".png"
                    png_path = output_path.parent / png_name
                    if combine_color_and_alpha(tex_path, alpha_path, png_path):
                        final_texture_name = png_name
                        has_alpha = True
                        print(f"  Combined {texture_file} + {alpha_path.name} -> {png_name}")

                # Add image reference
                img_index = len(gltf["images"])
                gltf["images"].append({"uri": final_texture_name})

                tex_index = len(gltf["textures"])
                gltf["textures"].append({"sampler": 0, "source": img_index})

                material["pbrMetallicRoughness"]["baseColorTexture"] = {"index": tex_index}

                # Set alpha mode if we have alpha
                if has_alpha:
                    material["alphaMode"] = "BLEND"
                    material["doubleSided"] = True

        gltf["materials"].append(material)
        material_map[texture_file] = mat_index
        return mat_index

    # Process meshes
    if not xmsh_data['meshes']:
        print("Warning: No meshes found in XMSH file")
        return

    mesh_data = xmsh_data['meshes'][0]  # Use first mesh

    if not mesh_data['vertices']:
        print("Warning: No vertices found")
        return

    # Build vertex arrays
    positions = []
    normals = []
    texcoords = []
    joints = []
    weights = []

    pos_min = [float('inf')] * 3
    pos_max = [float('-inf')] * 3

    for v in mesh_data['vertices']:
        pos = v['position']
        positions.extend(pos)
        for i in range(3):
            pos_min[i] = min(pos_min[i], pos[i])
            pos_max[i] = max(pos_max[i], pos[i])

        normals.extend(v['normal'])
        texcoords.extend(v['texcoord'])
        joints.extend(v['joints'])
        weights.extend(v['weights'])

    num_vertices = len(mesh_data['vertices'])

    # Add position data
    pos_bytes = struct.pack(f'{len(positions)}f', *positions)
    pos_view = add_buffer_view(pos_bytes, 34962)  # ARRAY_BUFFER
    pos_accessor = add_accessor(pos_view, 5126, num_vertices, "VEC3", pos_min, pos_max)

    # Add normal data
    norm_bytes = struct.pack(f'{len(normals)}f', *normals)
    norm_view = add_buffer_view(norm_bytes, 34962)
    norm_accessor = add_accessor(norm_view, 5126, num_vertices, "VEC3")

    # Add texcoord data
    tex_bytes = struct.pack(f'{len(texcoords)}f', *texcoords)
    tex_view = add_buffer_view(tex_bytes, 34962)
    tex_accessor = add_accessor(tex_view, 5126, num_vertices, "VEC2")

    # Add joint indices (as unsigned bytes)
    joint_bytes = struct.pack(f'{len(joints)}B', *[j & 0xFF for j in joints])
    joint_view = add_buffer_view(joint_bytes, 34962)
    joint_accessor = add_accessor(joint_view, 5121, num_vertices, "VEC4")

    # Add weights
    weight_bytes = struct.pack(f'{len(weights)}f', *weights)
    weight_view = add_buffer_view(weight_bytes, 34962)
    weight_accessor = add_accessor(weight_view, 5126, num_vertices, "VEC4")

    # Create mesh with primitives for each submesh
    mesh = {"name": output_path.stem, "primitives": []}

    for submesh in mesh_data['submeshes']:
        if not submesh['indices']:
            continue

        # Add index data
        idx_bytes = struct.pack(f'{len(submesh["indices"])}H', *submesh['indices'])
        idx_view = add_buffer_view(idx_bytes, 34963)  # ELEMENT_ARRAY_BUFFER
        idx_accessor = add_accessor(idx_view, 5123, len(submesh['indices']), "SCALAR")

        primitive = {
            "attributes": {
                "POSITION": pos_accessor,
                "NORMAL": norm_accessor,
                "TEXCOORD_0": tex_accessor
            },
            "indices": idx_accessor,
            "material": get_or_create_material(submesh['material'])
        }

        # Add skinning attributes if we have a skeleton
        if xmsh_data['skeleton']:
            primitive["attributes"]["JOINTS_0"] = joint_accessor
            primitive["attributes"]["WEIGHTS_0"] = weight_accessor

        mesh["primitives"].append(primitive)

    gltf["meshes"].append(mesh)

    # Create mesh node FIRST (node 0)
    mesh_node = {
        "name": output_path.stem,
        "mesh": 0
    }
    gltf["nodes"].append(mesh_node)  # This is node 0

    # Create skeleton if present
    skin_index = None
    bone_node_offset = 1  # Bones start at node 1

    if xmsh_data['skeleton'] and len(xmsh_data['skeleton']) > 0:
        bones = xmsh_data['skeleton']
        num_bones = len(bones)

        # Create nodes for each bone (these will be nodes 1, 2, 3, ...)
        for bone in bones:
            bone_node = {
                "name": bone['name'],
                "translation": bone['translate'],
                "rotation": bone['rotate'],
                "scale": bone['scale']
            }
            gltf["nodes"].append(bone_node)

        # Set up parent-child relationships
        root_bones = []
        for bone in bones:
            bone_node_idx = bone_node_offset + bone['index']
            if bone['parent'] >= 0:
                parent_node_idx = bone_node_offset + bone['parent']
                if "children" not in gltf["nodes"][parent_node_idx]:
                    gltf["nodes"][parent_node_idx]["children"] = []
                gltf["nodes"][parent_node_idx]["children"].append(bone_node_idx)
            else:
                root_bones.append(bone_node_idx)

        # Add root bones as children of mesh node
        if root_bones:
            mesh_node["children"] = root_bones

        # Calculate world transforms for each bone
        world_transforms = {}
        def get_world_transform(bone_idx):
            if bone_idx in world_transforms:
                return world_transforms[bone_idx]

            bone = bones[bone_idx]
            local = make_transform_matrix(bone['translate'], bone['rotate'], bone['scale'])

            if bone['parent'] >= 0:
                parent_world = get_world_transform(bone['parent'])
                world = multiply_matrices(parent_world, local)
            else:
                world = local

            world_transforms[bone_idx] = world
            return world

        # Create inverse bind matrices
        ibm_data = []
        for i in range(num_bones):
            world = get_world_transform(i)
            ibm = invert_matrix(world)
            ibm_data.extend(ibm)

        ibm_bytes = struct.pack(f'{len(ibm_data)}f', *ibm_data)
        ibm_view = add_buffer_view(ibm_bytes)
        ibm_accessor = add_accessor(ibm_view, 5126, num_bones, "MAT4")

        # Create skin
        skin = {
            "inverseBindMatrices": ibm_accessor,
            "joints": list(range(bone_node_offset, bone_node_offset + num_bones))
        }
        if root_bones:
            skin["skeleton"] = root_bones[0]

        gltf["skins"] = [skin]
        skin_index = 0
        mesh_node["skin"] = skin_index

    # Update scene to reference mesh node
    gltf["scenes"][0]["nodes"] = [0]

    # Animations that should loop (Godot uses -loop suffix as import hint)
    LOOPING_ANIMATIONS = {'idle', 'walk', 'run', 'roll'}

    # Add animations
    if xmsh_data['sequences']:
        gltf["animations"] = []

        for seq in xmsh_data['sequences']:
            if not seq['tracks']:
                continue

            # Add -loop suffix to animations that should loop
            anim_name = seq['name']
            if anim_name.lower() in LOOPING_ANIMATIONS:
                anim_name = anim_name + "-loop"

            animation = {
                "name": anim_name,
                "channels": [],
                "samplers": []
            }

            for track in seq['tracks']:
                if not track['keyframes']:
                    continue

                bone_node_idx = 1 + track['bone_index']  # +1 for mesh node

                # Extract keyframe data
                times = [kf['time'] for kf in track['keyframes']]
                translations = []
                rotations = []
                scales = []

                for kf in track['keyframes']:
                    translations.extend(kf['translate'])
                    rotations.extend(kf['rotate'])
                    # Sanitize scale values
                    scale = kf['scale']
                    sanitized_scale = []
                    for s in scale:
                        if abs(s) > 100 or s != s:  # NaN check
                            s = 1.0
                        sanitized_scale.append(s)
                    scales.extend(sanitized_scale)

                num_keyframes = len(times)
                if num_keyframes == 0:
                    continue

                # Time accessor
                time_bytes = struct.pack(f'{num_keyframes}f', *times)
                time_view = add_buffer_view(time_bytes)
                time_accessor = add_accessor(time_view, 5126, num_keyframes, "SCALAR",
                                           [min(times)], [max(times)])

                sampler_base = len(animation["samplers"])

                # Translation sampler
                trans_bytes = struct.pack(f'{len(translations)}f', *translations)
                trans_view = add_buffer_view(trans_bytes)
                trans_accessor = add_accessor(trans_view, 5126, num_keyframes, "VEC3")

                animation["samplers"].append({
                    "input": time_accessor,
                    "output": trans_accessor,
                    "interpolation": "LINEAR"
                })
                animation["channels"].append({
                    "sampler": sampler_base,
                    "target": {"node": bone_node_idx, "path": "translation"}
                })

                # Rotation sampler
                rot_bytes = struct.pack(f'{len(rotations)}f', *rotations)
                rot_view = add_buffer_view(rot_bytes)
                rot_accessor = add_accessor(rot_view, 5126, num_keyframes, "VEC4")

                animation["samplers"].append({
                    "input": time_accessor,
                    "output": rot_accessor,
                    "interpolation": "LINEAR"
                })
                animation["channels"].append({
                    "sampler": sampler_base + 1,
                    "target": {"node": bone_node_idx, "path": "rotation"}
                })

                # Skip scale animation - it's typically constant at 1,1,1
                # and can cause issues with some importers

            if animation["channels"]:
                gltf["animations"].append(animation)

    # Finalize buffer
    gltf["buffers"] = [{"byteLength": len(binary_data)}]

    # Write GLB file
    gltf_json = json.dumps(gltf, separators=(',', ':'))

    # Pad JSON to 4-byte alignment
    while len(gltf_json) % 4 != 0:
        gltf_json += ' '

    json_bytes = gltf_json.encode('utf-8')

    # GLB header
    glb_header = struct.pack('<4sII', b'glTF', 2, 12 + 8 + len(json_bytes) + 8 + len(binary_data))
    json_chunk_header = struct.pack('<II', len(json_bytes), 0x4E4F534A)  # JSON
    bin_chunk_header = struct.pack('<II', len(binary_data), 0x004E4942)  # BIN

    with open(output_path, 'wb') as f:
        f.write(glb_header)
        f.write(json_chunk_header)
        f.write(json_bytes)
        f.write(bin_chunk_header)
        f.write(binary_data)

    print(f"Created: {output_path}")


def convert_single(input_path: Path, output_path: Path, texture_dir: Optional[Path] = None):
    """Convert a single XMSH file to glTF."""
    print(f"Converting: {input_path}")

    xmsh_data = parse_xmsh(input_path)

    # Primary texture directory is always the model's folder
    model_texture_dir = input_path.parent
    # Extra texture directory is the user-provided one (e.g., global Textures folder)
    extra_texture_dir = texture_dir if texture_dir != model_texture_dir else None

    create_gltf(xmsh_data, output_path, model_texture_dir, extra_texture_dir)


def convert_batch(input_dir: Path, output_dir: Path, texture_dir: Optional[Path] = None):
    """Convert all XMSH files in a directory tree."""
    input_dir = Path(input_dir)
    output_dir = Path(output_dir)

    xmsh_files = list(input_dir.rglob('*.xmsh'))
    print(f"Found {len(xmsh_files)} XMSH files")

    for xmsh_file in xmsh_files:
        # Preserve directory structure
        rel_path = xmsh_file.relative_to(input_dir)
        output_path = output_dir / rel_path.with_suffix('.glb')
        output_path.parent.mkdir(parents=True, exist_ok=True)

        # Use provided texture_dir or fall back to model's parent directory
        tex_dir = texture_dir if texture_dir else xmsh_file.parent

        # Copy textures from texture directory
        for tex_file in tex_dir.glob('*.bmp'):
            tex_dest = output_path.parent / tex_file.name
            if not tex_dest.exists():
                shutil.copy2(tex_file, tex_dest)
        for tex_file in tex_dir.glob('*.BMP'):
            tex_dest = output_path.parent / tex_file.name
            if not tex_dest.exists():
                shutil.copy2(tex_file, tex_dest)

        try:
            convert_single(xmsh_file, output_path, tex_dir)
        except Exception as e:
            print(f"Error converting {xmsh_file}: {e}")


def main():
    parser = argparse.ArgumentParser(description='Convert XMSH files to glTF')
    parser.add_argument('--batch', action='store_true', help='Batch convert directory')
    parser.add_argument('--texture-dir', '-t', help='Directory to search for textures')
    parser.add_argument('input', help='Input XMSH file or directory')
    parser.add_argument('output', help='Output GLB file or directory')

    args = parser.parse_args()

    texture_dir = Path(args.texture_dir) if args.texture_dir else None

    if args.batch:
        convert_batch(Path(args.input), Path(args.output), texture_dir)
    else:
        convert_single(Path(args.input), Path(args.output), texture_dir)


if __name__ == '__main__':
    main()
