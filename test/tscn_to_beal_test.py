#!/usr/bin/env python3
"""Unit tests for tools/tscn_to_beal.py (no engine build required)."""
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(ROOT, "tools"))

import tscn_to_beal as tscn


def field(fields, key):
    for entry in fields:
        if entry[0] == key:
            return entry[1]
    return None


def test_fixture():
    fixture = os.path.join(ROOT, "test", "fixtures", "tscn", "sample.tscn")
    doc = tscn.convert_file(fixture, "res://sample.tscn")
    assert doc[0] == "bfe-tscn-v1"
    top = doc[1:]
    assert field(top, "source") == "res://sample.tscn"
    assert field(field(top, "gd_scene"), "format") == 3
    ext = field(top, "ext_resources")
    sub = field(top, "sub_resources")
    nodes = field(top, "nodes")
    assert len(ext) == 2
    assert field(ext[0], "path") == "res://scripts/sample.gd"
    assert field(ext[1], "type") == "PackedScene"
    assert len(sub) == 2
    assert field(field(sub[0], "properties"), "size") == ["vector3", 2, 3, 4]
    anim = field(sub[1], "properties")
    keys = field(anim, "tracks/0/keys")
    assert keys[0] == "dict"
    assert keys[1] == ["pair", "clips", ["packed-string-array", "idle", "walk"]]
    assert keys[2] == ["pair", "times", ["packed-float32array", 0, 1]]
    assert keys[3] == ["pair", "labels",
                       ["array", ["string-name", "start"], ["string-name", "end"]]]

    assert len(nodes) == 2
    root, child = nodes
    assert field(root, "name") == "Root"
    assert field(root, "unique_id") == 100
    root_props = field(root, "properties")
    label = field(root_props, "label")
    assert label == 'Line\nbreak "quoted" \\ path'
    transform = field(root_props, "transform")
    assert transform[0] == "transform3d"
    assert all(isinstance(item, (int, float)) for item in transform[1:])
    assert abs(transform[1] - (-4.37114e-08)) < 1e-15
    assert transform[10:13] == [10.5, 2, -3.25]

    assert field(child, "parent") == "."
    assert field(child, "instance") == ["ext-resource", "2_def"]
    assert field(child, "node_paths") == ["packed-string-array", "target"]
    child_props = field(child, "properties")
    assert field(child_props, "target") == ["node-path", "../Root"]
    assert field(child_props, "grid") == ["array", ["vector2i", 1, 2],
                                          ["vector2i", 3, 4]]
    assert field(child_props, "exceptions") == [
        "typed-array", "Vector2i", ["vector2i", 57, 74]]
    assert field(child_props, "material_ref") == ["sub-resource", "BoxShape3D_1"]

    assert len(field(top, "connections")) == 1
    assert field(field(top, "connections")[0], "signal") == "ready"
    assert len(field(top, "editables")) == 1
    assert field(field(top, "editables")[0], "path") == "Thing"

    rendered = tscn.render_beal(doc, "res://sample.tscn")
    assert rendered.startswith('("bfe-tscn-v1"')
    assert '("source" "res://sample.tscn")' in rendered
    # Numbers must not use exponent notation (BEAL reader limitation).
    number_part = rendered.replace('"Line\\nbreak \\"quoted\\" \\\\ path"', "")
    assert "e-08" not in number_part
    assert "e-06" not in number_part


def test_numbers_and_strings():
    assert tscn.format_number(-4.37114e-08) == "-0.0000000437114"
    assert tscn.format_number(1.5) == "1.5"
    assert tscn.format_number(2.0) == "2.0"
    assert tscn.format_number(0.0) == "0.0"
    assert tscn.escape_beal_string("a\"b\\c\n") == '"a\\"b\\\\c\\n"'
    long_text = ("ok\u00e9" * 2000)
    converted = tscn.convert_string(long_text)
    assert converted[0] == "long-string"
    assert "".join(converted[1:]) == long_text
    assert all(len(chunk.encode("utf-8")) <= tscn.BEAL_STRING_CHUNK_BYTES
               for chunk in converted[1:])
    assert tscn.convert_string("short") == "short"


