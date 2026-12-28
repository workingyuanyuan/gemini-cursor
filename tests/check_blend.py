"""Verify the saved project against the tightly packed GLB produced by tools/bake.py."""
import argparse
from pathlib import Path
import json
import struct
import sys

import bpy
from mathutils import Matrix, Quaternion
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
MODELS = {'gemini': 'Gemini', 'cat': 'GeminiCat', 'dragon': 'WhiteDragon'}


def read_glb(model):
    data = model.read_bytes()
    length, = struct.unpack_from('<I', data, 12)
    doc = json.loads(data[20:20 + length])
    arrays = []
    for attribute in doc['accessors']:
        view = doc['bufferViews'][attribute['bufferView']]
        dtype = {5126: '<f4', 5125: '<u4', 5121: 'u1'}[attribute['componentType']]
        offset = 28 + length + view['byteOffset']
        values = np.frombuffer(data, dtype, view['byteLength'] // np.dtype(dtype).itemsize, offset)
        arrays.append(values.reshape(attribute['count'], -1))
    return doc, arrays


def coordinates(mesh):
    values = np.empty(len(mesh.vertices) * 3, dtype='f')
    mesh.vertices.foreach_get('co', values)
    return values.reshape(-1, 3)


def blender_axes(vertices):
    return vertices[:, [0, 2, 1]] * [1, -1, 1]


def check(model):
    bpy.ops.wm.open_mainfile(filepath=str(model.with_suffix('.blend')), load_ui=True)
    rig = bpy.context.active_object
    body, = rig.children
    mesh = body.data
    scene = bpy.context.scene
    assert not bpy.utils.blend_paths()
    assert len(bpy.data.actions) == 16
    assert rig.animation_data.action.name == 'Idle' and scene.frame_current == 0
    assert scene.render.fps == 30 and rig.select_get()
    layout, = (a.spaces.active for a in bpy.data.screens['Layout'].areas if a.type == 'VIEW_3D')
    assert layout.shading.color_type == 'VERTEX' and not layout.overlay.show_overlays
    assert any(a.type == 'DOPESHEET_EDITOR' and a.spaces.active.mode == 'ACTION'
               for a in bpy.data.screens['Animation'].areas)
    for side in ('.L', '.R'):
        assert min(rig.pose.bones['Eye' + side].scale) > .99
        assert max(rig.pose.bones['Lid' + side].scale) < .01

    doc, arrays = read_glb(model)
    primitive = doc['meshes'][0]['primitives'][0]
    attributes = {k: arrays[i] for k, i in primitive['attributes'].items()}
    positions = attributes['POSITION']
    np.testing.assert_allclose(coordinates(mesh), blender_axes(positions), atol=1e-6)
    indices = np.empty(len(mesh.loops), dtype='i')
    mesh.loops.foreach_get('vertex_index', indices)
    np.testing.assert_array_equal(indices, arrays[primitive['indices']].ravel())
    rgba = np.empty(len(indices) * 4, dtype='f')
    mesh.color_attributes.active_color.data.foreach_get('color', rgba)
    np.testing.assert_allclose(rgba.reshape(-1, 4), attributes['COLOR_0'][indices], atol=1e-6)

    # Evaluate GLB joint transforms independently of Blender's choice of bone
    # axes. Compare every skinned vertex at two samples, including Idle's blink.
    skin = doc['skins'][0]
    inverse_bind = arrays[skin['inverseBindMatrices']].reshape(-1, 4, 4).transpose(0, 2, 1)
    nodes = [doc['nodes'][i] for i in skin['joints']]
    parents = {j: i for i, node in enumerate(nodes) for j in node.get('children', [])}
    bone_names = {n['name'] for n in nodes}
    weighted_names = {nodes[i]['name'] for i in attributes['JOINTS_0'][attributes['WEIGHTS_0'] > 0]}
    assert set(rig.data.bones.keys()) == bone_names
    assert weighted_names <= set(body.vertex_groups.keys()) <= bone_names
    if model.stem == 'Gemini':
        assert len(bone_names) == 49 and set(body.vertex_groups.keys()) == bone_names
    if model.stem == 'WhiteDragon':
        for side in ('.L', '.R'):
            wing = rig.data.bones['Wing' + side]
            tip = rig.data.bones['WingTip' + side]
            assert wing.parent.name == 'Chest' and tip.parent == wing
            assert 'Wings' in tip.collections and 'Wings' in wing.collections
    for i, node in enumerate(nodes):
        parent = rig.data.bones[node['name']].parent
        assert (parent.name if parent else None) == (nodes[parents[i]]['name'] if i in parents else None)
    groups = {i: body.vertex_groups[n['name']].index for i, n in enumerate(nodes)
              if n['name'] in weighted_names}
    for vertex, ids, weights in zip(mesh.vertices, attributes['JOINTS_0'], attributes['WEIGHTS_0']):
        expected = {groups[j]: w for j, w in zip(ids, weights) if w}
        actual = {g.group: round(255 * g.weight) for g in vertex.groups if g.weight}
        assert expected == actual, vertex.index
    homogeneous = np.column_stack((positions, np.ones(len(positions))))
    assert {a['name'] for a in doc['animations']} == set(bpy.data.actions.keys())
    for clip in doc['animations']:
        action = bpy.data.actions[clip['name']]
        assert action.use_fake_user
        rig.animation_data.action = action
        count = max(len(arrays[s['input']]) for s in clip['samplers'])
        assert np.allclose(action.frame_range, [0, count - 1])
        samples = [0, round(.36 * (count - 1))]
        if model.stem in ('GeminiCat', 'WhiteDragon') and action.name in ('Left', 'Right', 'Both'):
            samples.append(2)
        for frame in samples:
            pose = [dict(translation=n['translation'], rotation=n.get('rotation', (0, 0, 0, 1)),
                         scale=n.get('scale', (1, 1, 1))) for n in nodes]
            for channel in clip['channels']:
                target = channel['target']
                values = arrays[clip['samplers'][channel['sampler']]['output']]
                pose[target['node']][target['path']] = values[frame if len(values) > 1 else 0]
            matrices = []
            for i, joint in enumerate(pose):
                x, y, z, w = joint['rotation']
                local = Matrix.LocRotScale(joint['translation'], Quaternion((w, x, y, z)), joint['scale'])
                matrices.append(matrices[parents[i]] @ local if i in parents else local)
            transforms = (np.array(matrices) @ inverse_bind)[:, :3]
            expected = np.zeros_like(positions)
            for ids, weights in zip(attributes['JOINTS_0'].T, attributes['WEIGHTS_0'].T):
                mask = weights > 0
                moved = np.einsum('ijk,ik->ij', transforms[ids[mask]], homogeneous[mask])
                expected[mask] += moved * (weights[mask, None] / 255)
            scene.frame_set(frame)
            evaluated = body.evaluated_get(bpy.context.evaluated_depsgraph_get())
            actual = coordinates(evaluated.data)
            np.testing.assert_allclose(actual, blender_axes(expected), atol=5e-6,
                                       err_msg=f'{action.name} frame {frame}')
            if frame == 0:
                start = actual
            else:
                assert np.max(np.abs(start - actual)) > .001, action.name
    print(f'Checked {len(positions):,} vertices, {len(indices)//3:,} triangles, '
          f'{len(nodes)} joints and {len(bpy.data.actions)} actions in {model.stem}.blend')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('model', nargs='?', choices=MODELS, default='gemini')
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else [])
    check(ROOT / 'models' / (MODELS[args.model] + '.glb'))
