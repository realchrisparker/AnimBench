# AnimBench: runs every test script in this folder (test_*.py), one after another, and shows one pass/fail summary. Internal, not shipped.
#
# In the editor: Tools > Execute Python Script > run_all.py. The scripts run over the next few minutes (leave the editor alone), then a
# dialog shows the summary. From a command line: run_all.ps1 starts the editor, runs everything, writes the summary and quits.
#
# Options (after the script name, in a "py" command: py ".../run_all.py" --quit 34 40):
#   --quit    quit the editor when done (no dialog); used by run_all.ps1.
#   numbers   run only the scripts with those numbers (34 runs test_34_paired_animations.py).
# The summary is also written to <Project>/Saved/AnimBenchTests/summary.txt. Each script works in its own folder under
# /Game/_AnimBenchTest and changes nothing else; the folder is deleted at the end.
#
# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

import datetime
import glob
import importlib
import os
import sys
import time
import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import abtest  # noqa: E402

importlib.reload(abtest)  # the scripts import this module: give them the one patched below

TEST_ROOT = "/Game/_AnimBenchTest"
TIMEOUT_SECONDS = 900          # per script; a script that takes longer is reported as not finished
PAUSE_SECONDS = 1.5            # between scripts, for the closed tabs to go
CONTENT_NEEDED = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"
SUMMARY_FILE = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "AnimBenchTests", "summary.txt")

ARGS = [a for a in sys.argv[1:]]
QUIT = "--quit" in ARGS
ONLY = [a for a in ARGS if a.isdigit()]
SCRIPTS = sorted(p for p in glob.glob(os.path.join(HERE, "test_*.py")) if not ONLY or any(os.path.basename(p).startswith("test_%s_" % n) for n in ONLY))


def log(text):
    unreal.log("[AnimBench tests] " + text)


# Each script ends with Results.finish (or a failed step): catch that instead of its dialog.
_original_finish = abtest.Results.finish
current = {}


def _finish(self, show_dialog=True, after=""):
    _original_finish(self, False, after)
    current["result"] = self


abtest.Results.finish = _finish
abtest.step_failed_hook = lambda message: current.setdefault("error", message)


def close_editors():
    """Closes the AnimBench tabs and every editor the scripts opened on their assets (Animation Sequence, Blend Space, Skeleton...)."""
    abtest.close_animbench_tabs()
    editors = unreal.get_editor_subsystem(unreal.AssetEditorSubsystem)
    if unreal.EditorAssetLibrary.does_directory_exist(TEST_ROOT):
        for path in unreal.EditorAssetLibrary.list_assets(TEST_ROOT, recursive=True, include_folder=False):
            asset = unreal.load_asset(path)
            if asset:
                editors.close_all_editors_for_asset(asset)


def delete_test_folder():
    if not unreal.EditorAssetLibrary.does_directory_exist(TEST_ROOT):
        return True
    unreal.SystemLibrary.collect_garbage()
    return unreal.EditorAssetLibrary.delete_directory(TEST_ROOT) and not unreal.EditorAssetLibrary.does_directory_exist(TEST_ROOT)


runs = []  # (script name, Results or None, error text or "", seconds)
state = {"index": -1, "phase": "pause", "since": time.time(), "started": time.time(), "handle": None}


def start_next():
    state["index"] += 1
    if state["index"] >= len(SCRIPTS):
        finish_run()
        return
    path = SCRIPTS[state["index"]]
    name = os.path.basename(path)
    current.clear()
    log("Running %s (%d of %d)" % (name, state["index"] + 1, len(SCRIPTS)))
    state["phase"] = "running"
    state["since"] = time.time()
    try:
        with open(path) as f:
            code = f.read()
        exec(compile(code, path, "exec"), {"__file__": path, "__name__": "__main__"})
    except Exception as error:  # a script that fails before its steps start
        import traceback
        current["error"] = "the script failed to start: %s" % error
        unreal.log_error(traceback.format_exc())


