#!/usr/bin/env python3
"""Export a Godot scene's CameraAnimation player and .dialogue file to a BFE cutscene.

The output is a passive ``bfe-cutscene-v1`` BEAL data file usable by the
cutscene editor and runtime playback:

* every non-RESET clip in the scene's ``CameraAnimation`` AnimationPlayer is
  mapped to camera shots (position/rotation/fov tracks become eased camera
  tweens) and actor-track keys (actor position/rotation tracks);
* dialogue lines become speech events (``[wait=]`` and ``*shake*`` markup
  becomes typed speech sockets), and the dialogue's cutscene beats are followed
  in order: ``play_anim`` clips, ``wait``, camera switches, ``move_to_name``,
  ``walk_chara_name``, ``turn_to_name``, ``set_cam_fov_name``, character
  animation/teleports, and blocking fades;
* AnimationPlayer value tracks are evaluated with Godot's key transitions and
  update modes, including camera ``camera_3d_resource:fov`` tracks, actor-body
  tracks and skeletal animation clip tracks;
* PhantomCamera follow/look-at targets and actor/script ``@onready`` aliases are
  resolved so switch shots and tracked cameras use the pose the game actually
  shows;
* dialogue labels are ordered by the unconditional jump chain from the scene's
  starting label, then unvisited labels are appended. AnimationPlayer clips not
  referenced by dialogue are omitted unless ``--include-unreferenced`` is passed.

Usage:
  tools/tscn_cutscene_export.py SCENE.tscn --res-root GODOT_PROJECT --output OUT.beal
      [--dialogue FILE.dialogue] [--title TITLE] [--include-unreferenced]
"""
from __future__ import annotations

import argparse
import math
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tscn_to_beal as tscn


# --------------------------------------------------------------------- helpers

def is_call(v, name=None):
    return isinstance(v, tscn.Call) and (name is None or v.name == name)


def cv_value(v):
    if v is None or isinstance(v, (bool, int, float, str)):
        return v
    if isinstance(v, tscn.Number):
        return v.value
    if isinstance(v, tscn.StringName):
        return v.value
    if isinstance(v, tscn.NodePathLiteral):
        return v.value
    if isinstance(v, tscn.Symbol):
        return v.name
    if isinstance(v, tscn.Call):
        return [v.name] + [cv_value(a) for a in v.args]
    if isinstance(v, tscn.Array):
        return [cv_value(x) for x in v.elements]
    if isinstance(v, tscn.Dict):
        out = {}
        for key, value in v.entries:
            out[str(cv_value(key))] = cv_value(value)
        return out
    if isinstance(v, list):
        return [cv_value(x) for x in v]
    return v


def as_ext(v):
    if is_call(v, 'ExtResource') and v.args:
        return cv_value(v.args[0])
    return None


def as_sub(v):
    if is_call(v, 'SubResource') and v.args:
        return cv_value(v.args[0])
    return None


def vec3(v):
    if is_call(v, 'Vector3') and len(v.args) >= 3:
        return [float(cv_value(v.args[0])), float(cv_value(v.args[1])),
                float(cv_value(v.args[2]))]
    if isinstance(v, (list, tuple)) and v and v[0] == 'Vector3' and len(v) >= 4:
        return [float(v[1]), float(v[2]), float(v[3])]
    if isinstance(v, (list, tuple)) and len(v) >= 3 and all(isinstance(x, (int, float)) for x in v[:3]):
        return [float(v[0]), float(v[1]), float(v[2])]
    return None


def pack_array(v):
    """Unwrap PackedFloat32Array / PackedStringArray / Array into a Python list."""
    if isinstance(v, tscn.Call):
        return [cv_value(a) for a in v.args]
    if isinstance(v, tscn.Array):
        return [cv_value(a) for a in v.elements]
    if isinstance(v, list):
        # cv_value() turns packed array Calls into ["PackedFloat32Array", ...].
        if v and isinstance(v[0], str) and v[0].startswith('Packed') or                 (v and v[0] in ('array', 'typed-array')):
            return v[1:]
        return v
    return []


def clean_num(x, digits=5):
    if not isinstance(x, (int, float)) or isinstance(x, bool):
        return x
    r = round(float(x), digits)
    if r == 0:
        return 0.0
    return r


def clamp(x, lo, hi):
    return lo if x < lo else hi if x > hi else x


# --------------------------------------------------------------- scene parsing

class Scene:
    def __init__(self, path, res_root):
        self.path = path
        self.res_root = res_root
        with open(path, 'r', encoding='utf-8') as handle:
            text = handle.read()
        self.sections = tscn.read_sections(text, path)
        self.ext = {}
        self.subs = {}
        self.nodes = []          # scene node order
        self.node_by_path = {}
        self.root_node = None
        for section in self.sections:
            raw_attrs = dict(section.attrs)
            attrs = {k: cv_value(v) for k, v in section.attrs}
            props = {k: cv_value(v) for k, v in section.properties}
            raw_props = dict(section.properties)
            if section.tag == 'ext_resource':
                self.ext[attrs.get('id')] = {
                    'type': attrs.get('type'), 'path': attrs.get('path'),
                    'uid': attrs.get('uid'),
                }
            elif section.tag == 'sub_resource':
                self.subs[attrs.get('id')] = {
                    'type': attrs.get('type'), 'props': props,
                    'raw_props': raw_props,
                }
            elif section.tag == 'node':
                node = {
                    'attrs': attrs, 'props': props, 'raw_props': raw_props,
                    'name': attrs.get('name'), 'type': attrs.get('type'),
                    'parent': attrs.get('parent'),
                    'instance': as_ext(raw_attrs.get('instance')),
                }
                if node['parent'] is None:
                    node['path'] = ''
                    self.root_node = node
                elif node['parent'] == '.':
                    node['path'] = node['name']
                else:
                    node['path'] = node['parent'] + '/' + node['name']
                self.nodes.append(node)
                if node['path']:
                    self.node_by_path[node['path']] = node
        self.script_aliases = {}
        self._load_script_aliases()
        self.camera_nodes = {}
        self.actor_nodes = {}
        self._classify_nodes()
        self.animations = {}
        self.animation_order = []
        self._load_animations()
        self.base_poses = {}
        self._load_base_poses()

    def res_path(self, res):
        if not res:
            return None
        if res.startswith('res://'):
            return os.path.join(self.res_root, res[6:])
        return res

    def ext_path(self, node, prop):
        eid = as_ext(node['raw_props'].get(prop))
        if eid and eid in self.ext:
            return self.ext[eid]['path']
        return None

    def _load_script_aliases(self):
        script_res = self.ext_path(self.root_node, 'script') if self.root_node else None
        path = self.res_path(script_res)
        seen = set()
        pat = re.compile(r'@onready\s+var\s+(\w+)(?:\s*:\s*[\w\[\]]+)?\s*=\s*\$"([^"]+)"|@onready\s+var\s+(\w+)(?:\s*:\s*[\w\[\]]+)?\s*=\s*\$([\w/\-\.]+)')
        while path and path not in seen and os.path.isfile(path):
            seen.add(path)
            with open(path, 'r', encoding='utf-8') as handle:
                text = handle.read()
            for match in pat.finditer(text):
                if match.group(1):
                    self.script_aliases.setdefault(match.group(1), match.group(2).lstrip('/'))
                elif match.group(3):
                    self.script_aliases.setdefault(match.group(3), match.group(4).lstrip('/'))
            ext = re.search(r'^extends\s+"([^"]+)"', text, re.M)
            if not ext:
                break
            ext_res = ext.group(1)
            path = self.res_path(ext_res) if ext_res.startswith('res://') else os.path.join(os.path.dirname(path), ext_res)
        self.node_name_map = {}
        for node in self.nodes:
            if node['path']:
                self.node_name_map.setdefault(node['name'], node['path'])

    def _classify_nodes(self):
        for node in self.nodes:
            path = node['path']
            if not path:
                continue
            p = node['props']
            script_res = self.ext_path(node, 'script')
            if script_res and script_res.endswith('phantom_camera_3d.gd'):
                self.camera_nodes[path] = node
            elif node['type'] == 'Camera3D':
                self.camera_nodes[path] = node
            inst = node['instance']
            if inst and inst in self.ext:
                epath = self.ext[inst].get('path') or ''
                if '/actors/actor' in epath or epath.rsplit('/', 1)[-1].startswith('actor_'):
                    self.actor_nodes[path] = node

    def node_world_transform(self, path):
        if not path:
            return IDENTITY[:]
        node = self.node_by_path.get(path)
        if not node:
            return IDENTITY[:]
        local = self.base_local_transform(path)
        if node['props'].get('top_level') is True:
            return local
        parent = node['parent']
        if not parent or parent == '.':
            return local
        return mat_mul(self.node_world_transform(parent), local)

    def base_local_transform(self, path):
        node = self.node_by_path.get(path)
        base = mat_from_transform(node['props'].get('transform')) if node else IDENTITY[:]
        reset = self.animations.get('RESET')
        if reset:
            pos_track = reset.get('by_key', {}).get((path, 'position'))
            rot_track = reset.get('by_key', {}).get((path, 'rotation'))
            if pos_track:
                p = sample_track(pos_track, 0.0)
                if p is not None:
                    base[9:12] = p
            if rot_track:
                r = sample_track(rot_track, 0.0)
                if r is not None:
                    rm = euler_matrix(r[0], r[1], r[2])
                    base[0:9] = rm
        return base

    def _load_base_poses(self):
        self.base_poses = {}
        for path in set(list(self.camera_nodes.keys()) + list(self.actor_nodes.keys())):
            self.base_poses[path] = self.node_world_transform(path)

    def camera_base_state(self, path):
        node = self.camera_nodes.get(path)
        if not node:
            return None
        world = self.node_world_transform(path)
        fov = self.camera_base_fov(path)
        return camera_state_from_world(world, fov)

    def camera_base_fov(self, path):
        node = self.camera_nodes.get(path)
        if not node:
            return 75.0
        reset = self.animations.get('RESET')
        if reset:
            fov_track = reset.get('by_key', {}).get((path, 'fov'))
            if fov_track:
                value = sample_track(fov_track, 0.0)
                if value is not None:
                    return clamp(float(value), 10.0, 160.0)
        sid = as_sub(node['raw_props'].get('camera_3d_resource'))
        if sid and sid in self.subs:
            fov = self.subs[sid]['props'].get('fov')
            if isinstance(fov, (int, float)):
                return clamp(float(fov), 10.0, 160.0)
        return 75.0

    def _load_animations(self):
        # Find the CameraAnimation node (or the AnimationPlayer with libraries).
        player = self.node_by_path.get('CameraAnimation')
        if player is None:
            for node in self.nodes:
                if node['type'] == 'AnimationPlayer':
                    player = node
                    break
        libraries = []
        if player:
            for key, raw in player['raw_props'].items():
                if key == 'libraries' or key.startswith('libraries/'):
                    val = cv_value(raw)
                    if isinstance(val, dict):
                        for entry in val.values():
                            if isinstance(entry, list) and entry and entry[0] == 'SubResource':
                                libraries.append(entry[1])
                    elif isinstance(val, list) and val and val[0] == 'SubResource':
                        libraries.append(val[1])
                    elif isinstance(raw, tscn.Call) and raw.name == 'SubResource':
                        libraries.append(cv_value(raw.args[0]))
        seen = set()
        for lib_id in libraries:
            lib = self.subs.get(lib_id)
            if not lib or lib['type'] != 'AnimationLibrary':
                continue
            data = lib['props'].get('_data')
            if not isinstance(data, dict):
                continue
            for name, ref in data.items():
                if not (isinstance(ref, list) and len(ref) >= 2 and ref[0] == 'SubResource'):
                    continue
                anim_id = ref[1]
                if anim_id in seen:
                    continue
                anim = self.subs.get(anim_id)
                if not anim or anim['type'] != 'Animation':
                    continue
                seen.add(anim_id)
                parsed = parse_animation(anim['props'])
                self.animations[str(name)] = parsed
                self.animation_order.append(str(name))


