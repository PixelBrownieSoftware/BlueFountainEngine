#!/usr/bin/env python3
"""Unit tests for tools/tscn_cutscene_export.py (no engine build required)."""
import os
import re
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(ROOT, "tools"))

import tscn_cutscene_export as export


TSCN = '''[gd_scene format=3]

[ext_resource type="Script" path="res://addons/phantom_camera/scripts/phantom_camera/phantom_camera_3d.gd" id="1"]

[sub_resource type="Animation" id="ResetAnim"]
length = 0.001

[sub_resource type="Animation" id="MoveCam"]
resource_name = "move_cam"
length = 3.0
tracks/0/type = "value"
tracks/0/path = NodePath("Cam:position")
tracks/0/keys = {
"times": PackedFloat32Array(0, 2, 3),
"transitions": PackedFloat32Array(0.5, 0, 1),
"update": 0,
"values": [Vector3(0, 1, 0), Vector3(2, 1, 0), Vector3(4, 1, 0)]
}
tracks/1/type = "value"
tracks/1/path = NodePath("Cam:rotation")
tracks/1/keys = {
"times": PackedFloat32Array(0),
"transitions": PackedFloat32Array(1),
"update": 0,
"values": [Vector3(0, 0, 0)]
}

[sub_resource type="Animation" id="Obsolete"]
resource_name = "obsolete"
length = 1.0
tracks/0/type = "value"
tracks/0/path = NodePath("Cam:position")
tracks/0/keys = {
"times": PackedFloat32Array(0),
"transitions": PackedFloat32Array(1),
"update": 0,
"values": [Vector3(9, 9, 9)]
}

[sub_resource type="AnimationLibrary" id="Library"]
_data = {
&"RESET": SubResource("ResetAnim"),
&"move_cam": SubResource("MoveCam"),
&"obsolete": SubResource("Obsolete")
}

[node name="Root" type="Node3D"]

[node name="CameraAnimation" type="AnimationPlayer" parent="."]
libraries/ = SubResource("Library")

[node name="Cam" type="Camera3D" parent="."]
transform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 1, -5)

[node name="CamB" type="Node3D" parent="."]
transform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, 10, 1, -5)
script = ExtResource("1")
follow_mode = 1
follow_target = NodePath("../Marker")

[node name="Marker" type="Marker3D" parent="."]
transform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0)

[node name="Dest" type="Marker3D" parent="."]
transform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, 3, 0, 0)
'''

DIALOGUE = '''~ start
do play_anim("move_cam")
Speaker: Hello[wait=0.5] *shaky*
do wait(0.5)
if Global.story_flag["debug"]:
\tdo switch_cam_name("Cam")
\t=> branch
do switch_cam_name("CamB")
do move_to_name("Marker", "Dest", 1)
do turn_to_name("CamB", Vector3(0, 90, 0), 1)
=> next

~ branch
Branch Speaker: Branch line
=> END

~ next
Other Speaker: Second line
=> END
'''


def test_parse_animation_keys_and_transitions():
    with tempfile.TemporaryDirectory() as tmp:
        scene_path = os.path.join(tmp, "scene.tscn")
        with open(scene_path, "w", encoding="utf-8") as handle:
            handle.write(TSCN)
        scene = export.Scene(scene_path, tmp)
        anim = scene.animations["move_cam"]
        track = anim["by_node"]["Cam"]["position"]
        assert track["keys"][0] == (0.0, [0.0, 1.0, 0.0])
        assert track["keys"][-1] == (3.0, [4.0, 1.0, 0.0])
        assert track["transitions"] == [0.5, 0.0, 1.0]
        # Godot's transition 0.5 is an ease-out quadratic: at half the first
        # segment the camera has covered 75% of the distance.
        mid = export.sample_track(track, 1.0)
        assert abs(mid[0] - 1.5) < 1e-4, mid
        # Transition 0 holds the previous key until the next key time.
        held = export.sample_track(track, 2.5)
        assert abs(held[0] - 2.0) < 1e-4, held
        assert abs(export.sample_track(track, 3.0)[0] - 4.0) < 1e-4


def test_parse_dialogue_conditional_and_actions():
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, "test.dialogue")
        with open(path, "w", encoding="utf-8") as handle:
            handle.write(DIALOGUE)
        labels = export.parse_dialogue(path)
        start = labels[0]
        assert start["name"] == "start"
        jumps = [e["target"] for e in start["events"] if e["type"] == "jump"]
        assert jumps == ["next"], jumps
        moves = [e for e in start["events"]
                 if e.get("type") == "do" and e.get("func") == "move_to_name"]
        assert moves and moves[0]["target"] == "Marker"
        assert moves[0]["place"] == "Dest"
        assert moves[0]["seconds"] == 1.0
        turns = [e for e in start["events"]
                 if e.get("type") == "do" and e.get("func") == "turn_to_name"]
        assert turns and turns[0]["rotation"] == [0.0, 90.0, 0.0]


