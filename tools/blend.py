"""Run after bake.py with blender -b --factory-startup --python-exit-code 1 -P tools/blend.py.

Append -- cat or -- dragon to create and verify GeminiCat.blend or WhiteDragon.blend.
"""
import argparse
from pathlib import Path
from math import pi
import runpy
import sys

import bpy
from mathutils import Quaternion

ROOT = Path(__file__).resolve().parents[1]
FPS = 30
MODELS = {'gemini': 'Gemini', 'cat': 'GeminiCat', 'dragon': 'WhiteDragon'}


def organize(rig):
    # The importer also stashes muted copies in the NLA. Keep a single
    # editable action per clip, protected even when switching actions.
    animation = rig.animation_data
    for action in bpy.data.actions:
        action.use_fake_user = True
    for track in list(animation.nla_tracks):
        animation.nla_tracks.remove(track)
    animation.action = bpy.data.actions['Idle']
    rig.show_in_front = True
    rig.data.display_type = 'STICK'

    groups = [
        ('Body', 'THEME04', 'Root Hips Spine Chest Head'),
        ('Arms', 'THEME03', 'Arm Sleeve Hand Pad'),
        ('Legs', 'THEME03', 'Thigh Shin Shoe'),
        ('Expression', 'THEME02', 'Eye Iris Lid Smile Mouth Ear'),
        ('Hair', 'THEME06', 'Ahoge Fringe Locks Ends Bun Tress Curl Wave Barrette'),
        ('Dress', 'THEME09', 'Skirt Hem Ribbon'),
        ('Tail', 'THEME05', 'Tail'),
        ('Wings', 'THEME06', 'Wing WingTip'),
    ]
    for label, palette, names in groups:
        bones = [bone for bone in rig.data.bones if bone.name.split('.')[0] in names.split()]
        if not bones:
            continue
        collection = rig.data.collections.new(label)
        for bone in bones:
            collection.assign(bone)
            bone.color.palette = palette
    assert all(len(b.collections) == 1 for b in rig.data.bones)

    # glTF has no tips. Shorten oversized leaf bones without changing
    # pivots, rest orientations, parenting or animation.
    bpy.ops.object.mode_set(mode='EDIT')
    for bone in rig.data.edit_bones:
        if not bone.children:
            bone.length = min(bone.length, .055)
    bpy.ops.object.mode_set(mode='OBJECT')


def workspaces(model_name):
    view_angle = {'GeminiCat': 39, 'WhiteDragon': 28}.get(model_name, 0)
    # Layout opens on the character. Animation pairs the same preview with
    # a rig view and the action picker on the selected armature.
    for name in ('Layout', 'Animation', 'Modeling'):
        screen = bpy.data.screens[name]
        views = [a for a in screen.areas if a.type == 'VIEW_3D']
        for area in views:
            controls = name == 'Modeling' or (name == 'Animation' and area == min(views, key=lambda a: a.width))
            space = area.spaces.active
            space.shading.type = 'SOLID'
            space.shading.light = 'STUDIO'
            if view_angle:
                space.shading.light = 'FLAT'
            else:
                space.shading.studio_light = 'paint.sl'
            space.shading.color_type = 'VERTEX'
            space.shading.show_specular_highlight = False
            space.overlay.show_overlays = controls
            space.overlay.show_relationship_lines = False
            space.overlay.show_cursor = False
            space.overlay.show_floor = False
            space.overlay.show_axis_x = False
            space.overlay.show_axis_y = False
            view = space.region_3d
            view.view_rotation = Quaternion((1, 0, 0), pi / 2)
            if view_angle:
                view.view_rotation = Quaternion((0, 0, 1), view_angle * pi / 180) @ view.view_rotation
            view.view_perspective = 'ORTHO'
            view.view_location = (.025, 0, .5)
            view.view_distance = .99 * max(1, area.width / area.height)
        if name == 'Animation':
            for area in screen.areas:
                if area.type == 'DOPESHEET_EDITOR':
                    area.spaces.active.ui_mode = 'ACTION'


def build(model):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.preferences.filepaths.save_version = 0
    scene = bpy.context.scene
    scene.render.fps = FPS
    scene.view_settings.view_transform = 'Standard'
    quadruped = model.stem in ('GeminiCat', 'WhiteDragon')
    bpy.ops.import_scene.gltf(filepath=str(model), disable_bone_shape=True,
                              bone_heuristic='TEMPERANCE' if quadruped else 'FORTUNE')
    rig, = (o for o in scene.objects if o.type == 'ARMATURE')
    bpy.ops.object.select_all(action='DESELECT')
    bpy.context.view_layer.objects.active = rig
    rig.select_set(True)
    organize(rig)
    scene.frame_start = 0
    scene.frame_end = round(rig.animation_data.action.frame_range[1]) - 1
    scene.frame_set(0)
    workspaces(model.stem)
    bpy.ops.wm.save_as_mainfile(filepath=str(model.with_suffix('.blend')), compress=True)


if __name__ == '__main__':
    if not bpy.app.background:
        raise RuntimeError('Run this script in background mode (-b).')
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('model', nargs='?', choices=MODELS, default='gemini')
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else [])
    model = ROOT / 'models' / (MODELS[args.model] + '.glb')
    build(model)
    check = runpy.run_path(str(ROOT / 'tests' / 'check_blend.py'))['check']
    check(model)