IDENTITY = [1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0]


def mat_from_transform(value):
    if is_call(value, 'Transform3D') and len(value.args) >= 12:
        return [float(cv_value(a)) for a in value.args[:12]]
    if isinstance(value, list) and value and value[0] == 'Transform3D' and len(value) >= 13:
        return [float(x) for x in value[1:13]]
    return IDENTITY[:]


def mat_mul(a, b):
    a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11 = a
    b0, b1, b2, b3, b4, b5, b6, b7, b8, b9, b10, b11 = b
    return [
        a0*b0 + a1*b3 + a2*b6,
        a0*b1 + a1*b4 + a2*b7,
        a0*b2 + a1*b5 + a2*b8,
        a3*b0 + a4*b3 + a5*b6,
        a3*b1 + a4*b4 + a5*b7,
        a3*b2 + a4*b5 + a5*b8,
        a6*b0 + a7*b3 + a8*b6,
        a6*b1 + a7*b4 + a8*b7,
        a6*b2 + a7*b5 + a8*b8,
        a0*b9 + a1*b10 + a2*b11 + a9,
        a3*b9 + a4*b10 + a5*b11 + a10,
        a6*b9 + a7*b10 + a8*b11 + a11,
    ]


def mat_point(m, p):
    return [
        m[0]*p[0] + m[1]*p[1] + m[2]*p[2] + m[9],
        m[3]*p[0] + m[4]*p[1] + m[5]*p[2] + m[10],
        m[6]*p[0] + m[7]*p[1] + m[8]*p[2] + m[11],
    ]


def euler_matrix(x, y, z):
    # Godot Basis.from_euler default order YXZ: R = Ry(y) * Rx(x) * Rz(z).
    cx, sx = math.cos(x), math.sin(x)
    cy, sy = math.cos(y), math.sin(y)
    cz, sz = math.cos(z), math.sin(z)
    # Row-major standard active rotation matrices.
    ry = [[cy, 0.0, sy], [0.0, 1.0, 0.0], [-sy, 0.0, cy]]
    rx = [[1.0, 0.0, 0.0], [0.0, cx, -sx], [0.0, sx, cx]]
    rz = [[cz, -sz, 0.0], [sz, cz, 0.0], [0.0, 0.0, 1.0]]
    def mm(a, b):
        return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]
    r = mm(ry, mm(rx, rz))
    return [r[0][0], r[0][1], r[0][2], r[1][0], r[1][1], r[1][2], r[2][0], r[2][1], r[2][2]]


def matrix_forward(m):
    # Local -Z transformed by a row-major 3x3 basis: minus the third column.
    fx, fy, fz = -m[2], -m[5], -m[8]
    length = math.sqrt(fx*fx + fy*fy + fz*fz) or 1.0
    return [fx / length, fy / length, fz / length]


def yaw_from_matrix(m):
    return math.atan2(m[2], m[8])


def camera_state_from_world(world, fov):
    eye = [world[9], world[10], world[11]]
    forward = matrix_forward(world)
    dist = 5.0
    tx = eye[0] + forward[0] * dist
    ty = eye[1] + forward[1] * dist
    tz = eye[2] + forward[2] * dist
    yaw = math.atan2(-forward[0], -forward[2])
    pitch = math.asin(clamp(-forward[1], -0.999, 0.999))
    return {
        'yaw': yaw, 'pitch': pitch, 'distance': dist,
        'tx': tx, 'ty': ty, 'tz': tz,
        'fov': clamp(float(fov), 10.0, 160.0),
        'eye': eye, 'forward': forward,
    }


def euler_from_matrix(m):
    """Decompose a row-major YXZ basis into euler radians (x, y, z)."""
    x = math.asin(clamp(-m[5], -1.0, 1.0))
    y = math.atan2(m[2], m[8])
    z = math.atan2(m[3], m[4])
    return [x, y, z]


def matrix_from_pos_rot(pos, rot):
    return euler_matrix(rot[0], rot[1], rot[2]) + [pos[0], pos[1], pos[2]]


def mat_inverse(m):
    # Rigid transform inverse (rigid bases are orthonormal, unit scale).
    inv = [m[0], m[3], m[6], m[1], m[4], m[7], m[2], m[5], m[8]]
    t0, t1, t2 = m[9], m[10], m[11]
    tx = -(inv[0] * t0 + inv[1] * t1 + inv[2] * t2)
    ty = -(inv[3] * t0 + inv[4] * t1 + inv[5] * t2)
    tz = -(inv[6] * t0 + inv[7] * t1 + inv[8] * t2)
    return inv + [tx, ty, tz]


def nodepath_value(v):
    if isinstance(v, list) and v and v[0] == 'NodePath' and len(v) >= 2:
        return str(v[1])
    if isinstance(v, str):
        return v
    return None


def resolve_relative_node_path(base_path, rel):
    if not rel:
        return None
    if rel.startswith('/'):
        return rel.lstrip('/')
    parts = base_path.split('/')[:-1] if base_path else []
    for part in rel.split('/'):
        if part in ('', '.'):
            continue
        if part == '..':
            if parts:
                parts.pop()
        else:
            parts.append(part)
    return '/'.join(parts)


def paths_related(a, b):
    if not a or not b:
        return False
    return a == b or a.startswith(b + '/') or b.startswith(a + '/')


def look_at_basis(origin, target):
    dx = target[0] - origin[0]
    dy = target[1] - origin[1]
    dz = target[2] - origin[2]
    length = math.sqrt(dx * dx + dy * dy + dz * dz) or 1.0
    fx, fy, fz = dx / length, dy / length, dz / length
    # Camera looks along local -Z, so local +Z is opposite the view direction.
    zx, zy, zz = -fx, -fy, -fz
    upx, upy, upz = 0.0, 1.0, 0.0
    xx = upy * zz - upz * zy
    xy = upz * zx - upx * zz
    xz = upx * zy - upy * zx
    xl = math.sqrt(xx * xx + xy * xy + xz * xz) or 1.0
    xx, xy, xz = xx / xl, xy / xl, xz / xl
    yx = zy * xz - zz * xy
    yy = zz * xx - zx * xz
    yz = zx * xy - zy * xx
    return [xx, yx, zx,
            xy, yy, zy,
            xz, yz, zz]


def angle_delta(a, b):
    d = b - a
    while d > math.pi:
        d -= 2.0 * math.pi
    while d < -math.pi:
        d += 2.0 * math.pi
    return d


def nearest_angle(value, reference):
    return reference + angle_delta(reference, value)


CAMERA_FIELDS = ('yaw', 'pitch', 'distance', 'tx', 'ty', 'tz', 'fov')