def test_export_reference_behavior():
    with tempfile.TemporaryDirectory() as tmp:
        scene_path = os.path.join(tmp, "scene.tscn")
        dialogue_path = os.path.join(tmp, "scene.dialogue")
        out_path = os.path.join(tmp, "out.beal")
        out_all_path = os.path.join(tmp, "out_all.beal")
        with open(scene_path, "w", encoding="utf-8") as handle:
            handle.write(TSCN)
        with open(dialogue_path, "w", encoding="utf-8") as handle:
            handle.write(DIALOGUE)
        info = export.export_cutscene(scene_path, tmp, out_path,
                                      dialogue_path, "Test Cutscene")
        text = open(out_path, encoding="utf-8").read()
        assert info["clips"] == 1, info
        assert info["speech"] == 3, info  # Hello, Second line, Branch line
        assert "start/move_cam" in text
        assert "start/move:Marker" in text
        assert "start/turn:CamB" in text
        assert "obsolete" not in text
        # Main jump chain lays out start -> next, then the unvisited branch.
        assert text.index("Hello") < text.index("Second line") < text.index("Branch line")
        info_all = export.export_cutscene(scene_path, tmp, out_all_path,
                                          dialogue_path, "Test Cutscene",
                                          include_unreferenced=True)
        text_all = open(out_all_path, encoding="utf-8").read()
        assert info_all["clips"] == 2, info_all
        assert info_all["duration"] > info["duration"], (info, info_all)


TELEPORT_TSCN = '''[gd_scene format=3]

[ext_resource type="PackedScene" path="res://stages/actors/actor_example.tscn" id="1"]

[sub_resource type="Animation" id="ResetAnim"]
length = 0.001

[sub_resource type="Animation" id="JumpA"]
resource_name = "jump_a"
length = 1.0
tracks/0/type = "value"
tracks/0/path = NodePath("ActorExample:position")
tracks/0/keys = {
"times": PackedFloat32Array(0, 1),
"transitions": PackedFloat32Array(1, 1),
"update": 0,
"values": [Vector3(0, 0, 0), Vector3(0, 0, 0)]
}

[sub_resource type="Animation" id="JumpB"]
resource_name = "jump_b"
length = 1.0
tracks/0/type = "value"
tracks/0/path = NodePath("ActorExample:position")
tracks/0/keys = {
"times": PackedFloat32Array(0, 1),
"transitions": PackedFloat32Array(1, 1),
"update": 0,
"values": [Vector3(5, 0, 0), Vector3(5, 0, 0)]
}

[sub_resource type="AnimationLibrary" id="Library"]
_data = {
&"RESET": SubResource("ResetAnim"),
&"jump_a": SubResource("JumpA"),
&"jump_b": SubResource("JumpB")
}

[node name="Root" type="Node3D"]

[node name="CameraAnimation" type="AnimationPlayer" parent="."]
libraries/ = SubResource("Library")

[node name="ActorExample" parent="." instance=ExtResource("1")]
transform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0)
'''

TELEPORT_DIALOGUE = '''~ start
do play_anim("jump_a")
do wait(1.0)
do play_anim("jump_b")
do wait(0.5)
=> END
'''


def test_actor_teleport_adds_hold_key():
    with tempfile.TemporaryDirectory() as tmp:
        scene_path = os.path.join(tmp, "scene.tscn")
        dialogue_path = os.path.join(tmp, "scene.dialogue")
        out_path = os.path.join(tmp, "out.beal")
        with open(scene_path, "w", encoding="utf-8") as handle:
            handle.write(TELEPORT_TSCN)
        with open(dialogue_path, "w", encoding="utf-8") as handle:
            handle.write(TELEPORT_DIALOGUE)
        export.export_cutscene(scene_path, tmp, out_path,
                               dialogue_path, "Teleport Cutscene")
        text = open(out_path, encoding="utf-8").read()
        rows = [(float(m.group(1)), float(m.group(2)))
                for m in re.finditer(
                    r'\(\s*"ActorExample"\s+([0-9.eE+\-]+)\s+([0-9.eE+\-]+)',
                    text)]
        # jump_a holds x=0 through t=2; jump_b starts at x=5 at t=2.
        # A hold key just before the jump prevents sliding between 0 and 5.
        assert any(abs(t - 1.999) < 1e-6 and abs(x) < 1e-6
                   for t, x in rows), rows
        assert any(abs(t - 2.0) < 1e-6 and abs(x - 5.0) < 1e-6
                   for t, x in rows), rows


def main():
    test_parse_animation_keys_and_transitions()
    test_parse_dialogue_conditional_and_actions()
    test_export_reference_behavior()
    test_actor_teleport_adds_hold_key()
    print("TSCN cutscene exporter tests passed")


if __name__ == "__main__":
    main()
