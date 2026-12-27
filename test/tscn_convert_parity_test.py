#!/usr/bin/env python3
"""Compare the pure BEAL .tscn converter with the Python reference converter.

Usage: python3 test/tscn_convert_parity_test.py [path-to-game]
"""
import math
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(ROOT, "tools"))

import tscn_to_beal as reference


class BealDataReader:
    """Small data-only BEAL reader for parity comparison (not a compiler)."""

    def __init__(self, text):
        self.text = text
        self.pos = 0
        self.length = len(text)

    def skip(self):
        while self.pos < self.length:
            ch = self.text[self.pos]
            if ch in " \t\r\n,":
                self.pos += 1
            elif ch == ";":
                while self.pos < self.length and self.text[self.pos] != "\n":
                    self.pos += 1
            else:
                return

    def parse(self):
        self.skip()
        if self.pos >= self.length:
            raise ValueError("unexpected end of BEAL data")
        ch = self.text[self.pos]
        if ch == "(":
            self.pos += 1
            items = []
            while True:
                self.skip()
                if self.pos >= self.length:
                    raise ValueError("unterminated BEAL list")
                if self.text[self.pos] == ")":
                    self.pos += 1
                    return items
                items.append(self.parse())
        if ch == ")":
            raise ValueError("unexpected ')' in BEAL data")
        if ch == '"':
            self.pos += 1
            out = []
            while self.pos < self.length:
                ch = self.text[self.pos]
                self.pos += 1
                if ch == '"':
                    return "".join(out)
                if ch == "\\":
                    if self.pos >= self.length:
                        raise ValueError("unterminated string escape")
                    escape = self.text[self.pos]
                    self.pos += 1
                    out.append({"n": "\n", "r": "\r", "t": "\t",
                                '"': '"', "\\": "\\"}.get(escape, escape))
                else:
                    out.append(ch)
            raise ValueError("unterminated BEAL string")
        if ch == "#":
            start = self.pos
            while self.pos < self.length and self.text[self.pos] not in " \t\r\n()":
                self.pos += 1
            token = self.text[start:self.pos]
            return {"#t": True, "#f": False}.get(token, ("symbol", token))
        start = self.pos
        while self.pos < self.length and self.text[self.pos] not in " \t\r\n();,":
            self.pos += 1
        token = self.text[start:self.pos]
        if token in ("nil", "()"):
            return None
        if re.fullmatch(r"[+-]?\d+", token):
            return int(token)
        if re.fullmatch(r"[+-]?(?:\d+\.\d*|\.\d+|\d+)(?:[eE][+-]?\d+)?", token):
            return float(token)
        return ("symbol", token)


def normalize(value):
    if isinstance(value, list):
        if not value:
            return None
        return [normalize(item) for item in value]
    return value


def compare(left, right, path="root", tolerance=1e-9):
    if left is None or right is None:
        if left is None and right is None:
            return None
        return f"{path}: {left!r} != {right!r}"
    if isinstance(left, bool) or isinstance(right, bool):
        if left is right:
            return None
        return f"{path}: {left!r} != {right!r}"
    if isinstance(left, (int, float)) and isinstance(right, (int, float)):
        scale = max(1.0, abs(left), abs(right))
        if abs(left - right) <= tolerance * scale:
            return None
        return f"{path}: {left!r} != {right!r}"
    if type(left) is not type(right):
        return f"{path}: type {type(left).__name__} != {type(right).__name__}"
    if isinstance(left, list):
        if len(left) != len(right):
            return f"{path}: length {len(left)} != {len(right)}"
        for index, (a, b) in enumerate(zip(left, right)):
            error = compare(a, b, f"{path}[{index}]", tolerance)
            if error:
                return error
        return None
    if left != right:
        return f"{path}: {left!r} != {right!r}"
    return None


def parse_and_compare(python_text, beal_text, label):
    python_value = normalize(BealDataReader(python_text).parse())
    beal_value = normalize(BealDataReader(beal_text).parse())
    error = compare(python_value, beal_value, label)
    if error:
        raise AssertionError(error)


def run_beal_converter(game, env_extra):
    env = os.environ.copy()
    env.update(env_extra)
    result = subprocess.run(
        [game, "--headless", "--ticks", "1", "tools/tscn_to_beal.beal"],
        cwd=ROOT, env=env, capture_output=True, text=True)
    if result.returncode != 0:
        raise AssertionError(
            f"BEAL converter failed ({result.returncode}):\n"
            f"{result.stdout[-2000:]}\n{result.stderr[-2000:]}")
    return result


def compare_scene(game, fixture, source, temp_dir, label):
    python_text = reference.render_beal(
        reference.convert_file(fixture, source), source)
    beal_out = os.path.join(temp_dir, label + ".beal")
    run_beal_converter(game, {
        "BFE_TSCN_INPUT": fixture,
        "BFE_TSCN_OUTPUT": beal_out,
        "BFE_TSCN_SOURCE": source,
    })
    with open(beal_out, "r", encoding="utf-8") as handle:
        beal_text = handle.read()
    parse_and_compare(python_text, beal_text, label)