def camera_states_close(a, b, eps=1e-4):
    if not a or not b:
        return a is b
    if abs(angle_delta(a['yaw'], b['yaw'])) > eps:
        return False
    for key in ('pitch', 'distance', 'tx', 'ty', 'tz', 'fov'):
        if abs(a[key] - b[key]) > eps:
            return False
    return True


def camera_state_distance(a, b):
    err = abs(angle_delta(a['yaw'], b['yaw'])) * 0.7
    err = max(err, abs(a['pitch'] - b['pitch']) * 0.7)
    err = max(err, abs(a['distance'] - b['distance']) * 0.5)
    err = max(err, abs(a['tx'] - b['tx']) * 0.15)
    err = max(err, abs(a['ty'] - b['ty']) * 0.15)
    err = max(err, abs(a['tz'] - b['tz']) * 0.15)
    err = max(err, abs(a['fov'] - b['fov']) / 75.0)
    return err


def interpolate_camera_state(a, b, ease, u):
    if ease == 'in':
        t = u * u
    elif ease == 'out':
        t = 1.0 - (1.0 - u) * (1.0 - u)
    elif ease == 'smooth':
        t = u * u * (3.0 - 2.0 * u)
    else:
        t = u
    out = {}
    for key in CAMERA_FIELDS:
        if key == 'yaw':
            end = nearest_angle(b['yaw'], a['yaw'])
            out[key] = a[key] + (end - a[key]) * t
        else:
            out[key] = a[key] + (b[key] - a[key]) * t
    return out


def parse_animation(props):
    length = props.get('length', 1.0)
    if not isinstance(length, (int, float)):
        length = 1.0
    tracks = []
    by_key = {}
    by_node = {}
    for key, value in props.items():
        if not (key.startswith('tracks/') and key.endswith('/path')):
            continue
        prefix = key[:-5]
        path_val = cv_value(value)
        if isinstance(path_val, list) and path_val and path_val[0] == 'NodePath':
            path_str = str(path_val[1])
        elif isinstance(path_val, str):
            path_str = path_val
        else:
            continue
        kind = cv_value(props.get(prefix + '/type'))
        parts = path_str.split(':')
        if len(parts) == 1:
            if kind == 'animation':
                node_path, prop = parts[0], 'animation'
            else:
                continue
        else:
            node_path = parts[0]
            prop = ':'.join(parts[1:])
            if prop.endswith('camera_3d_resource:fov') or prop == 'camera_3d_resource:fov':
                prop = 'fov'
            elif prop not in ('position', 'rotation', 'visible', 'fov', 'scale'):
                prop = ':'.join(parts[1:])
        keys_val = props.get(prefix + '/keys')
        pairs = []
        transitions = []
        clips = []
        update = 0
        if isinstance(keys_val, dict):
            update_val = keys_val.get('update', 0)
            try:
                update = int(update_val)
            except (TypeError, ValueError):
                update = 0
            times = pack_array(keys_val.get('times'))
            trans = pack_array(keys_val.get('transitions'))
            if prop == 'animation':
                clip_values = pack_array(keys_val.get('clips'))
                for index, time_value in enumerate(times):
                    if not isinstance(time_value, (int, float)):
                        continue
                    clip = clip_values[index] if index < len(clip_values) else None
                    if isinstance(clip, str) and clip:
                        clips.append((float(time_value), clip))
                clips.sort(key=lambda item: item[0])
            else:
                values = keys_val.get('values')
                if not isinstance(values, list):
                    values = []
                for index, time_value in enumerate(times):
                    if not isinstance(time_value, (int, float)):
                        continue
                    value_i = values[index] if index < len(values) else None
                    if prop in ('position', 'rotation'):
                        value_i = vec3(value_i)
                    elif prop == 'fov':
                        if isinstance(value_i, (int, float)):
                            value_i = float(value_i)
                        else:
                            value_i = None
                    if value_i is None:
                        continue
                    tr = trans[index] if index < len(trans) and isinstance(trans[index], (int, float)) else 1.0
                    pairs.append((float(time_value), value_i))
                    transitions.append(float(tr))
        if pairs:
            order = sorted(range(len(pairs)), key=lambda i: pairs[i][0])
            pairs = [pairs[i] for i in order]
            transitions = [transitions[i] for i in order]
        track = {
            'node': node_path, 'prop': prop, 'kind': kind,
            'keys': pairs, 'transitions': transitions,
            'update': update, 'clips': clips,
        }
        tracks.append(track)
        if prop == 'animation':
            by_node.setdefault(node_path, {})[prop] = track
        else:
            by_key[(node_path, prop)] = track
            by_node.setdefault(node_path, {})[prop] = track
    return {'length': float(length), 'tracks': tracks, 'by_key': by_key,
            'by_node': by_node}


def godot_ease(u, curve):
    """Godot's Math::ease(u, curve) used by Animation key transitions."""
    if u <= 0.0:
        return 0.0
    if u >= 1.0:
        return 1.0
    if curve == 1.0 or curve is None:
        return u
    if curve <= 0.0:
        return 0.0
    if curve < 1.0:
        return 1.0 - math.pow(1.0 - u, 1.0 / curve)
    return math.pow(u, curve)


def lerp_value(v0, v1, u):
    if isinstance(v0, list):
        return [v0[i] + (v1[i] - v0[i]) * u for i in range(len(v0))]
    return v0 + (v1 - v0) * u


def sample_track(track, time):
    keys = track.get('keys') or []
    if not keys:
        return None
    if time <= keys[0][0]:
        return keys[0][1]
    if time >= keys[-1][0]:
        return keys[-1][1]
    transitions = track.get('transitions') or []
    for index, (kt, kv) in enumerate(keys):
        if abs(time - kt) < 1e-7:
            return kv
    for index in range(len(keys) - 1):
        t0, v0 = keys[index]
        t1, v1 = keys[index + 1]
        if t0 <= time <= t1:
            if track.get('update') == 1:
                return v0
            u = 0.0 if t1 <= t0 else (time - t0) / (t1 - t0)
            tr = transitions[index] if index < len(transitions) else 1.0
            if tr <= 0.0:
                return v0 if time < t1 else v1
            return lerp_value(v0, v1, godot_ease(u, tr))
    return keys[-1][1]


# -------------------------------------------------------------- dialogue parse

SPEAKER_RE = re.compile(r'^([A-Za-z][^:]{0,72}?):(.*)$')


def collect_speakers(lines):
    speakers = set()
    for raw in lines:
        if raw.startswith((' ', '\t')):
            continue
        stripped = raw.strip()
        if not stripped or stripped.startswith(('#', '~', 'do ', 'do!', '=>')):
            continue
        if stripped.startswith(('if ', 'elif ', 'else')):
            continue
        m = SPEAKER_RE.match(stripped)
        if m:
            speakers.add(m.group(1).strip())
    return speakers


def parse_dialogue(path, known_speakers=None):
    with open(path, 'r', encoding='utf-8') as handle:
        raw_lines = handle.read().splitlines()
    speakers = collect_speakers(raw_lines)
    if known_speakers:
        speakers.update(known_speakers)
    labels = []
    current = None
    dialogue = None
    skip_indents = []

    def flush_dialogue():
        nonlocal dialogue
        if dialogue is not None and current is not None:
            speaker, parts = dialogue
            text = ' '.join(part.strip() for part in parts if part.strip()).strip()
            if text:
                current['events'].append({'type': 'say', 'speaker': speaker, 'text': text})
        dialogue = None

    for raw in raw_lines:
        line = raw.rstrip()
        stripped = line.strip()
        indent = len(line) - len(line.lstrip(' \t'))
        if not stripped:
            flush_dialogue()
            continue
        if stripped.startswith('#'):
            flush_dialogue()
            continue
        if skip_indents:
            if indent <= skip_indents[-1]:
                while skip_indents and indent <= skip_indents[-1]:
                    skip_indents.pop()
                if stripped.startswith(('if ', 'elif ', 'else')):
                    flush_dialogue()
                    skip_indents.append(indent)
                    continue
                # dedented line: fall through and parse normally
            else:
                if stripped.startswith(('if ', 'elif ', 'else')):
                    pass
                continue
        if stripped.startswith(('if ', 'elif ', 'else')):
            flush_dialogue()
            skip_indents.append(indent)
            continue
        if stripped.startswith('~ '):
            flush_dialogue()
            name = stripped[2:].strip().split()[0]
            current = {'name': name, 'events': []}
            labels.append(current)
            continue
        if stripped.startswith('=>'):
            flush_dialogue()
            if current is not None:
                current['events'].append({'type': 'jump', 'target': stripped[2:].strip().rstrip('!')})
            continue
        if stripped.startswith(('do! ', 'do ')):
            flush_dialogue()
            bang = stripped.startswith('do!')
            body = stripped[4:].strip() if bang else stripped[3:].strip()
            if current is not None:
                current['events'].append(parse_do(body, bang))
            continue
        # Speaker line (also indented dialogue branches).
        m = SPEAKER_RE.match(stripped)
        if m and (indent == 0 or m.group(1).strip() in speakers):
            flush_dialogue()
            if current is not None:
                dialogue = [m.group(1).strip(), [m.group(2).strip()]]
            continue
        if dialogue is not None:
            dialogue[1].append(stripped)
            continue
    flush_dialogue()
    return labels


