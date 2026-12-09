# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).
"""AnimBench's tools for AI agents. Every tool reads or writes an AnimBench Sequence's Control Rig keys through AnimBenchEditorLibrary,
so whatever an agent does is a normal edit: undoable with Ctrl+Z, and the same as doing it by hand."""

import json

import unreal

import toolset_registry
from toolset_registry.registration import Registration

from animbench_toolset import common
from animbench_toolset.common import LIBRARY

_TWEEN_TOOLS = {
    "tween": unreal.AnimBenchTweenTool.TWEEN,
    "blend_neighbor": unreal.AnimBenchTweenTool.BLEND_NEIGHBOR,
    "push_pull": unreal.AnimBenchTweenTool.PUSH_PULL,
    "blend_ease": unreal.AnimBenchTweenTool.BLEND_EASE,
    "move_relative": unreal.AnimBenchTweenTool.MOVE_RELATIVE,
    "smooth_rough": unreal.AnimBenchTweenTool.SMOOTH_ROUGH,
    "blend_to_copied_pose": unreal.AnimBenchTweenTool.BLEND_TO_COPIED_POSE,
}


@unreal.uclass()
class AnimBenchSequenceTools(unreal.ToolsetDefinition):
    """AnimBench: make and set up character animations in the Unreal Editor. Use when creating, opening or inspecting an AnimBench
    Sequence (an animation asset with its own editor tab: a character, a layered Control Rig, and a timeline), choosing its character
    mesh and Control Rig, putting an existing animation under the rig as a base layer, baking that animation into rig keys, setting the
    playback range or playhead, adding a second character for paired animations, running the export checks, or exporting the result
    as an Animation Sequence. Frames are timeline frames at the sequence's frame rate (30 fps by default). When a tool takes an
    optional sequence, leaving it out uses the AnimBench Sequence open in a tab. role picks the character in a paired animation
    (leave it empty for the first character)."""

    @toolset_registry.tool_call
    @staticmethod
    def list_open_sequences() -> list[str]:
        """The asset paths of the AnimBench Sequences open in a tab.

        Returns:
            Asset paths, for example /Game/Animations/AB_Jump.AB_Jump.
        """
        return [sequence.get_path_name() for sequence in common.open_sequences()]

    @toolset_registry.tool_call
    @staticmethod
    def get_sequence_info(sequence: unreal.AnimBenchSequence | None = None) -> str:
        """Describes an AnimBench Sequence: its characters (roles) with their mesh and Control Rig, the playback range, the frame rate,
        the playhead and the frames that have rig keys. Start here to learn what you are working on.

        Args:
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.

        Returns:
            JSON.
        """
        sequence = common.resolve(sequence)
        # A bool UFUNCTION with out parameters gives the out values (None when it returned false).
        start, end, fps = LIBRARY.get_playback_range(sequence) or (0, 0, 0.0)
        roles = []
        for role in LIBRARY.get_role_names(sequence):
            rig = LIBRARY.get_control_rig(sequence, role or "")
            roles.append({
                "role": str(role or ""),
                "control_rig": common.asset_path(rig) or "Basic FK rig (one control per bone)",
                "keyed_frames": list(LIBRARY.get_keyed_frames(sequence, [], role or "")),
                "selected_controls": [str(name) for name in LIBRARY.get_selected_controls(sequence, role or "")],
            })
        try:
            mesh = sequence.get_editor_property("preview_mesh")
        except Exception:
            mesh = None
        return common.to_json({
            "sequence": sequence.get_path_name(),
            "preview_mesh": common.asset_path(mesh),
            "active_role": str(LIBRARY.get_active_role(sequence)),
            "characters": roles,
            "playback_range": [start, end],
            "frame_rate": fps,
            "current_frame": LIBRARY.get_current_frame(sequence),
        })

    @toolset_registry.tool_call
    @staticmethod
    def create_sequence(folder: str, name: str, mesh: unreal.SkeletalMesh, control_rig: unreal.Object | None = None) -> unreal.AnimBenchSequence:
        """Creates an AnimBench Sequence for a character and opens it in its tab.

        Args:
            folder: Content folder for the new asset, for example /Game/Animations.
            name: Asset name, for example AB_Jump.
            mesh: The character's Skeletal Mesh.
            control_rig: The Control Rig to animate with. Leave out to use the first rig made for the mesh's skeleton (find_control_rigs),
                or the Basic FK rig when there is none.

        Returns:
            The new AnimBench Sequence.
        """
        asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
        sequence = asset_tools.create_asset(name, folder, unreal.AnimBenchSequence, unreal.AnimBenchSequenceFactory())
        if sequence is None:
            raise RuntimeError("Could not create %s/%s (does it exist already?)." % (folder, name))
        LIBRARY.set_preview_mesh(sequence, mesh)
        if control_rig is None:
            rigs = LIBRARY.find_control_rigs(mesh, True)
            control_rig = unreal.load_asset(rigs[0]) if rigs else None
        LIBRARY.set_control_rig(sequence, control_rig)
        unreal.EditorAssetLibrary.save_loaded_asset(sequence)
        unreal.get_editor_subsystem(unreal.AssetEditorSubsystem).open_editor_for_assets([sequence])
        return sequence

    @toolset_registry.tool_call
    @staticmethod
    def open_sequence(sequence: unreal.AnimBenchSequence) -> bool:
        """Opens an AnimBench Sequence in its tab (most tools need the tab open: the character and its rig live there).

        Args:
            sequence: The AnimBench Sequence.
        """
        common.resolve(sequence, open_tab=True)
        return True

    @toolset_registry.tool_call
    @staticmethod
    def edit_animation(animation: unreal.AnimSequenceBase) -> unreal.AnimBenchSequence:
        """Makes an AnimBench Sequence from an existing animation, to change it: the animation is the base layer and the rig keys are
        added on top. Opens it in its tab.

        Args:
            animation: The Animation Sequence to edit.

        Returns:
            The new AnimBench Sequence, next to the animation.
        """
        common.start()
        sequence = LIBRARY.edit_in_anim_bench(animation)
        if sequence is None:
            common.fail("Could not make an AnimBench Sequence for %s" % animation.get_name())
        return sequence

    @toolset_registry.tool_call
    @staticmethod
    def find_control_rigs(mesh: unreal.SkeletalMesh, only_made_for_mesh: bool = True) -> list[str]:
        """The Control Rigs that fit a character, best first.

        Args:
            mesh: The character's Skeletal Mesh.
            only_made_for_mesh: True for rigs made for the mesh's skeleton; False for every rig that fits.

        Returns:
            Asset paths of the rigs.
        """
        return list(LIBRARY.find_control_rigs(mesh, only_made_for_mesh))

    @toolset_registry.tool_call
    @staticmethod
    def create_control_rig(mesh: unreal.SkeletalMesh, object_path: str | None = None) -> str:
        """Makes a Control Rig for a character that has none: the Unreal mannequin's controls (FK and IK arms and legs, spine, neck,
        foot roll) where the skeleton has those parts, and an FK control for every other bone.

        Args:
            mesh: The character's Skeletal Mesh.
            object_path: Where to save the rig, for example /Game/Rigs/CR_Hero. Leave empty for CR_<skeleton> next to the skeleton.

        Returns:
            The new rig's asset path.
        """
        common.start()
        rig = LIBRARY.create_control_rig(mesh, object_path or "")
        if rig is None:
            common.fail("Could not create a Control Rig for %s" % mesh.get_name())
        return rig.get_path_name()

    @toolset_registry.tool_call
    @staticmethod
    def set_character(sequence: unreal.AnimBenchSequence | None = None, mesh: unreal.SkeletalMesh | None = None,
                      control_rig: unreal.Object | None = None, role: str | None = None) -> bool:
        """Changes a character's mesh and/or Control Rig.

        Args:
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            mesh: The new Skeletal Mesh. Leave out to keep the mesh.
            control_rig: The new Control Rig. Leave out to keep the rig.
            role: Which character (empty: the first).
        """
        sequence = common.resolve(sequence)
        common.start()
        if mesh is not None and not LIBRARY.set_preview_mesh(sequence, mesh, role or ""):
            common.fail("Could not set the mesh")
        if control_rig is not None and not LIBRARY.set_control_rig(sequence, control_rig, False, role or ""):
            common.fail("Could not set the Control Rig")
        return True

    @toolset_registry.tool_call
    @staticmethod
    def set_base_animation(animation: unreal.AnimSequenceBase, sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> bool:
        """Puts an animation under the character's rig as its base layer (replacing the clips there), and fits the playback range to
        it. Rig keys are added on top of it.

        Args:
            animation: An Animation Sequence for the character's skeleton.
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).
        """
        sequence = common.resolve(sequence)
        common.start()
        if not LIBRARY.set_base_animation(sequence, animation, role or ""):
            common.fail("Could not set the base animation")
        LIBRARY.fit_playback_range_to_clips(sequence)
        return True

    @toolset_registry.tool_call
    @staticmethod
    def bake_base_animation_to_keys(sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> bool:
        """Turns the base animation into rig keys on every frame and removes the clips, so the whole motion can be edited key by key.

        Args:
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).
        """
        sequence = common.resolve(sequence)
        common.start()
        if not LIBRARY.bake_clips_to_rig_keys(sequence, role or ""):
            common.fail("Could not bake the clips")
        return True

    @toolset_registry.tool_call
    @staticmethod
    def remove_base_animation(sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> bool:
        """Removes the animation clips under the character's rig. The rig keys stay.

        Args:
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).
        """
        sequence = common.resolve(sequence)
        common.start()
        if not LIBRARY.remove_animation_clips(sequence, role or ""):
            common.fail("Could not remove the clips")
        return True

    @toolset_registry.tool_call
    @staticmethod
    def set_playback_range(start: int, end: int, sequence: unreal.AnimBenchSequence | None = None) -> bool:
        """Sets the playback range, which is what Export bakes.

        Args:
            start: First frame.
            end: Last frame.
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
        """
        sequence = common.resolve(sequence, open_tab=False)
        return LIBRARY.set_playback_range(sequence, start, end)

    @toolset_registry.tool_call
    @staticmethod
    def fit_playback_range(to: str = "keys", sequence: unreal.AnimBenchSequence | None = None) -> bool:
        """Fits the playback range to the rig keys or to the animation clips.

        Args:
            to: "keys" (first to last key) or "clips" (start to end of the clips).
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
        """
        sequence = common.resolve(sequence)
        if to not in ("keys", "clips"):
            raise ValueError('to must be "keys" or "clips".')
        fitted = LIBRARY.fit_playback_range_to_keys(sequence) if to == "keys" else LIBRARY.fit_playback_range_to_clips(sequence)
        if not fitted:
            raise RuntimeError("There are no %s to fit the playback range to." % to)
        return True

    @toolset_registry.tool_call
    @staticmethod
    def set_current_frame(frame: int, sequence: unreal.AnimBenchSequence | None = None) -> bool:
        """Moves the playhead. Pose tools (key_pose, paste_pose, mirror_pose, tween_pose, library poses) work at the playhead.

        Args:
            frame: The timeline frame.
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
        """
        sequence = common.resolve(sequence)
        common.start()
        if not LIBRARY.set_current_frame(sequence, frame):
            common.fail("Could not move the playhead")
        return True

    @toolset_registry.tool_call
    @staticmethod
    def add_second_character(mesh: unreal.SkeletalMesh | None = None, role_name: str | None = None, sequence: unreal.AnimBenchSequence | None = None) -> bool:
        """Adds a second character for a paired animation (a grapple, a takedown), keyed on the same timeline. Each character exports
        its own animation.

        Args:
            mesh: The second character's Skeletal Mesh. Leave out to use the first character's.
            role_name: Its name, for example Victim. Leave empty for the default.
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
        """
        sequence = common.resolve(sequence)
        common.start()
        if not LIBRARY.add_second_character(sequence, mesh, role_name or ""):
            common.fail("Could not add a second character")
        return True

    @toolset_registry.tool_call
    @staticmethod
    def set_character_placement(role: str, location: list[float], yaw: float, sequence: unreal.AnimBenchSequence | None = None) -> bool:
        """Places the second character relative to the first (who stands at the origin), with its keys and clips.

        Args:
            role: The second character's name.
            location: [X, Y, Z] in centimetres.
            yaw: Turn about Z in degrees.
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
        """
        sequence = common.resolve(sequence)
        common.start()
        if len(location) != 3:
            raise ValueError("location must be [X, Y, Z].")
        if not LIBRARY.set_role_placement(sequence, role, unreal.Vector(*location), yaw):
            common.fail("Could not place %s" % role)
        return True

    @toolset_registry.tool_call
    @staticmethod
    def match_to_other_character(control: str, target: str, match_rotation: bool = False, start_frame: int = -1, end_frame: int = -1,
                                 role: str | None = None, sequence: unreal.AnimBenchSequence | None = None) -> bool:
        """Keys a control of one character onto a control or bone of the other (a hand onto the other's neck, for example), at the
        playhead or over a frame range.

        Args:
            control: The control to move (on the character named by role).
            target: The other character's control or bone to put it on.
            match_rotation: True to match its rotation too.
            start_frame: First frame of a range (-1: only the playhead's frame).
            end_frame: Last frame of the range.
            role: The character whose control moves (empty: the first).
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
        """
        sequence = common.resolve(sequence)
        common.start()
        if not LIBRARY.match_to_other_character(sequence, control, target, match_rotation, start_frame, end_frame, role or ""):
            common.fail("Could not match %s to %s" % (control, target))
        return True

    @toolset_registry.tool_call
    @staticmethod
    def check_export(sequence: unreal.AnimBenchSequence | None = None) -> str:
        """Runs the export checks (foot sliding, stretched bones, keys outside the range, ...) without exporting.

        Args:
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.

        Returns:
            JSON list of problems: check, severity, message, frame (-1 when it is not about one frame). Empty when all is well.
        """
        sequence = common.resolve(sequence)
        problems = []
        for result in LIBRARY.check_export(sequence):
            problems.append({
                "check": str(result.check),
                "severity": getattr(result.severity, "name", str(result.severity)).split(".")[-1].lower(),
                "message": result.message,
                "frame": result.frame,
            })
        return common.to_json(problems)

    @toolset_registry.tool_call
    @staticmethod
    def export_animation(package_name: str, sequence: unreal.AnimBenchSequence | None = None) -> list[str]:
        """Exports the sequence as an Animation Sequence (and a Montage when its export settings ask for one), creating or replacing
        the asset. The export checks run first: an error stops the export. A paired animation exports one animation per character,
        named <package_name>_<Role>.

        Args:
            package_name: Where to export, for example /Game/Animations/AS_Jump.
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.

        Returns:
            The exported animations' asset paths.
        """
        sequence = common.resolve(sequence)
        common.start()
        exported = LIBRARY.export_animations(sequence, package_name)
        if not exported:
            common.fail("The export did not run")
        return [anim.get_path_name() for anim in exported]


@unreal.uclass()
class AnimBenchPoseTools(unreal.ToolsetDefinition):
    """AnimBench: pose and key a character's Control Rig in an AnimBench Sequence. Use when reading or changing where a character's
    controls are at a frame, keying poses, moving or removing keys, selecting controls, copying, pasting or mirroring a pose,
    in-betweening with the tween tools, or taking some controls' motion from another animation.

    How values work: get_control_values gives what the rig produces at a frame (with the base animation and all keys applied), and
    set_control_values keys controls so the rig produces the values you give, whatever is underneath. So read, change, write back.
    Transform controls give location (centimetres), rotation (degrees about X, Y and Z: roll, pitch, yaw) and scale. On a rig made for
    animating (CR_Mannequin_Body, or one made by create_control_rig) these are in the character's space: from its origin on the floor,
    Z up; Unreal mannequins face +Y. On the Basic FK rig they are each bone's transform relative to its parent bone. Float, integer
    and bool controls (IK/FK switches, foot roll, stretch) give one value.

    On CR_Mannequin_Body style rigs, arms start in FK and legs in IK: key the arm_l_fk_ik_switch / leg_r_fk_ik_switch bools to change
    that. Control names look like hand_l_ik_ctrl, foot_r_ik_ctrl, upperarm_l_fk_ctrl, spine_03_ctrl, head_ctrl, body_ctrl,
    global_ctrl: call list_controls for the rig's real names. Every edit is one undo step in the editor."""

    @toolset_registry.tool_call
    @staticmethod
    def list_controls(only_keyable: bool = True, sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> str:
        """The character's Control Rig controls.

        Args:
            only_keyable: True to leave out controls that cannot be keyed.
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            JSON list: name, parent, type (Transform, EulerTransform, Position, Rotator, Float, Integer, Bool...), visible (drawn in
            the viewport now; an arm's IK controls are hidden while it is on FK), selected.
        """
        sequence = common.resolve(sequence)
        common.start()
        controls = LIBRARY.get_rig_controls(sequence, role or "")
        if not controls:
            common.fail("The character has no Control Rig controls")
        return common.to_json([
            {"name": str(c.name), "parent": str(c.parent) if str(c.parent) != "None" else None, "type": c.type,
             "visible": c.visible, "selected": c.selected}
            for c in controls if c.keyable or not only_keyable
        ])

    @toolset_registry.tool_call
    @staticmethod
    def get_control_values(controls: list[str], frame: int = -1, sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> str:
        """What the rig gives controls at a frame. The playhead does not move.

        Args:
            controls: Control names. An empty list reads every keyable control.
            frame: The timeline frame (-1: the playhead's frame).
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            JSON object by control name: type, and location / rotation / scale (transform controls) or value (float, integer, bool).
        """
        sequence = common.resolve(sequence)
        common.start()
        values = LIBRARY.get_control_values(sequence, [unreal.Name(c) for c in controls], frame, role or "")
        if not values:
            common.fail("Could not read the controls")
        return common.to_json({str(v.control): common.value_to_dict(v) for v in values})

    @toolset_registry.tool_call
    @staticmethod
    def set_control_values(values: str, frame: int = -1, sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> int:
        """Keys controls at a frame so the rig gives these values (one undo step). The playhead moves to the frame.

        Args:
            values: JSON object by control name, in the form get_control_values gives. For a transform control give any of
                "location" [X, Y, Z], "rotation" [X, Y, Z] degrees and "scale" [X, Y, Z]; what you leave out stays as it is now. For a
                float, integer or bool control give "value". Example: {"hand_r_ik_ctrl": {"location": [30, 40, 120]},
                "arm_r_fk_ik_switch": {"value": true}}. Switches are keyed first, so a limb switched to IK in the same call follows
                its IK control.
            frame: The timeline frame (-1: the playhead's frame).
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            How many controls were keyed.
        """
        sequence = common.resolve(sequence)
        try:
            wanted = json.loads(values)
        except ValueError as error:
            raise ValueError("values is not valid JSON: %s" % error)
        if not isinstance(wanted, dict) or not wanted:
            raise ValueError('values must be a JSON object by control name, for example {"head_ctrl": {"rotation": [0, 10, 0]}}.')

        # What the controls give now, for the parts of a transform that were left out.
        common.start()
        current = {str(v.control): v for v in LIBRARY.get_control_values(sequence, [unreal.Name(c) for c in wanted], frame, role or "")}
        if not current:
            common.fail("Could not read the controls")

        switches = []
        others = []
        for name, entry in wanted.items():
            if not isinstance(entry, dict):
                raise ValueError("The value for %s must be an object, for example {\"location\": [0, 0, 100]}." % name)
            now = current[name]
            value = unreal.AnimBenchControlValue()
            value.control = unreal.Name(name)
            if now.type in common.NUMBER_TYPES:
                if "value" not in entry:
                    raise ValueError("%s is a %s control: give it a \"value\"." % (name, now.type))
                value.number = float(entry["value"])
                (switches if now.type in ("Bool", "Integer") else others).append(value)
            else:
                if not any(key in entry for key in ("location", "rotation", "scale")):
                    raise ValueError("%s is a %s control: give it location, rotation and/or scale." % (name, now.type))
                value.transform = common.dict_to_transform(entry, now.transform)
                others.append(value)

        common.start()
        keyed = LIBRARY.set_control_values(sequence, switches + others, frame, role or "")
        if keyed == 0:
            common.fail("Nothing was keyed")
        return keyed

    @toolset_registry.tool_call
    @staticmethod
    def key_pose(only_selected: bool = False, sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> int:
        """Keys the controls at the playhead with the values they have now (the toolbar's Key Pose).

        Args:
            only_selected: True to key only the selected controls.
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            How many controls were keyed.
        """
        sequence = common.resolve(sequence)
        common.start()
        keyed = LIBRARY.key_pose(sequence, only_selected, role or "")
        if keyed == 0:
            common.fail("Nothing was keyed")
        return keyed

    @toolset_registry.tool_call
    @staticmethod
    def get_keyed_frames(controls: list[str], sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> list[int]:
        """The frames that have rig keys.

        Args:
            controls: Control names. An empty list means any control.
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            Frame numbers, in order.
        """
        sequence = common.resolve(sequence)
        return list(LIBRARY.get_keyed_frames(sequence, [unreal.Name(c) for c in controls], role or ""))

    @toolset_registry.tool_call
    @staticmethod
    def remove_keys(frames: list[int], controls: list[str], sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> int:
        """Removes rig keys (one undo step).

        Args:
            frames: The frames to clear.
            controls: Control names. An empty list means every control.
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            How many keys (channel keys) were removed.
        """
        sequence = common.resolve(sequence)
        return LIBRARY.remove_keys(sequence, frames, [unreal.Name(c) for c in controls], role or "")

    @toolset_registry.tool_call
    @staticmethod
    def select_controls(controls: list[str], add: bool = False, sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> int:
        """Selects controls in the viewport, for tools that work on the selection (key_pose, copy_pose, tween_pose), or to show the
        user which controls you mean.

        Args:
            controls: Control names. An empty list with add False clears the selection.
            add: True to add to the selection.
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            How many of the controls the rig has.
        """
        sequence = common.resolve(sequence)
        return LIBRARY.select_controls(sequence, [unreal.Name(c) for c in controls], add, role or "")

    @toolset_registry.tool_call
    @staticmethod
    def copy_pose(only_selected: bool = False, sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> int:
        """Copies the pose at the playhead (the toolbar's Copy Pose), for paste_pose or the blend_to_copied_pose tween.

        Args:
            only_selected: True to copy only the selected controls.
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            How many controls were copied.
        """
        sequence = common.resolve(sequence)
        return LIBRARY.copy_pose(sequence, only_selected, role or "")

    @toolset_registry.tool_call
    @staticmethod
    def paste_pose(mirrored: bool = False, sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> bool:
        """Pastes the copied pose at the playhead and keys it.

        Args:
            mirrored: True to paste it mirrored (left and right swapped).
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).
        """
        sequence = common.resolve(sequence)
        common.start()
        if not LIBRARY.paste_pose(sequence, mirrored, role or ""):
            common.fail("Nothing was pasted (copy a pose first)")
        return True

    @toolset_registry.tool_call
    @staticmethod
    def mirror_pose(sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> bool:
        """Mirrors the whole pose at the playhead (left and right swapped) and keys it.

        Args:
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).
        """
        sequence = common.resolve(sequence)
        common.start()
        if not LIBRARY.mirror_pose(sequence, role or ""):
            common.fail("Could not mirror the pose")
        return True

    @toolset_registry.tool_call
    @staticmethod
    def tween_pose(tool: str, amount: float, sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> bool:
        """Blends the pose at the playhead with a tween tool and keys it (the toolbar's tween slider), on the selected controls or on
        every control when none is selected.

        Args:
            tool: tween (between the keys before and after: -1 the key before, 0 halfway, 1 the key after), blend_neighbor,
                push_pull (soften -1 / exaggerate 1), blend_ease, move_relative, smooth_rough, blend_to_copied_pose.
            amount: -1 to 1 (up to -2 / 2 overshoots).
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).
        """
        sequence = common.resolve(sequence)
        if tool not in _TWEEN_TOOLS:
            raise ValueError("tool must be one of: %s." % ", ".join(_TWEEN_TOOLS))
        common.start()
        if not LIBRARY.blend_pose(sequence, _TWEEN_TOOLS[tool], amount, role or ""):
            common.fail("Nothing to blend (it needs keys before and after the playhead, or a copied pose)")
        return True

    @toolset_registry.tool_call
    @staticmethod
    def match_controls_to_animation(animation: unreal.AnimSequenceBase, controls: list[str], whole_range: bool = True,
                                    sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> int:
        """Keys some controls to where another animation puts them (for example the arms from a punch over a walk), over the playback
        range or on the playhead's frame. The base animation stays.

        Args:
            animation: The animation to take the motion from.
            controls: Control names. An empty list means the selected controls.
            whole_range: True for every frame of the playback range, False for the playhead's frame only.
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            How many keys were set.
        """
        sequence = common.resolve(sequence)
        common.start()
        keyed = LIBRARY.match_selected_to_animation(sequence, animation, whole_range, [unreal.Name(c) for c in controls], role or "")
        if keyed == 0:
            common.fail("Nothing was keyed")
        return keyed


@unreal.uclass()
class AnimBenchGroupAndLibraryTools(unreal.ToolsetDefinition):
    """AnimBench: Control Groups and the Pose Library. Use when working with named groups of controls (Left Arm, Legs, Hands...:
    list them, see their controls, select them, make new ones or the starter groups) or with saved poses (list the library, apply a
    pose, save the pose at the playhead)."""

    @toolset_registry.tool_call
    @staticmethod
    def list_control_groups(sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> str:
        """The character's Control Groups and their controls.

        Args:
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            JSON object: group name to its control names. Empty when the rig has no groups yet (see create_starter_control_groups).
        """
        sequence = common.resolve(sequence)
        groups = {}
        for group in LIBRARY.get_control_groups(sequence, role or ""):
            groups[group] = [str(name) for name in LIBRARY.get_control_group_controls(sequence, group, role or "")]
        return common.to_json(groups)

    @toolset_registry.tool_call
    @staticmethod
    def select_control_group(group: str, add: bool = False, mirrored: bool = False, sequence: unreal.AnimBenchSequence | None = None,
                             role: str | None = None) -> int:
        """Selects a Control Group's controls.

        Args:
            group: The group's name.
            add: True to add them to the selection.
            mirrored: True to select the other side's controls instead (Left Arm -> the right arm's).
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            How many controls were selected.
        """
        sequence = common.resolve(sequence)
        common.start()
        count = LIBRARY.select_control_group(sequence, group, add, mirrored, False, role or "")
        if count < 0:
            common.fail("There is no group called %s" % group)
        return count

    @toolset_registry.tool_call
    @staticmethod
    def create_control_group(group: str, controls: list[str], sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> bool:
        """Makes a Control Group. Groups belong to the rig, so every sequence using it sees them.

        Args:
            group: The new group's name.
            controls: Control names. An empty list means the selected controls.
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).
        """
        sequence = common.resolve(sequence)
        common.start()
        if not LIBRARY.create_control_group(sequence, group, [unreal.Name(c) for c in controls], role or ""):
            common.fail("Could not make the group %s" % group)
        return True

    @toolset_registry.tool_call
    @staticmethod
    def create_starter_control_groups(sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> int:
        """Makes the common groups (Root, Torso, Legs, Head, Left/Right Arm, Left/Right Fingers, Hands, Left/Right Leg, Feet) from the
        rig's control names. Groups that exist already are kept.

        Args:
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            How many groups were made.
        """
        sequence = common.resolve(sequence)
        common.start()
        made = LIBRARY.create_starter_control_groups(sequence, role or "")
        if made < 0:
            common.fail("Could not make the starter groups")
        return made

    @toolset_registry.tool_call
    @staticmethod
    def delete_control_group(group: str, sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> bool:
        """Deletes a Control Group (the controls stay).

        Args:
            group: The group's name.
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).
        """
        sequence = common.resolve(sequence)
        common.start()
        if not LIBRARY.delete_control_group(sequence, group, role or ""):
            common.fail("Could not delete the group %s" % group)
        return True

    @toolset_registry.tool_call
    @staticmethod
    def list_library_poses(category: str | None = None) -> list[str]:
        """The poses saved in the Pose Library.

        Args:
            category: A category (a sub-folder such as Combat/Hits). Empty lists every pose.

        Returns:
            The poses' asset paths.
        """
        return list(LIBRARY.list_library_poses(category or ""))

    @toolset_registry.tool_call
    @staticmethod
    def apply_library_pose(pose: unreal.Object, mirrored: bool = False, sequence: unreal.AnimBenchSequence | None = None,
                           role: str | None = None) -> bool:
        """Applies a saved pose at the playhead and keys it.

        Args:
            pose: The pose asset (from list_library_poses).
            mirrored: True to apply it mirrored.
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).
        """
        sequence = common.resolve(sequence)
        common.start()
        if not LIBRARY.apply_library_pose(sequence, pose, mirrored, role or ""):
            common.fail("Could not apply %s" % pose.get_name())
        return True

    @toolset_registry.tool_call
    @staticmethod
    def save_pose_to_library(name: str, category: str | None = None, only_selected: bool = False, replace: bool = False,
                             sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> str:
        """Saves the pose at the playhead to the Pose Library.

        Args:
            name: The pose's name.
            category: A category (sub-folder), for example Combat/Hits. Empty for the library's top folder.
            only_selected: True to save only the selected controls.
            replace: True to replace a pose with the same name.
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            The saved pose's asset path.
        """
        sequence = common.resolve(sequence)
        common.start()
        pose = LIBRARY.save_pose_to_library(sequence, name, category or "", only_selected, replace, role or "")
        if pose is None:
            common.fail("Could not save the pose")
        return pose.get_path_name()


TOOLSET_CLASSES = [AnimBenchSequenceTools, AnimBenchPoseTools, AnimBenchGroupAndLibraryTools]
TOOLSET_NAMES = [cls.__name__ for cls in TOOLSET_CLASSES]
registration = Registration(TOOLSET_CLASSES)
