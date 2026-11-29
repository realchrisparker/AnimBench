# Shared helpers for the AnimBench test scripts in this folder (internal, not shipped).
#
# AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

import unreal

lib = unreal.EditorAssetLibrary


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


def copy(source, folder, name=None):
    name = name or source.split("/")[-1]
    return lib.duplicate_asset(source, "%s/%s" % (folder, name))


def undo():
    unreal.SystemLibrary.execute_console_command(None, "TRANSACTION UNDO")


def dirty_outside(folder):
    """Changed (unsaved) packages outside the test folder: should always be empty."""
    return [p.get_path_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages() if not p.get_path_name().startswith(folder)]