def tick(dt):
    now = time.time()
    if state["phase"] == "pause":
        if now - state["since"] >= PAUSE_SECONDS:
            start_next()
        return
    if state["phase"] != "running":
        return
    timed_out = now - state["since"] > TIMEOUT_SECONDS
    if "result" not in current and "error" not in current and not timed_out:
        return
    name = os.path.basename(SCRIPTS[state["index"]])
    error = current.get("error", "")
    if timed_out and not error and "result" not in current:
        error = "did not finish within %d s" % TIMEOUT_SECONDS
    runs.append((name, current.get("result"), error, now - state["since"]))
    try:
        close_editors()
    except Exception as e:  # keep going: the next script closes what it needs
        log("Could not close the editors after %s: %s" % (name, e))
    state["phase"] = "pause"
    state["since"] = now


def summary_lines():
    lines = ["AnimBench tests, %s" % datetime.datetime.now().strftime("%Y-%m-%d %H:%M"), ""]
    total_checks = total_failed = scripts_failed = 0
    for name, result, error, seconds in runs:
        checks = sum(1 for l in result.lines if not l.startswith("      ")) if result else 0
        failed = result.failed if result else 0
        bad = bool(error) or failed > 0 or result is None
        total_checks += checks
        total_failed += failed
        scripts_failed += 1 if bad else 0
        status = "PASS " if not bad else ("ERROR" if error or result is None else "FAIL ")
        lines.append("%s  %s: %d checks, %d failed (%ds)%s" % (status, name, checks, failed, seconds, ("  - " + error) if error else ""))
        for line in (result.lines if result else []):
            if line.startswith("FAIL"):
                lines.append("         " + line)
    minutes = (time.time() - state["started"]) / 60.0
    lines += ["", "Total: %d checks, %d failed; %d of %d scripts passed; %.1f minutes." % (
        total_checks, total_failed, len(runs) - scripts_failed, len(runs), minutes)]
    lines.append("RESULT: %s" % ("PASS" if scripts_failed == 0 and runs else "FAIL"))
    return lines


def finish_run():
    state["phase"] = "done"
    unreal.unregister_slate_post_tick_callback(state["handle"])
    abtest.Results.finish = _original_finish
    abtest.step_failed_hook = None
    try:
        close_editors()
    except Exception:
        pass
    current.clear()
    runs_lines = summary_lines()
    deleted = delete_test_folder()
    if not deleted:
        runs_lines.append("(%s could not be deleted in this session; delete it, or let run_all.ps1 remove it after the editor quits.)" % TEST_ROOT)
    os.makedirs(os.path.dirname(SUMMARY_FILE), exist_ok=True)
    with open(SUMMARY_FILE, "w") as f:
        f.write("\n".join(runs_lines) + "\n")
    for line in runs_lines:
        log(line)
    log("Summary written to %s" % SUMMARY_FILE)
    if QUIT:
        unreal.SystemLibrary.quit_editor()
    else:
        unreal.EditorDialog.show_message("AnimBench tests", "\n".join(runs_lines), unreal.AppMsgType.OK)


if not SCRIPTS:
    message = "No test scripts to run%s." % ((" (numbers %s)" % ONLY) if ONLY else "")
    log(message)
    if QUIT:
        os.makedirs(os.path.dirname(SUMMARY_FILE), exist_ok=True)
        with open(SUMMARY_FILE, "w") as f:
            f.write(message + "\nRESULT: FAIL\n")
        unreal.SystemLibrary.quit_editor()
elif not unreal.EditorAssetLibrary.does_asset_exist(CONTENT_NEEDED):
    message = "The tests need the UE5 Mannequin (%s), from the Third Person template. Add it to the project, then run them again." % CONTENT_NEEDED
    log(message)
    if QUIT:
        os.makedirs(os.path.dirname(SUMMARY_FILE), exist_ok=True)
        with open(SUMMARY_FILE, "w") as f:
            f.write(message + "\nRESULT: FAIL\n")
        unreal.SystemLibrary.quit_editor()
    else:
        unreal.EditorDialog.show_message("AnimBench tests", message, unreal.AppMsgType.OK)
else:
    abtest.close_animbench_tabs()
    if not delete_test_folder():
        log("%s is left over from an earlier run and could not be deleted; the scripts make their own sub-folders, so they still run." % TEST_ROOT)
    log("Running %d test scripts: %s" % (len(SCRIPTS), ", ".join(os.path.basename(p) for p in SCRIPTS)))
    state["handle"] = unreal.register_slate_post_tick_callback(tick)