def split_call_args(text):
    """Split comma-separated call arguments while respecting quotes/parens."""
    args = []
    buf = []
    depth = 0
    quote = None
    escape = False
    for ch in text:
        if quote:
            buf.append(ch)
            if escape:
                escape = False
            elif ch == '\\':
                escape = True
            elif ch == quote:
                quote = None
            continue
        if ch in ('"', "'"):
            quote = ch
            buf.append(ch)
        elif ch in '([':
            depth += 1
            buf.append(ch)
        elif ch in ')]':
            depth -= 1
            buf.append(ch)
        elif ch == ',' and depth == 0:
            args.append(''.join(buf).strip())
            buf = []
        else:
            buf.append(ch)
    tail = ''.join(buf).strip()
    if tail:
        args.append(tail)
    return args


def parse_do(body, bang):
    event = {'type': 'do', 'raw': body, 'bang': bang, 'func': None,
             'obj': None, 'method': None, 'args': []}
    method_match = re.match(r'^([A-Za-z_]\w*)\.([A-Za-z_]\w*)\s*\((.*)\)\s*$', body, re.S)
    if method_match:
        event['obj'] = method_match.group(1)
        event['method'] = method_match.group(2)
        args = split_call_args(method_match.group(3))
        event['args'] = args
    else:
        m = re.match(r'^([A-Za-z_][\w]*)\s*\((.*)\)\s*$', body, re.S)
        if not m:
            return event
        func = m.group(1)
        args = split_call_args(m.group(2))
        event['func'] = func
        event['args'] = args

    def arg_string(i):
        if i >= len(args):
            return None
        value = args[i].strip()
        sm = re.match(r'^"(.*)"$', value)
        if sm:
            return sm.group(1)
        sm = re.match(r"^'(.*)'$", value)
        if sm:
            return sm.group(1)
        return value

    def arg_number(i):
        if i >= len(args):
            return None
        raw = args[i].strip()
        if raw.startswith(('\"', "'")):
            return None
        try:
            return float(raw)
        except ValueError:
            return None

    def arg_bool(i):
        if i >= len(args):
            return None
        value = args[i].strip()
        if value == 'true':
            return True
        if value == 'false':
            return False
        return None

    def arg_vec3(i):
        if i >= len(args):
            return None
        m = re.match(r'^Vector3\s*\((.*)\)$', args[i].strip(), re.S)
        if not m:
            return None
        parts = split_call_args(m.group(1))
        if len(parts) != 3:
            return None
        try:
            return [float(part.strip()) for part in parts]
        except ValueError:
            return None

    func = event['func']
    method = event['method']
    if func == 'wait':
        event['seconds'] = arg_number(0)
    elif func == 'play_anim':
        event['clip'] = arg_string(0)
    elif func in ('switch_cam', 'switch_cam_name'):
        event['cam'] = arg_string(0)
    elif func == 'move_to_name':
        event['target'] = arg_string(0)
        event['place'] = arg_string(1)
        event['seconds'] = arg_number(2)
        if event['seconds'] is None:
            event['seconds'] = 1.5
    elif func == 'walk_chara_name':
        event['target'] = arg_string(0)
        event['place'] = arg_string(1)
        event['speed'] = arg_number(2)
        if event['speed'] is None:
            event['speed'] = 6.0
    elif func == 'turn_to_name':
        event['target'] = arg_string(0)
        event['rotation'] = arg_vec3(1)
        event['seconds'] = arg_number(2)
        if event['seconds'] is None:
            event['seconds'] = 1.0
    elif func == 'set_cam_fov_name':
        event['target'] = arg_string(0)
        event['fov'] = arg_number(1)
        event['seconds'] = arg_number(2)
        if event['seconds'] is None:
            event['seconds'] = 0.0
    elif func == 'play_chara_anim':
        event['target'] = arg_string(0)
        event['clip'] = arg_string(1)
    elif func == 'tp_chara_name':
        event['target'] = arg_string(0)
        event['place'] = arg_string(1)
    elif func == 'set_c_visible':
        event['target'] = arg_string(0)
        event['visible'] = arg_bool(1)
    elif func == 'set_c_visible_name':
        event['target'] = arg_string(0)
        event['visible'] = arg_bool(1)
    elif func == 'set_visible_chara':
        event['target'] = arg_string(0)
        event['visible'] = arg_bool(1)
    elif func == 'chara_face_obj':
        event['target'] = arg_string(0)
        event['other'] = arg_string(1)
    elif func == 'activate_cam':
        event['target'] = arg_string(0)
        event['enabled'] = arg_bool(1)
    if method == 'fade_bg':
        numbers = [arg_number(i) for i in range(len(args))]
        nums = [n for n in numbers if n is not None]
        event['seconds'] = nums[-1] if nums else 0.5
    elif method == 'set_visible':
        event['visible'] = arg_bool(0)
    return event

def speech_sockets(text):
    """Convert [wait=N] / *shake* markup to typed speech sockets."""
    cleaned = []
    sockets = []
    pos = 0
    pattern = re.compile(r'\\?\[wait\s*=\s*([0-9.]+)\s*\]|\*([^*]+)\*', re.I)
    for match in pattern.finditer(text):
        before = text[pos:match.start()]
        if before:
            cleaned.append(before)
            sockets.append(['text', before, 0.0])
        if match.group(1) is not None:
            wait = float(match.group(1))
            sockets.append(['wait', '', wait])
        else:
            shake_text = match.group(2)
            cleaned.append(shake_text)
            sockets.append(['shake', shake_text, 2.0])
        pos = match.end()
    tail = text[pos:]
    if tail:
        cleaned.append(tail)
        sockets.append(['text', tail, 0.0])
    visible = ''.join(cleaned).replace('\n', ' ').strip()
    visible = re.sub(r'\s+', ' ', visible)
    has_markup = bool(sockets and (any(s[0] != 'text' for s in sockets) or len(sockets) > 1))
    if not has_markup:
        return visible, None
    return visible, sockets


def estimate_speech_seconds(text, sockets):
    if sockets:
        chars = sum(len(s[1]) for s in sockets if s[0] != 'wait')
        waits = sum(s[2] for s in sockets if s[0] == 'wait')
    else:
        chars = len(text)
        waits = 0.0
    return clamp(chars * 0.052 + waits + 0.5, 1.2, 16.0)


# ------------------------------------------------------------- timeline model

