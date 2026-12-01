# Shared helpers for the AnimBench test scripts in this folder (internal, not shipped).
#
# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

import unreal

lib = unreal.EditorAssetLibrary

# Set by run_all.py: called with a message when a step of run_steps raises, so the run goes on to the next script.
step_failed_hook = None


class Results:
    """Collects PASS / FAIL lines, logs each one, and shows them all in a dialog at the end."""

    def __init__(self, title):
        self.title = title
        self.lines = []
        self.failed = 0

    def check(self, name, ok, detail=""):
        line = "%s  %s%s" % ("PASS" if ok else "FAIL", name, ("  (%s)" % detail) if detail else "")
        self.failed += 0 if ok else 1
        self.lines.append(line)
        (unreal.log if ok else unreal.log_warning)("[AnimBench test] " + line)
        return ok

    def note(self, text):
        self.lines.append("      " + text)
        unreal.log("[AnimBench test] " + text)

    def finish(self, show_dialog=True, after=""):
        summary = "%d checks, %d failed" % (len(self.lines) - sum(1 for l in self.lines if l.startswith("      ")), self.failed)
        unreal.log("[AnimBench test] %s: %s" % (self.title, summary))
        if show_dialog:
            text = "%s\n\n%s%s" % (summary, "\n".join(self.lines), ("\n\n" + after) if after else "")
            unreal.EditorDialog.show_message(self.title, text, unreal.AppMsgType.OK)


def fresh_folder(path):
    """Deletes the test folder from an earlier run (not saved assets only live in memory) and returns the path."""
    if lib.does_directory_exist(path):
        lib.delete_directory(path)
    return path


def close_animbench_tabs():
    """Closes every open AnimBench tab: the tests find the character by looking for the one AnimBench preview in the editor."""
    editors = unreal.get_editor_subsystem(unreal.AssetEditorSubsystem)
    for sequence in unreal.ObjectIterator(unreal.AnimBenchSequence):
        editors.close_all_editors_for_asset(sequence)


def copy(source, folder, name=None):
    name = name or source.split("/")[-1]
    return lib.duplicate_asset(source, "%s/%s" % (folder, name))


def undo():
    unreal.SystemLibrary.execute_console_command(None, "TRANSACTION UNDO")


def run_steps(steps, delay=0.6):
    """Runs each function in steps on a later editor tick, delay seconds apart (an AnimBench tab needs ticks to build its character)."""
    state = {"t": 0.0, "i": 0, "handle": None, "busy": False}

    def tick(dt):
        # A step that shows a progress bar (Bake Clips to Rig Keys) ticks the editor while it runs: wait for it to finish.
        if state["busy"]:
            return
        state["t"] += dt
        if state["t"] < delay:
            return
        state["t"] = 0.0
        if state["i"] >= len(steps):
            unreal.unregister_slate_post_tick_callback(state["handle"])
            return
        step = steps[state["i"]]
        state["i"] += 1
        state["busy"] = True
        try:
            step()
        except Exception as error:  # report and stop rather than leave a callback running
            import traceback
            message = "step %s failed: %s" % (getattr(step, "__name__", "?"), error)
            unreal.log_error("[AnimBench test] %s\n%s" % (message, traceback.format_exc()))
            unreal.unregister_slate_post_tick_callback(state["handle"])
            if step_failed_hook:
                step_failed_hook(message)
        finally:
            state["busy"] = False

    state["handle"] = unreal.register_slate_post_tick_callback(tick)


def dirty_outside(folder):
    """Changed (unsaved) packages outside the test folder: should always be empty."""
    return [p.get_path_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages() if not p.get_path_name().startswith(folder)]


def keep_control_groups_in(folder):
    """Points Project Settings > AnimBench > Control Groups Folder at folder, so the Control Groups assets a test makes (Create Control
    Rig makes them too) stay in the test folder. Returns a function that puts the setting back."""
    settings = unreal.get_default_object(unreal.AnimBenchSettings)
    old = settings.get_editor_property("control_groups_folder")
    settings.set_editor_property("control_groups_folder", unreal.DirectoryPath(path=folder))
    return lambda: settings.set_editor_property("control_groups_folder", old)
