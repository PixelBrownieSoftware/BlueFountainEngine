#!/usr/bin/env python3
"""Compare the pure BEAL cutscene exporter with the Python reference.

Usage: python3 test/tscn_cutscene_export_parity_test.py [path-to-game]
"""
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TEST_DIR = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, TEST_DIR)
sys.path.insert(0, os.path.join(ROOT, "tools"))

import tscn_cutscene_export as reference
from tscn_convert_parity_test import BealDataReader, normalize, compare


def run_beal(game, env_extra):
    env = os.environ.copy()
    env.update(env_extra)
    result = subprocess.run(
        [game, "--headless", "--ticks", "1", "tools/tscn_cutscene_export.beal"],
        cwd=ROOT, env=env, capture_output=True, text=True)
    if result.returncode != 0:
        raise AssertionError(
            f"BEAL cutscene exporter failed ({result.returncode}):\n"
            f"{result.stdout[-2000:]}\n{result.stderr[-2000:]}")
    return result


def check_case(game, scene, dialogue, label, temp_dir, include_unreferenced=False,
               title="Test Cutscene"):
    scene_path = os.path.join(ROOT, "test", "fixtures", "tscn", "cutscene", scene)
    dialogue_path = os.path.join(
        ROOT, "test", "fixtures", "tscn", "cutscene", dialogue)
    res_root = os.path.dirname(scene_path)
    py_out = os.path.join(temp_dir, "py-" + label + ".beal")
    beal_out = os.path.join(temp_dir, "beal-" + label + ".beal")
    reference.export_cutscene(
        scene_path, res_root, py_out, dialogue_path, title,
        include_unreferenced=include_unreferenced)
    env = {
        "BFE_CUTSCENE_SCENE": scene_path,
        "BFE_CUTSCENE_RES_ROOT": res_root,
        "BFE_CUTSCENE_OUTPUT": beal_out,
        "BFE_CUTSCENE_DIALOGUE": dialogue_path,
    }
    if title is not None:
        env["BFE_CUTSCENE_TITLE"] = title
    if include_unreferenced:
        env["BFE_CUTSCENE_INCLUDE_UNREFERENCED"] = "1"
    result = run_beal(game, env)
    assert "Exported " in result.stdout, result.stdout
    with open(py_out, "r", encoding="utf-8") as handle:
        py_text = handle.read()
    with open(beal_out, "r", encoding="utf-8") as handle:
        beal_text = handle.read()
    py_value = normalize(BealDataReader(py_text).parse())
    beal_value = normalize(BealDataReader(beal_text).parse())
    error = compare(py_value, beal_value, label, 1e-4)
    if error:
        raise AssertionError(error)


def check_default_title(game, temp_dir):
    scene_path = os.path.join(
        ROOT, "test", "fixtures", "tscn", "cutscene", "scene.tscn")
    dialogue_path = os.path.join(
        ROOT, "test", "fixtures", "tscn", "cutscene", "scene.dialogue")
    out = os.path.join(temp_dir, "default-title.beal")
    run_beal(game, {
        "BFE_CUTSCENE_SCENE": scene_path,
        "BFE_CUTSCENE_RES_ROOT": os.path.dirname(scene_path),
        "BFE_CUTSCENE_OUTPUT": out,
        "BFE_CUTSCENE_DIALOGUE": dialogue_path,
    })
    data = BealDataReader(open(out, "r", encoding="utf-8").read()).parse()
    assert data[1] == "Root", data[1]


def check_missing_dialogue_fails(game, temp_dir):
    scene_path = os.path.join(
        ROOT, "test", "fixtures", "tscn", "cutscene", "scene.tscn")
    out = os.path.join(temp_dir, "missing.beal")
    env = os.environ.copy()
    env.update({
        "BFE_CUTSCENE_SCENE": scene_path,
        "BFE_CUTSCENE_RES_ROOT": os.path.dirname(scene_path),
        "BFE_CUTSCENE_OUTPUT": out,
        "BFE_CUTSCENE_DIALOGUE": os.path.join(temp_dir, "missing.dialogue"),
    })
    result = subprocess.run(
        [game, "--headless", "--ticks", "1", "tools/tscn_cutscene_export.beal"],
        cwd=ROOT, env=env, capture_output=True, text=True)
    assert result.returncode != 0, "BEAL exporter accepted missing dialogue"
    assert not os.path.exists(out), "missing dialogue produced output"


def main():
    game = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(
        ROOT, "build", "game")
    if not os.path.exists(game):
        raise SystemExit(f"game binary not found: {game}")
    with tempfile.TemporaryDirectory() as temp_dir:
        check_case(game, "scene.tscn", "scene.dialogue", "scene", temp_dir)
        check_case(game, "scene.tscn", "scene.dialogue", "scene-all", temp_dir,
                   include_unreferenced=True)
        check_case(game, "teleport.tscn", "teleport.dialogue", "teleport",
                   temp_dir, title="Teleport Cutscene")
        check_default_title(game, temp_dir)
        check_missing_dialogue_fails(game, temp_dir)
    print("TSCN cutscene export BEAL/Python parity tests passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