class CutsceneBuilder:
    def __init__(self, scene, dialogue_path):
        self.scene = scene
        self.dialogue_path = dialogue_path
        self.time = 0.0
        self.speech = []
        self.segments = []
        self.channels = {}
        self.segment_seq = 0
        self.used_clips = set()
        self.actors = []
        self.actor_id_by_path = {}
        self.actor_path_by_id = {}
        self.actor_anim_events = []
        self.switches = []
        self.camera_label_events = []
        self.current_label = ''
        self.warnings = []
        self._build_actors()

    # ---------------------------------------------------------------- actors

    def _build_actors(self):
        used_ids = set()
        for node in self.scene.nodes:
            path = node['path']
            if path not in self.scene.actor_nodes:
                continue
            leaf = node['name']
            aid = leaf
            if aid in used_ids:
                aid = path.replace('/', '_')
            base = aid
            n = 2
            while aid in used_ids:
                aid = f'{base}_{n}'
                n += 1
            used_ids.add(aid)
            self.actor_id_by_path[path] = aid
            self.actor_path_by_id[aid] = path
            world = self.scene.base_poses.get(path, IDENTITY[:])
            x, y, z = world[9], world[10], world[11]
            yaw = math.degrees(yaw_from_matrix(world))
            inst = node['instance']
            epath = self.scene.ext.get(inst, {}).get('path', '') if inst else ''
            model = actor_model_path(epath)
            self.actors.append([aid, model, clean_num(x), clean_num(y), clean_num(z),
                                clean_num(yaw, 3), 1.0])

    def _actor_for_node_path(self, path):
        best = None
        best_len = -1
        for actor_path, aid in self.actor_id_by_path.items():
            if path == actor_path or path.startswith(actor_path + '/'):
                if len(actor_path) > best_len:
                    best = aid
                    best_len = len(actor_path)
        return best

    def _ancestors(self, path):
        out = []
        node = self.scene.node_by_path.get(path)
        while node:
            parent = node['parent']
            if not parent or parent == '.':
                break
            if parent not in self.scene.node_by_path:
                break
            out.append(parent)
            node = self.scene.node_by_path[parent]
        return out

    def _is_actor_node(self, path):
        return path in self.actor_id_by_path

    # ------------------------------------------------------------- node state

    def _node_props(self, path):
        node = self.scene.node_by_path.get(path)
        return node['props'] if node else {}

    def _base_channel(self, path, channel):
        node = self.scene.node_by_path.get(path)
        if channel == 'pos':
            base = self.scene.base_local_transform(path) if node else IDENTITY[:]
            return [base[9], base[10], base[11]]
        if channel == 'rot':
            base = self.scene.base_local_transform(path) if node else IDENTITY[:]
            return euler_from_matrix(base)
        if channel == 'vis':
            return node['props'].get('visible', True) if node else True
        if channel == 'fov':
            return self.scene.camera_base_fov(path) if path in self.scene.camera_nodes else 75.0
        return None

    def _add_segment(self, path, channel, seg):
        seg = dict(seg)
        seg['path'] = path
        seg['channel'] = channel
        seg['seq'] = self.segment_seq
        self.segment_seq += 1
        self.segments.append(seg)
        self.channels.setdefault((path, channel), []).append(seg)
        return seg

    def _set_channel(self, path, channel, value, when=None):
        when = self.time if when is None else when
        self._add_segment(path, channel, {
            'kind': 'set', 'start': when, 'value': value, 'end': when})

    def _tween_channel(self, path, channel, v0, v1, when, duration, ease='linear'):
        if duration is None or duration <= 0.0:
            self._set_channel(path, channel, v1, when)
            return
        self._add_segment(path, channel, {
            'kind': 'tween', 'start': when, 'duration': float(duration),
            'v0': v0, 'v1': v1, 'ease': ease, 'end': when + float(duration)})

    def _anim_channel(self, path, channel, track, when, length, clip):
        if not track.get('keys'):
            return
        key_times = [t for t, _ in track.get('keys') if t <= length + 1e-6]
        self._add_segment(path, channel, {
            'kind': 'anim', 'start': when, 'duration': float(length),
            'length': float(length), 'track': track, 'key_times': key_times,
            'end': when + float(length), 'clip': clip})

    def _seg_value(self, seg, t):
        kind = seg['kind']
        if kind == 'set':
            return seg['value']
        if kind == 'tween':
            dur = seg.get('duration', 0.0)
            u = 0.0 if dur <= 0.0 else clamp((t - seg['start']) / dur, 0.0, 1.0)
            return lerp_value(seg['v0'], seg['v1'], u)
        if kind == 'anim':
            elapsed = clamp(t - seg['start'], 0.0, seg['length'])
            return sample_track(seg['track'], elapsed)
        return None

    def _value_at(self, path, channel, t):
        segs = self.channels.get((path, channel)) or []
        latest = None
        for seg in segs:
            if seg['start'] <= t + 1e-9:
                if latest is None or (seg['start'], seg['seq']) >= (latest['start'], latest['seq']):
                    latest = seg
        if latest is None:
            return self._base_channel(path, channel)
        return self._seg_value(latest, t)

    def _local_matrix_at(self, path, t):
        pos = self._value_at(path, 'pos', t)
        rot = self._value_at(path, 'rot', t)
        return matrix_from_pos_rot(pos, rot)

    def _world_matrix_at(self, path, t):
        if not path:
            return IDENTITY[:]
        node = self.scene.node_by_path.get(path)
        local = self._local_matrix_at(path, t)
        if node is None:
            return local
        if node['props'].get('top_level') is True:
            return local
        parent = node['parent']
        if not parent or parent == '.':
            return local
        return mat_mul(self._world_matrix_at(parent, t), local)

    def _world_pos_at(self, path, t):
        m = self._world_matrix_at(path, t)
        return [m[9], m[10], m[11]]

    def _local_target_pos(self, path, world_pos, t):
        node = self.scene.node_by_path.get(path)
        parent = node['parent'] if node else None
        if not parent or parent == '.':
            return [world_pos[0], world_pos[1], world_pos[2]]
        parent_world = self._world_matrix_at(parent, t)
        inv = mat_inverse(parent_world)
        return mat_point(inv, world_pos)

    # ---------------------------------------------------------- name/aliasing

    def _resolve_node_path(self, name):
        if not name:
            return None
        name = str(name).strip()
        if (name.startswith('"') and name.endswith('"')) or (name.startswith("'") and name.endswith("'")):
            name = name[1:-1]
        if name in self.scene.node_by_path:
            return name
        if name in self.scene.script_aliases:
            alias = self.scene.script_aliases[name]
            if alias in self.scene.node_by_path:
                return alias
            # alias may name a node whose leaf matches a path
            for path in self.scene.node_by_path:
                if path == alias or path.split('/')[-1] == alias:
                    return path
        if name in self.actor_path_by_id:
            return self.actor_path_by_id[name]
        if name in self.scene.node_name_map:
            return self.scene.node_name_map[name]
        for path in self.scene.node_by_path:
            if path.split('/')[-1] == name:
                return path
        return None

    def _resolve_camera(self, name):
        path = self._resolve_node_path(name)
        if path in self.scene.camera_nodes:
            return path
        if name in self.scene.camera_nodes:
            return name
        if path:
            for cam in self.scene.camera_nodes:
                if cam == path or cam.split('/')[-1] == path.split('/')[-1]:
                    return cam
        return None

    def _resolve_thing(self, name):
        return self._resolve_node_path(name)

    # ----------------------------------------------------------- camera state

    def _camera_raw_props(self, cam_path):
        node = self.scene.camera_nodes.get(cam_path)
        return node['props'] if node else {}

    def _camera_dependencies(self, cam_path):
        deps = {cam_path}
        for ancestor in self._ancestors(cam_path):
            deps.add(ancestor)
        props = self._camera_raw_props(cam_path)
        for key in ('follow_target', 'look_at_target'):
            target = nodepath_value(props.get(key))
            if target:
                resolved = resolve_relative_node_path(cam_path, target)
                if resolved in self.scene.node_by_path:
                    deps.add(resolved)
                    for ancestor in self._ancestors(resolved):
                        deps.add(ancestor)
        return deps

    def _camera_affected_by(self, cam_path, changed_path):
        if not cam_path or not changed_path:
            return False
        for dep in self._camera_dependencies(cam_path):
            if paths_related(dep, changed_path):
                return True
        return False

    def _camera_state_at(self, cam_path, t):
        if not cam_path or cam_path not in self.scene.camera_nodes:
            return self._fallback_camera_state()
        props = self._camera_raw_props(cam_path)
        local_world = self._world_matrix_at(cam_path, t)
        origin = [local_world[9], local_world[10], local_world[11]]
        basis = local_world[0:9]
        follow_mode = int(props.get('follow_mode') or 0)
        follow_target = nodepath_value(props.get('follow_target'))
        if follow_target:
            target_path = resolve_relative_node_path(cam_path, follow_target)
            if target_path in self.scene.node_by_path:
                target_pos = self._world_pos_at(target_path, t)
                if follow_mode == 1:  # GLUED
                    origin = target_pos[:]
                elif follow_mode == 2:  # SIMPLE
                    offset = vec3(props.get('follow_offset')) or [0.0, 0.0, 0.0]
                    origin = [target_pos[0] + offset[0], target_pos[1] + offset[1],
                              target_pos[2] + offset[2]]
                elif follow_mode == 0:
                    pass
                else:
                    # Other follow modes are not used by the converted cutscenes;
                    # keep the camera's own transform as a safe approximation.
                    pass
        look_at_mode = int(props.get('look_at_mode') or 0)
        look_at_target = nodepath_value(props.get('look_at_target'))
        if look_at_mode == 2 and look_at_target:
            target_path = resolve_relative_node_path(cam_path, look_at_target)
            if target_path in self.scene.node_by_path:
                target_pos = self._world_pos_at(target_path, t)
                offset = vec3(props.get('look_at_offset')) or [0.0, 0.0, 0.0]
                target_pos = [target_pos[0] + offset[0], target_pos[1] + offset[1],
                              target_pos[2] + offset[2]]
                basis = look_at_basis(origin, target_pos)
        world = basis + origin
        fov = self._value_at(cam_path, 'fov', t)
        try:
            fov = float(fov)
        except (TypeError, ValueError):
            fov = 75.0
        return camera_state_from_world(world, fov)

    def _fallback_camera_state(self):
        return {
            'yaw': 0.75, 'pitch': 0.3, 'distance': 12.0,
            'tx': 0.0, 'ty': 1.5, 'tz': 0.0, 'fov': 55.0,
            'eye': [0.0, 5.0, 12.0], 'forward': [0.0, 0.0, 1.0],
        }

    def _default_camera_path(self):
        for node in self.scene.nodes:
            if node['path'] in self.scene.camera_nodes:
                return node['path']
        return None

    # --------------------------------------------------------------- actions

    def _record_camera_label(self, name):
        self.camera_label_events.append((self.time, self.segment_seq, name))

    def place_clip(self, clip_name, label_name, prefix=None, blocking=True, when=None):
        anim = self.scene.animations.get(clip_name)
        if not anim:
            self.warnings.append(f'unknown animation clip: {clip_name}')
            return 0.0
        when = self.time if when is None else when
        self.used_clips.add(clip_name)
        length = max(0.05, anim.get('length', 1.0))
        for node_path, props in anim['by_node'].items():
            for prop, track in props.items():
                if prop == 'animation':
                    aid = self._actor_for_node_path(node_path)
                    if aid:
                        for ct, clip in track.get('clips') or []:
                            self.actor_anim_events.append(
                                (when + float(ct), self.segment_seq, aid, str(clip)))
                            self.segment_seq += 1
                    continue
                channel = {'position': 'pos', 'rotation': 'rot',
                           'visible': 'vis', 'fov': 'fov'}.get(prop)
                if not channel:
                    continue
                self._anim_channel(node_path, channel, track, when, length, clip_name)
        base = f'{prefix or label_name}/{clip_name}'
        self.camera_label_events.append((when, self.segment_seq, base))
        self.segment_seq += 1
        if blocking:
            return length
        return 0.0

    def _switch_camera(self, cam_name):
        cam_path = self._resolve_camera(cam_name)
        if not cam_path:
            self.warnings.append(f'unknown camera: {cam_name}')
            return
        self.switches.append({
            'time': self.time, 'cam': cam_path, 'name': str(cam_name),
            'seq': self.segment_seq,
        })
        self.segment_seq += 1
        self.camera_label_events.append(
            (self.time, self.segment_seq, f'{self.current_label}/cam:{cam_name}'))
        self.segment_seq += 1

    def _move_to_named(self, target_name, place_name, seconds, blocking=True):
        target_path = self._resolve_thing(target_name)
        place_path = self._resolve_thing(place_name)
        if not target_path or not place_path:
            self.warnings.append(f'move_to_name unresolved: {target_name} -> {place_name}')
            return
        start_world = self._world_pos_at(target_path, self.time)
        end_world = self._world_pos_at(place_path, self.time)
        start_local = self._local_target_pos(target_path, start_world, self.time)
        end_local = self._local_target_pos(target_path, end_world, self.time)
        seconds = float(seconds or 0.0)
        if seconds <= 0.0:
            self._set_channel(target_path, 'pos', end_local, self.time)
        else:
            self._tween_channel(target_path, 'pos', start_local, end_local,
                                self.time, seconds, 'linear')
        self.camera_label_events.append(
            (self.time, self.segment_seq, f'{self.current_label}/move:{target_name}'))
        self.segment_seq += 1
        if blocking and seconds > 0.0:
            self.time += seconds

    def _walk_chara_named(self, target_name, place_name, speed, blocking=True):
        actor_path = self._resolve_thing(target_name)
        place_path = self._resolve_thing(place_name)
        if not actor_path or actor_path not in self.scene.actor_nodes:
            self.warnings.append(f'walk_chara_name actor unresolved: {target_name}')
            return
        if not place_path:
            self.warnings.append(f'walk_chara_name place unresolved: {place_name}')
            return
        start_world = self._world_pos_at(actor_path, self.time)
        end_world = self._world_pos_at(place_path, self.time)
        start_local = self._local_target_pos(actor_path, start_world, self.time)
        end_local = self._local_target_pos(actor_path, end_world, self.time)
        dx = end_world[0] - start_world[0]
        dy = end_world[1] - start_world[1]
        dz = end_world[2] - start_world[2]
        distance = math.sqrt(dx*dx + dy*dy + dz*dz)
        speed = float(speed or 0.0)
        duration = 0.0 if speed <= 0.0 else distance / speed
        if duration <= 1e-5:
            self._set_channel(actor_path, 'pos', end_local, self.time)
        else:
            self._tween_channel(actor_path, 'pos', start_local, end_local,
                                self.time, duration, 'linear')
        self.camera_label_events.append(
            (self.time, self.segment_seq, f'{self.current_label}/walk:{target_name}'))
        self.segment_seq += 1
        if blocking and duration > 0.0:
            self.time += duration

    def _turn_to_named(self, target_name, rotation_deg, seconds, blocking=True):
        target_path = self._resolve_thing(target_name)
        if not target_path:
            self.warnings.append(f'turn_to_name unresolved: {target_name}')
            return
        if rotation_deg is None:
            return
        target_rot = [math.radians(rotation_deg[0]),
                      math.radians(rotation_deg[1]),
                      math.radians(rotation_deg[2])]
        start_rot = self._value_at(target_path, 'rot', self.time)
        seconds = float(seconds or 0.0)
        if seconds <= 0.0:
            self._set_channel(target_path, 'rot', target_rot, self.time)
        else:
            self._tween_channel(target_path, 'rot', start_rot, target_rot,
                                self.time, seconds, 'linear')
        self.camera_label_events.append(
            (self.time, self.segment_seq, f'{self.current_label}/turn:{target_name}'))
        self.segment_seq += 1
        if blocking and seconds > 0.0:
            self.time += seconds

    def _set_fov_named(self, cam_name, fov, seconds, blocking=True):
        cam_path = self._resolve_thing(cam_name)
        if not cam_path or cam_path not in self.scene.camera_nodes:
            self.warnings.append(f'set_cam_fov_name unresolved: {cam_name}')
            return
        if fov is None:
            return
        start_fov = float(self._value_at(cam_path, 'fov', self.time))
        target_fov = float(fov)
        seconds = float(seconds or 0.0)
        if seconds <= 0.0:
            self._set_channel(cam_path, 'fov', target_fov, self.time)
        else:
            self._tween_channel(cam_path, 'fov', start_fov, target_fov,
                                self.time, seconds, 'linear')
        self.camera_label_events.append(
            (self.time, self.segment_seq, f'{self.current_label}/fov:{cam_name}'))
        self.segment_seq += 1
        if blocking and seconds > 0.0:
            self.time += seconds

    def _teleport_named(self, target_name, place_name):
        target_path = self._resolve_thing(target_name)
        place_path = self._resolve_thing(place_name)
        if not target_path or not place_path:
            self.warnings.append(f'tp_chara_name unresolved: {target_name} -> {place_name}')
            return
        end_world = self._world_pos_at(place_path, self.time)
        end_local = self._local_target_pos(target_path, end_world, self.time)
        self._set_channel(target_path, 'pos', end_local, self.time)

    def _play_chara_anim(self, target_name, clip):
        actor_path = self._resolve_thing(target_name)
        aid = self.actor_id_by_path.get(actor_path)
        if not aid or not clip:
            if not aid:
                self.warnings.append(f'play_chara_anim target unresolved: {target_name}')
            return
        self.actor_anim_events.append(
            (self.time, self.segment_seq, aid, str(clip)))
        self.segment_seq += 1

    def _set_visible(self, target_name, visible):
        path = self._resolve_thing(target_name)
        if path and visible is not None:
            self._set_channel(path, 'vis', bool(visible), self.time)
        elif not path and visible is not None:
            # A group visibility helper such as quintet.set_visible(...) - keep
            # the visibility on any scenes nodes sharing that alias if present.
            if target_name in self.scene.script_aliases:
                p = self.scene.script_aliases[target_name]
                if p in self.scene.node_by_path:
                    self._set_channel(p, 'vis', bool(visible), self.time)

    def add_speech(self, speaker, raw_text):
        if not raw_text:
            return
        text, sockets = speech_sockets(raw_text)
        if not text and not sockets:
            return
        duration = estimate_speech_seconds(text, sockets)
        start = self.time
        slot = (sum(ord(c) for c in speaker) % 5) - 2
        u = clamp(0.5 + slot * 0.055, 0.25, 0.75)
        v = 0.26
        tail = 0.44
        bu = u
        bv = 0.40
        if sockets is not None:
            sockets_out = [
                [kind, part, clean_num(value, 3)] for kind, part, value in sockets
            ]
            event = [clean_num(start, 4), clean_num(duration, 4), speaker, text,
                     clean_num(u, 3), clean_num(v, 3), clean_num(tail, 3),
                     clean_num(bu, 3), clean_num(bv, 3), sockets_out]
        else:
            event = [clean_num(start, 4), clean_num(duration, 4), speaker, text,
                     clean_num(u, 3), clean_num(v, 3), clean_num(tail, 3)]
        self.speech.append(event)
        self.time = start + duration + 0.12

    def _process_do(self, event, label_name):
        func = event.get('func')
        method = event.get('method')
        bang = event.get('bang')
        blocking = not bang
        if method:
            obj = event.get('obj')
            if method == 'fade_bg':
                seconds = event.get('seconds')
                if isinstance(seconds, (int, float)) and seconds > 0 and blocking:
                    self.time += float(seconds)
            elif method == 'set_visible':
                visible = event.get('visible')
                if visible is not None:
                    # Try object as actor/alias/node; if it's a container such as
                    # Quintet, record visibility on it and its children actors.
                    path = self._resolve_thing(obj)
                    if path:
                        self._set_visible(obj, visible)
                        if path in self.scene.node_by_path:
                            prefix = path + '/'
                            for p in self.scene.node_by_path:
                                if p.startswith(prefix):
                                    self._set_visible(p, visible)
            elif method == 'load_scene_name':
                pass
            elif method == 'set_control':
                pass
            elif method == 'set_flag':
                pass
            return
        if func == 'wait':
            seconds = event.get('seconds')
            if isinstance(seconds, (int, float)) and seconds > 0 and blocking:
                self.time += float(seconds)
        elif func == 'play_anim':
            clip = event.get('clip')
            if clip:
                length = self.place_clip(clip, label_name, blocking=blocking)
                if blocking:
                    self.time += length
        elif func in ('switch_cam', 'switch_cam_name'):
            self._switch_camera(event.get('cam'))
        elif func == 'move_to_name':
            self._move_to_named(event.get('target'), event.get('place'),
                                event.get('seconds'), blocking)
        elif func == 'walk_chara_name':
            self._walk_chara_named(event.get('target'), event.get('place'),
                                   event.get('speed'), blocking)
        elif func == 'turn_to_name':
            self._turn_to_named(event.get('target'), event.get('rotation'),
                                event.get('seconds'), blocking)
        elif func == 'set_cam_fov_name':
            self._set_fov_named(event.get('target'), event.get('fov'),
                                event.get('seconds'), blocking)
        elif func == 'tp_chara_name':
            self._teleport_named(event.get('target'), event.get('place'))
        elif func == 'play_chara_anim':
            self._play_chara_anim(event.get('target'), event.get('clip'))
        elif func in ('set_visible_chara', 'set_c_visible', 'set_c_visible_name'):
            self._set_visible(event.get('target'), event.get('visible'))
        elif func == 'chara_face_obj':
            pass
        elif func == 'activate_cam':
            if event.get('enabled') is True:
                self._switch_camera(event.get('target'))
        elif func == 'turn_chara_name':
            # Character yaw lives on a model pivot; without the instanced actor
            # scene's model-axis binding, keep the body yaw stable and warn.
            pass
        elif func == 'move_to':
            pass

    # --------------------------------------------------------------- labels

    def _label_chain(self, labels, start_label):
        by_name = {label['name']: label for label in labels}
        ordered = []
        reached_by_jump = set()
        cur_name = start_label if start_label in by_name else (
            labels[0]['name'] if labels else None)
        seen = set()
        while cur_name and cur_name in by_name and cur_name not in seen:
            label = by_name[cur_name]
            ordered.append(label)
            seen.add(cur_name)
            next_target = None
            for ev in label['events']:
                if ev.get('type') == 'jump':
                    tgt = ev.get('target')
                    if tgt in by_name and tgt not in seen:
                        next_target = tgt
                        break
            if next_target:
                reached_by_jump.add(next_target)
                cur_name = next_target
            else:
                break
        for label in labels:
            if label['name'] not in seen:
                ordered.append(label)
        return ordered, reached_by_jump

    def process_labels(self, labels, start_label=None, include_unreferenced=False):
        ordered, reached_by_jump = self._label_chain(labels, start_label)
        first = True
        for label in ordered:
            if not first:
                if label['name'] not in reached_by_jump:
                    self.time += 0.4
            first = False
            self.current_label = label['name']
            for event in label['events']:
                etype = event.get('type')
                if etype == 'say':
                    self.add_speech(event.get('speaker', ''), event.get('text', ''))
                elif etype == 'do':
                    self._process_do(event, label['name'])
        if include_unreferenced:
            remaining = [name for name in self.scene.animation_order
                         if name != 'RESET' and name not in self.used_clips]
            for clip_name in remaining:
                self.time += 0.35
                self.current_label = 'clips'
                length = self.place_clip(clip_name, self.current_label,
                                         prefix='clip', blocking=True)
                self.time += length

    # --------------------------------------------------------- actor tracks

    def _actor_visible_at(self, actor_path, t):
        visible = True
        for path in [actor_path] + self._ancestors(actor_path):
            if not bool(self._value_at(path, 'vis', t)):
                visible = False
        return visible

    def _build_actor_keys(self):
        keys = []
        for actor_path, aid in self.actor_id_by_path.items():
            related_paths = {actor_path}
            related_paths.update(self._ancestors(actor_path))
            times = set()
            vis_times = set()
            has_vis_segments = False
            for seg in self.segments:
                if seg['path'] not in related_paths:
                    continue
                if seg['channel'] == 'vis':
                    has_vis_segments = True
                    if seg['kind'] == 'anim':
                        for kt in seg.get('key_times') or []:
                            vis_times.add(round(seg['start'] + kt, 4))
                        vis_times.add(round(seg['start'], 4))
                    elif seg['kind'] == 'tween':
                        vis_times.add(round(seg['start'], 4))
                        vis_times.add(round(seg['start'] + seg.get('duration', 0.0), 4))
                    else:
                        vis_times.add(round(seg['start'], 4))
                    continue
                if seg['channel'] not in ('pos', 'rot'):
                    continue
                if seg['kind'] == 'anim':
                    for kt in seg.get('key_times') or []:
                        times.add(round(seg['start'] + kt, 4))
                    times.add(round(seg['start'], 4))
                elif seg['kind'] == 'tween':
                    times.add(round(seg['start'], 4))
                    times.add(round(seg['start'] + seg.get('duration', 0.0), 4))
                else:
                    times.add(round(seg['start'], 4))
            initial_visible = self._actor_visible_at(actor_path, 0.0)
            has_visibility = has_vis_segments or (not initial_visible)
            if has_visibility:
                times.update(vis_times)
                if not initial_visible:
                    times.add(0.0)
            anim_events = sorted(
                [e for e in self.actor_anim_events if e[2] == aid],
                key=lambda e: (e[0], e[1]))
            for ev_time, _seq, _aid, _clip in anim_events:
                times.add(round(ev_time, 4))
            if not times:
                continue
            # Actor keys interpolate continuously. A position/rotation jump at a
            # clip start or teleport (for example when a scene transition
            # begins) needs a hold key just before the jump so
            # playback does not slide the actor there over the preceding shot.
            base_times = sorted(times)
            expanded = set(times)
            for time_value in base_times:
                if time_value <= 0.002:
                    continue
                hold_t = max(0.0, round(time_value - 0.001, 4))
                if hold_t >= time_value - 1e-4:
                    continue
                w_before = self._world_matrix_at(actor_path, hold_t)
                w_at = self._world_matrix_at(actor_path, time_value)
                moved = max(abs(w_before[9] - w_at[9]),
                            abs(w_before[10] - w_at[10]),
                            abs(w_before[11] - w_at[11]))
                yaw_before = math.degrees(yaw_from_matrix(w_before))
                yaw_at = math.degrees(yaw_from_matrix(w_at))
                yaw_delta = abs((yaw_at - yaw_before + 180.0) % 360.0 - 180.0)
                if moved > 0.01 or yaw_delta > 0.05:
                    expanded.add(hold_t)
            times = expanded
            base_world = self.scene.base_poses.get(actor_path, IDENTITY[:])
            prev_yaw = math.degrees(yaw_from_matrix(base_world))
            for time_value in sorted(times):
                t = max(0.0, time_value)
                world = self._world_matrix_at(actor_path, t)
                x, y, z = world[9], world[10], world[11]
                yaw_raw = math.degrees(yaw_from_matrix(world))
                # Keep consecutive keys on the same rotation direction instead
                # of wrapping at +/-180 between keys.
                diff = (yaw_raw - prev_yaw + 180.0) % 360.0 - 180.0
                yaw = prev_yaw + diff
                prev_yaw = yaw
                latest_clip = None
                for ev_time, _seq, _aid, clip in anim_events:
                    if ev_time <= t + 1e-6:
                        latest_clip = clip
                    else:
                        break
                row = [aid, clean_num(t, 4), clean_num(x), clean_num(y),
                       clean_num(z), clean_num(yaw, 3)]
                if has_visibility:
                    row.append(str(latest_clip) if latest_clip is not None
                               else 'none')
                    row.append(bool(self._actor_visible_at(actor_path, t)))
                elif latest_clip is not None:
                    row.append(str(latest_clip))
                keys.append(row)
        # Deduplicate actor+time keeping the last appended row, then sort.
        key_map = {}
        for row in keys:
            key_map[(row[0], round(row[1], 4))] = row
        return sorted(key_map.values(), key=lambda item: (item[1], item[0]))

    # ---------------------------------------------------------- camera shots

    def _segment_boundary_times(self, seg, t0, t1):
        out = set()
        if seg.get('kind') == 'anim':
            start = seg['start']
            for kt in seg.get('key_times') or []:
                when = start + kt
                if t0 + 1e-6 < when < t1 - 1e-6:
                    out.add(when)
            end = start + seg.get('duration', 0.0)
            if t0 + 1e-6 < end < t1 - 1e-6:
                out.add(end)
        elif seg.get('kind') == 'tween':
            start = seg['start']
            end = start + seg.get('duration', 0.0)
            if t0 + 1e-6 < start < t1 - 1e-6:
                out.add(start)
            if t0 + 1e-6 < end < t1 - 1e-6:
                out.add(end)
        else:
            start = seg['start']
            if t0 + 1e-6 < start < t1 - 1e-6:
                out.add(start)
        return out

    def _shot_label_for(self, t):
        chosen = None
        for when, seq, name in sorted(self.camera_label_events, key=lambda e: (e[0], e[1])):
            if when <= t + 1e-6:
                chosen = name
            else:
                break
        return chosen

    def _finalize_camera(self, timeline_end):
        # Collapse simultaneous switches (last one wins).
        switches = sorted(self.switches, key=lambda s: (s['time'], s['seq']))
        collapsed = []
        for sw in switches:
            if collapsed and abs(collapsed[-1]['time'] - sw['time']) < 1e-4:
                collapsed[-1] = sw
            else:
                collapsed.append(sw)
        switches = collapsed
        duration = max(0.5, timeline_end + 0.25)
        segments_by_interval = []
        if not switches:
            cam = self._default_camera_path()
            switches = [{'time': 0.0, 'cam': cam, 'name': cam, 'seq': -1}]
        if switches[0]['time'] > 1e-3:
            cam = switches[0]['cam'] or self._default_camera_path()
            switches.insert(0, {'time': 0.0, 'cam': cam,
                                'name': f"scene:{cam}", 'seq': -1})
        shots = []
        label_counts = {}
        for index, sw in enumerate(switches):
            t_start = sw['time']
            t_end = switches[index + 1]['time'] if index + 1 < len(switches) else duration
            cam = sw['cam']
            if not cam or t_end - t_start <= 1e-5:
                continue
            bounds = {t_start, t_end}
            if self._camera_affected_by(cam, cam):
                pass
            for seg in self.segments:
                if not self._camera_affected_by(cam, seg['path']):
                    continue
                seg_start = seg['start']
                seg_end = seg.get('end', seg_start)
                if seg_end < t_start - 1e-6 or seg_start > t_end + 1e-6:
                    continue
                bounds.update(t for t in self._segment_boundary_times(seg, t_start, t_end)
                              if t_start + 1e-6 < t < t_end - 1e-6)
            times = sorted(bounds)
            dedup = []
            for t in times:
                if not dedup or t - dedup[-1] > 1e-4:
                    dedup.append(t)
            times = dedup

            def emit_interval(a, b, depth=0):
                nonlocal label_counts
                s0 = self._camera_state_at(cam, a)
                s1 = self._camera_state_at(cam, b)
                dt = b - a
                if dt <= 1e-5:
                    return
                base_label = self._shot_label_for(a) or cam
                if camera_states_close(s0, s1, 1e-4):
                    shots.append({'start': a, 'duration': dt, 'state': s0,
                                  'tween': None, 'ease': None, 'name': base_label})
                    return
                mid = (a + b) * 0.5
                sm = self._camera_state_at(cam, mid)
                late = self._camera_state_at(cam, a + 0.97 * dt)
                if camera_states_close(s0, sm, 2e-4) and camera_states_close(s0, late, 2e-3):
                    # Step/hold segment: value stays at s0 until the next key.
                    shots.append({'start': a, 'duration': dt, 'state': s0,
                                  'tween': None, 'ease': None, 'name': base_label})
                    return
                samples = [(u, self._camera_state_at(cam, a + u * dt))
                           for u in (0.25, 0.5, 0.75)]
                best_ease = 'linear'
                best_err = None
                for ease in ('linear', 'in', 'out', 'smooth'):
                    err = 0.0
                    for u, sample in samples:
                        pred = interpolate_camera_state(s0, s1, ease, u)
                        err = max(err, camera_state_distance(pred, sample))
                    if best_err is None or err < best_err:
                        best_err = err
                        best_ease = ease
                if best_err is not None and best_err > 0.06 and depth < 4:
                    emit_interval(a, mid, depth + 1)
                    emit_interval(mid, b, depth + 1)
                    return
                s1_tween = dict(s1)
                s1_tween['yaw'] = nearest_angle(s1['yaw'], s0['yaw'])
                shots.append({'start': a, 'duration': dt, 'state': s0,
                              'tween': s1_tween, 'ease': best_ease, 'name': base_label})

            for i in range(len(times) - 1):
                emit_interval(times[i], times[i + 1])

        # Unique, readable shot names while preserving clip/switch names.
        for shot in shots:
            base = shot['name']
            count = label_counts.get(base, 0)
            label_counts[base] = count + 1
            if count > 0:
                shot['name'] = f'{base}#{count}'
        return shots

    # --------------------------------------------------------------- finalize

    def finalize(self, include_unreferenced=False):
        base_end = self._timeline_end()
        camera_shots = self._finalize_camera(base_end)
        actor_keys = self._build_actor_keys()
        timeline_end = base_end
        for shot in camera_shots:
            timeline_end = max(timeline_end, shot['start'] + shot['duration'])
        duration = max(0.5, timeline_end)
        # Rebuild after duration finalization if needed (hold shots extend to end).
        shots_out = []
        for shot in camera_shots:
            state = shot['state']
            tween_state = shot.get('tween')
            name = shot['name']
            if len(name) > 120:
                name = name[-120:]
            row = [
                clean_num(shot['start'], 4), clean_num(max(0.02, shot['duration']), 4),
                name,
                clean_num(state['yaw'], 5), clean_num(state['pitch'], 5),
                clean_num(max(0.05, state['distance']), 4),
                clean_num(state['tx'], 4), clean_num(state['ty'], 4), clean_num(state['tz'], 4),
                clean_num(clamp(state['fov'], 10.0, 160.0), 4), 0.0, None,
            ]
            if tween_state:
                row.append([
                    'tween', clean_num(tween_state['yaw'], 5),
                    clean_num(tween_state['pitch'], 5),
                    clean_num(max(0.05, tween_state['distance']), 4),
                    clean_num(tween_state['tx'], 4), clean_num(tween_state['ty'], 4),
                    clean_num(tween_state['tz'], 4),
                    clean_num(clamp(tween_state['fov'], 10.0, 160.0), 4),
                    shot.get('ease') or 'linear',
                ])
            shots_out.append(row)
        speech = sorted(self.speech, key=lambda event: event[0])
        return shots_out, actor_keys, duration

    def _timeline_end(self):
        end = self.time
        for event in self.speech:
            end = max(end, event[0] + event[1])
        for seg in self.segments:
            end = max(end, seg.get('start', 0.0) + seg.get('duration', 0.0))
        for ev in self.actor_anim_events:
            end = max(end, ev[0])
        for sw in self.switches:
            end = max(end, sw['time'])
        return end