def extended_scene():
    long_text = "x" * 7000
    return r'''[gd_scene load_steps=3 format=3]

[ext_resource type="Script" path="res://scripts/thing.gd" id="1_a"]

[sub_resource type="BoxShape3D" id="Shape_1"]
size = Vector3(1.25, -2.5, 3e-05)
flags = {"enabled": true, "count": 42, "ratio": 0.1, &"name": ^"Node/Path"}
grid = Array[Vector2i]([Vector2i(1, 2), Vector2i(3, 4)])
typed_empty = Array[NodePath]([])
bytes = PackedByteArray(1, 2, 255)
half = PackedFloat32Array(0.5, -1.25)
callback = Resource("res://scripts/callback.gd", "name", false, 3.5)
triple = """line one
line two "quote" \ slash"""
escaped = "tab\t nl\n cr\r quote\" slash\\"
long_text = "@LONG@"

[node name="Root" type="Node3D"]
transform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0)
label = "Line\nbreak \"quoted\" \\ path"

[node name="Child" type="MeshInstance3D" parent="." instance=ExtResource("1_a")]
visible = false
targets = [NodePath("../Root")]

[node name="Other" parent="/root/Root"]

[connection signal="ready" from="." to="." method="_on_ready" unbinds=1]

[editable path="Child"]
'''.replace("@LONG@", long_text)


def compare_project(game, temp_dir):
    fixture = os.path.join(ROOT, "test", "fixtures", "tscn", "sample.tscn")
    source = "res://sample.tscn"
    python_dir = os.path.join(temp_dir, "python-project")
    beal_dir = os.path.join(temp_dir, "beal-project")
    reference.write_project(
        python_dir, fixture, source, reference.convert_file(fixture, source),
        project_id="sample-project", project_title="Sample Project")
    run_beal_converter(game, {
        "BFE_TSCN_INPUT": fixture,
        "BFE_TSCN_PROJECT": beal_dir,
        "BFE_TSCN_PROJECT_ID": "sample-project",
        "BFE_TSCN_PROJECT_TITLE": "Sample Project",
        "BFE_TSCN_SOURCE": source,
    })

    python_files = sorted(
        os.path.relpath(os.path.join(root, name), python_dir)
        for root, _, names in os.walk(python_dir) for name in names)
    beal_files = sorted(
        os.path.relpath(os.path.join(root, name), beal_dir)
        for root, _, names in os.walk(beal_dir) for name in names)
    assert python_files == beal_files, (python_files, beal_files)

    for rel in python_files:
        py_path = os.path.join(python_dir, rel)
        be_path = os.path.join(beal_dir, rel)
        if rel.endswith("scenes/sample.beal"):
            with open(py_path, "r", encoding="utf-8") as handle:
                py_text = handle.read()
            with open(be_path, "r", encoding="utf-8") as handle:
                be_text = handle.read()
            parse_and_compare(py_text, be_text, "project:" + rel)
            continue
        with open(py_path, "r", encoding="utf-8") as handle:
            py_text = "\n".join(line for line in handle.read().splitlines()
                                if not line.startswith(";"))
        with open(be_path, "r", encoding="utf-8") as handle:
            be_text = "\n".join(line for line in handle.read().splitlines()
                                if not line.startswith(";"))
        assert py_text == be_text, f"project file mismatch: {rel}"


def check_bad_input_parity(game, temp_dir):
    broken = os.path.join(temp_dir, "broken.tscn")
    with open(broken, "w", encoding="utf-8") as handle:
        handle.write('[node name="Bad" type="Node3D" parent="."]\n'
                     'transform = Transform3D(1, 2\n')
    beal_out = os.path.join(temp_dir, "broken-beal.beal")
    env = os.environ.copy()
    env.update({
        "BFE_TSCN_INPUT": broken,
        "BFE_TSCN_OUTPUT": beal_out,
        "BFE_TSCN_SOURCE": "res://broken.tscn",
    })
    result = subprocess.run(
        [game, "--headless", "--ticks", "1", "tools/tscn_to_beal.beal"],
        cwd=ROOT, env=env, capture_output=True, text=True)
    assert result.returncode != 0, "BEAL converter accepted malformed TSCN"
    assert not os.path.exists(beal_out), "malformed TSCN produced output"
    try:
        reference.convert_file(broken, "res://broken.tscn")
    except reference.TscnError:
        pass
    else:
        raise AssertionError("Python converter accepted malformed TSCN")


def main():
    game = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(
        ROOT, "build", "game")
    if not os.path.exists(game):
        raise SystemExit(f"game binary not found: {game}")

    with tempfile.TemporaryDirectory() as temp_dir:
        compare_scene(
            game, os.path.join(ROOT, "test", "fixtures", "tscn", "sample.tscn"),
            "res://sample.tscn", temp_dir, "sample")
        compare_scene(
            game, os.path.join(ROOT, "test", "fixtures", "tscn", "polygon.tscn"),
            "res://polygon.tscn", temp_dir, "polygon")
        extended = os.path.join(temp_dir, "extended.tscn")
        with open(extended, "w", encoding="utf-8") as handle:
            handle.write(extended_scene())
        compare_scene(game, extended, "res://extended.tscn", temp_dir, "extended")
        compare_project(game, temp_dir)
        check_bad_input_parity(game, temp_dir)

    print("TSCN BEAL/Python parity tests passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