def test_cli_roundtrip():
    fixture = os.path.join(ROOT, "test", "fixtures", "tscn", "sample.tscn")
    with tempfile.TemporaryDirectory() as temp_dir:
        output = os.path.join(temp_dir, "sample.beal")
        result = subprocess.run(
            [sys.executable, os.path.join(ROOT, "tools", "tscn_to_beal.py"),
             fixture, output, "--source-path", "res://sample.tscn", "--quiet"],
            capture_output=True, text=True)
        assert result.returncode == 0, result.stderr
        with open(output, "r", encoding="utf-8") as handle:
            text = handle.read()
        assert text.rstrip().endswith(")")
        assert '("source" "res://sample.tscn")' in text
        # Invalid input must fail with a clear error and no output file.
        broken = os.path.join(temp_dir, "broken.tscn")
        with open(broken, "w", encoding="utf-8") as handle:
            handle.write('[node name="Bad" type="Node3D" parent="."]\ntransform = Transform3D(1, 2\n')
        bad_output = os.path.join(temp_dir, "broken.beal")
        result = subprocess.run(
            [sys.executable, os.path.join(ROOT, "tools", "tscn_to_beal.py"),
             broken, bad_output],
            capture_output=True, text=True)
        assert result.returncode != 0
        assert "tscn_to_beal:" in result.stderr
        assert not os.path.exists(bad_output)


def test_project_generation():
    fixture = os.path.join(ROOT, "test", "fixtures", "tscn", "sample.tscn")
    with tempfile.TemporaryDirectory() as temp_dir:
        project = os.path.join(temp_dir, "sample-world")
        result = subprocess.run(
            [sys.executable, os.path.join(ROOT, "tools", "tscn_to_beal.py"),
             fixture, "--project", project,
             "--project-id", "sample-project",
             "--project-title", "Sample Converted Project",
             "--project-version", "0.2.0",
             "--source-path", "res://sample.tscn", "--quiet"],
            capture_output=True, text=True)
        assert result.returncode == 0, result.stderr
        manifest_path = os.path.join(project, "manifest.beal")
        main_path = os.path.join(project, "main.beal")
        scene_path = os.path.join(project, "scenes", "sample.beal")
        smoke_path = os.path.join(project, "tests", "smoke.beal")
        for path in (manifest_path, main_path, scene_path, smoke_path):
            assert os.path.exists(path), path
        with open(manifest_path, "r", encoding="utf-8") as handle:
            manifest = handle.read()
        assert '(id "sample-project")' in manifest
        assert '(title "Sample Converted Project")' in manifest
        assert '(version "0.2.0")' in manifest
        assert '(entry "main.beal")' in manifest
        assert '(files ("main.beal"))' in manifest
        with open(main_path, "r", encoding="utf-8") as handle:
            main_text = handle.read()
        assert '(load-file "examples/lib/tscn-viewer.beal")' in main_text
        assert '(project-file "scenes/sample.beal")' in main_text
        assert '(define (render) (tscn-viewer-render))' in main_text
        with open(smoke_path, "r", encoding="utf-8") as handle:
            smoke = handle.read()
        assert 'TSCN project smoke test passed' in smoke
        with open(scene_path, "r", encoding="utf-8") as handle:
            scene = handle.read()
        assert scene.startswith('("bfe-tscn-v1"')
        # Project mode rejects an additional explicit output path.
        conflict = subprocess.run(
            [sys.executable, os.path.join(ROOT, "tools", "tscn_to_beal.py"),
             fixture, os.path.join(temp_dir, "extra.beal"),
             "--project", os.path.join(temp_dir, "other")],
            capture_output=True, text=True)
        assert conflict.returncode == 2
        assert "cannot combine" in conflict.stderr


def main():
    test_fixture()
    test_numbers_and_strings()
    test_cli_roundtrip()
    test_project_generation()
    print("TSCN Python converter tests passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
