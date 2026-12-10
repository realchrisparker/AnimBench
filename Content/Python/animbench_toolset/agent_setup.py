# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).
"""Helps AI agents find AnimBench. Through Unreal MCP an agent first sees only list_toolsets, describe_toolset and call_tool, so it
does not know AnimBench is there until it looks. Agents read AGENTS.md and CLAUDE.md in the project folder when they start;
write_agent_instructions puts a short AnimBench section in both (between markers, so writing it again replaces it). Nothing is
written unless the user asks: Tools > AnimBench > Write Agent Instructions, or a call to write_agent_instructions."""

import os

import unreal

FILES = ("AGENTS.md", "CLAUDE.md")
BEGIN = "<!-- AnimBench agent instructions: begin (written by AnimBench; writing them again replaces this section) -->"
END = "<!-- AnimBench agent instructions: end -->"

TOOLSET_PREFIX = "animbench_toolset.toolsets."
SKILL_TOOLSET = "ToolsetRegistry.AgentSkillToolset"
SKILL_PATH = "/AnimBench/Python/animbench_toolset/skills_PY.AnimBenchAnimateFromDescriptionSkill"
INBETWEEN_SKILL_PATH = "/AnimBench/Python/animbench_toolset/skills_PY.AnimBenchInbetweenSkill"

INSTRUCTIONS = """\
## AnimBench: character animation in the Unreal Editor

This project uses the AnimBench plugin. An **AnimBench Sequence** is an animation asset (class `AnimBenchSequence`) that opens in
its own editor tab with a character, a layered Control Rig and a timeline. When the user talks about an AnimBench Sequence, about
what is open in AnimBench, or asks you to make or change a character animation, use AnimBench's tools; don't take screenshots or
edit `.uasset` files to find out.

AnimBench's tools are in the Unreal Editor, through the Unreal MCP server. They are not listed as separate MCP tools: reach them
with `list_toolsets`, `describe_toolset` and `call_tool` (`toolset_name`, `tool_name`, `arguments`).

1. **See what is open:** `call_tool` with toolset_name `{prefix}AnimBenchSequenceTools`, tool_name `list_open_sequences`. Then
   `get_sequence_info` (leave out `sequence` to use the one open in a tab).
2. **Find the tools:** `describe_toolset` on any of these six:
   - `{prefix}AnimBenchSequenceTools`: create, open and set up sequences, base animations, playback range, checks, export.
   - `{prefix}AnimBenchPoseTools`: read and key controls, copy, paste and mirror poses, tween, remove keys.
   - `{prefix}AnimBenchGroupAndLibraryTools`: Control Groups and the Pose Library.
   - `{prefix}AnimBenchMotionTools`: animate from a description in body terms (`get_character_frame`, `key_poses`,
     `describe_pose`, and `auto_pose` to place the body around a reach).
   - `{prefix}AnimBenchLayerTools`: layers on top of the animation's own keys, and variations of an animation
     (`make_variations`, `solo_layer`, `export_layers`).
   - `{prefix}AnimBenchInbetweenTools`: in-between the animator's key poses on a layer of its own (`start_inbetweening`,
     `review_motion`).
3. **Before you animate**, read AnimBench's skill: `call_tool` with toolset_name `{skill_toolset}`, tool_name `GetSkills`,
   arguments `{{"SkillPaths": ["{skill_path}"]}}`. Before you in-between key poses, read `{inbetween_skill_path}` the same way.

Every AnimBench tool edit is an ordinary edit in the open tab: the user sees it and can undo it with Ctrl+Z. If `list_toolsets`
shows no AnimBench toolsets, the editor needs the Python Editor Script Plugin and Toolset Registry plugins on.
""".format(prefix=TOOLSET_PREFIX, skill_toolset=SKILL_TOOLSET, skill_path=SKILL_PATH, inbetween_skill_path=INBETWEEN_SKILL_PATH)


def project_dir():
    """The project folder, as a full path."""
    return os.path.normpath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))


def section():
    """The AnimBench section as it is written, markers included."""
    return "%s\n%s%s\n" % (BEGIN, INSTRUCTIONS, END)


def has_instructions(folder=None):
    """True when every instructions file in the folder (the project folder by default) has the AnimBench section."""
    folder = folder or project_dir()
    for name in FILES:
        path = os.path.join(folder, name)
        if not os.path.isfile(path):
            return False
        with open(path, encoding="utf-8") as file:
            if BEGIN not in file.read():
                return False
    return True


def write_agent_instructions(folder=None):
    """Puts the AnimBench section in AGENTS.md and CLAUDE.md in the folder (the project folder by default), making the files when
    they are missing. An AnimBench section already there is replaced; the rest of each file is kept. Returns the paths written."""
    folder = folder or project_dir()
    written = []
    for name in FILES:
        path = os.path.join(folder, name)
        text = ""
        if os.path.isfile(path):
            with open(path, encoding="utf-8", newline="") as file:
                text = file.read()
        newline = "\r\n" if "\r\n" in text else "\n"
        block = section().replace("\n", newline)
        start = text.find(BEGIN)
        if start >= 0:
            end = text.find(END, start)
            end = len(text) if end < 0 else end + len(END)
            if text[end:end + len(newline)] == newline:
                end += len(newline)
            text = text[:start] + block + text[end:]
        else:
            if text and not text.endswith(newline):
                text += newline
            text += (newline if text else "") + block
        with open(path, "w", encoding="utf-8", newline="") as file:
            file.write(text)
        written.append(path)
    return written


def write_from_menu():
    """The Tools menu command: asks first, writes, then says where."""
    folder = project_dir()
    paths = [os.path.join(folder, name) for name in FILES]
    answer = unreal.EditorDialog.show_message(
        "AnimBench: Write Agent Instructions",
        "AI agents connected through Unreal MCP don't see AnimBench's tools until they look for them. AnimBench can add a short "
        "section to these files, which agents read when they start:\n\n%s\n\nA file that is missing is made; an AnimBench section "
        "already there is replaced and the rest of the file is kept. Restart your agent afterwards.\n\nWrite them?" % "\n".join(paths),
        unreal.AppMsgType.YES_NO)
    if answer != unreal.AppReturnType.YES:
        return
    try:
        written = write_agent_instructions(folder)
    except OSError as error:
        unreal.EditorDialog.show_message("AnimBench: Write Agent Instructions", "Could not write the files: %s" % error, unreal.AppMsgType.OK)
        return
    unreal.log("AnimBench: agent instructions written to %s." % ", ".join(written))
    unreal.EditorDialog.show_message("AnimBench: Write Agent Instructions", "Written:\n\n%s" % "\n".join(written), unreal.AppMsgType.OK)


def register_menu():
    """Adds Tools > AnimBench > Write Agent Instructions to the editor's main menu."""
    menus = unreal.ToolMenus.get()
    menu = menus.extend_menu("LevelEditor.MainMenu.Tools")
    menu.add_section("AnimBench", "AnimBench")
    entry = unreal.ToolMenuEntry(name="AnimBenchWriteAgentInstructions", type=unreal.MultiBlockType.MENU_ENTRY)
    entry.set_label("Write Agent Instructions (AnimBench)")
    entry.set_tool_tip("Adds a short AnimBench section to AGENTS.md and CLAUDE.md in the project folder, so AI agents connected "
                       "through Unreal MCP know AnimBench's tools are there and how to reach them. Asks first.")
    entry.set_string_command(unreal.ToolMenuStringCommandType.PYTHON, "",
                             "from animbench_toolset import agent_setup; agent_setup.write_from_menu()")
    menu.add_menu_entry("AnimBench", entry)
    menus.refresh_all_widgets()