def camera_states_differ(a, b, eps=1e-5):
    for key in ('yaw', 'pitch', 'distance', 'tx', 'ty', 'tz', 'fov'):
        if abs(a[key] - b[key]) > eps:
            return True
    return False


def actor_model_path(scene_ext_path):
    if not scene_ext_path:
        return 'none'
    base = scene_ext_path.rsplit('/', 1)[-1]
    if not (base.startswith('actor_') and base.endswith('.tscn')):
        return 'none'
    name = base[len('actor_'):-len('.tscn')]
    if not name:
        return 'none'
    return 'assets/models/characters/' + name + '.glb' 


def find_dialogue_path(scene, override=None):
    if override:
        return override
    root = scene.root_node
    if root:
        res = scene.ext_path(root, 'starting_scene')
        if res:
            path = scene.res_path(res)
            if path and os.path.isfile(path):
                return path
    return None


def root_start_label(scene):
    if scene.root_node:
        label = scene.root_node['props'].get('label')
        if isinstance(label, str) and label.strip():
            return label.strip()
    return 'start'


def export_cutscene(scene_path, res_root, output_path, dialogue_override=None,
                    title=None, include_unreferenced=False):
    scene = Scene(scene_path, res_root)
    dialogue_path = find_dialogue_path(scene, dialogue_override)
    if not dialogue_path or not os.path.isfile(dialogue_path):
        raise RuntimeError(f'no dialogue file found for {scene_path}')
    known_speakers = set()
    for node in scene.actor_nodes.values():
        inst = node['instance']
        epath = scene.ext.get(inst, {}).get('path', '') if inst else ''
        if epath:
            full = scene.res_path(epath)
            if full and os.path.isfile(full):
                try:
                    with open(full, 'r', encoding='utf-8') as handle:
                        text = handle.read()
                    m = re.search(r'^character_name\s*=\s*"([^"]+)"', text, re.M)
                    if m:
                        known_speakers.add(m.group(1))
                except OSError:
                    pass
    labels = parse_dialogue(dialogue_path, known_speakers)
    builder = CutsceneBuilder(scene, dialogue_path)
    builder.process_labels(labels, root_start_label(scene),
                           include_unreferenced=include_unreferenced)
    shots, actor_keys, duration = builder.finalize()
    if title is None:
        title = scene.root_node['name'] if scene.root_node else os.path.splitext(os.path.basename(scene_path))[0]
    data = [
        'bfe-cutscene-v1',
        title,
        clean_num(duration, 3),
        builder.actors,
        shots,
        builder.speech,
        actor_keys,
    ]
    rendered = tscn.format_beal(data) + '\n'
    parent = os.path.dirname(os.path.abspath(output_path))
    if parent:
        os.makedirs(parent, exist_ok=True)
    with open(output_path, 'w', encoding='utf-8') as handle:
        handle.write(rendered)
    return {
        'output': output_path,
        'dialogue': dialogue_path,
        'duration': duration,
        'actors': len(builder.actors),
        'shots': len(shots),
        'speech': len(builder.speech),
        'keys': len(actor_keys),
        'clips': len(builder.used_clips),
    }


def main(argv=None):
    parser = argparse.ArgumentParser(
        description='Export a Godot scene CameraAnimation player and .dialogue file to a BFE cutscene.')
    parser.add_argument('scene', help='Godot .tscn scene')
    parser.add_argument('--res-root', default=None, help='Godot project root for res:// paths')
    parser.add_argument('--dialogue', default=None, help='Override .dialogue file')
    parser.add_argument('--output', required=True, help='Output bfe-cutscene-v1 .beal file')
    parser.add_argument('--title', default=None, help='Cutscene title')
    parser.add_argument('--include-unreferenced', action='store_true',
                        help='Append AnimationPlayer clips never referenced by the dialogue')
    args = parser.parse_args(argv)
    scene_real = os.path.abspath(args.scene)
    res_root = os.path.abspath(args.res_root) if args.res_root else os.path.dirname(os.path.dirname(scene_real))
    try:
        info = export_cutscene(scene_real, res_root, args.output, args.dialogue,
                               args.title, include_unreferenced=args.include_unreferenced)
    except Exception as error:
        print(f'tscn_cutscene_export: {error}', file=sys.stderr)
        return 1
    print(f"Exported {info['output']} ({info['duration']:.1f}s, {info['clips']} clips, "
          f"{info['shots']} shots, {info['speech']} speech, {info['keys']} actor keys, "
          f"{info['actors']} actors)")
    return 0


if __name__ == '__main__':
    sys.exit(main())
