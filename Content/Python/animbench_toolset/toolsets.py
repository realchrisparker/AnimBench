# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).
"""AnimBench's tools for AI agents. Every tool reads or writes an AnimBench Sequence's Control Rig keys through AnimBenchEditorLibrary,
so whatever an agent does is a normal edit: undoable with Ctrl+Z, and the same as doing it by hand."""

import json
import math

import unreal

import toolset_registry
from toolset_registry.registration import Registration

from animbench_toolset import common, inbetween
from animbench_toolset.common import LIBRARY
from animbench_toolset.body import Body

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
    """AnimBench: make and set up character animations in the Unreal Editor. Start here for anything about AnimBench: what the user
    has open in AnimBench is list_open_sequences, and get_sequence_info describes it. Use when creating, opening or inspecting an AnimBench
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


_POSE_KEYS = {"frame", "controls", "copy_from", "relative_to", "between"}
_ENTRY_KEYS = {"move", "to", "turn", "value", "location", "rotation", "scale", "amount"}
_BODY_KEYS = {"move", "to", "turn"}


def _is_int(value):
    return isinstance(value, int) and not isinstance(value, bool)


def _is_number(value):
    return isinstance(value, (int, float)) and not isinstance(value, bool)


def _check_between(where, between):
    if not isinstance(between, dict) or set(between) != {"from", "to", "amount"}:
        raise ValueError('%s: between must be {"from": frame, "to": frame, "amount": 0 to 1}, got %r.' % (where, between))
    if not _is_int(between["from"]) or not _is_int(between["to"]):
        raise ValueError("%s: between's from and to must be whole-number frames." % where)
    if not _is_number(between["amount"]) or not -1.0 <= between["amount"] <= 2.0:
        raise ValueError("%s: between's amount must be a number from -1 to 2 (0: the from pose, 1: the to pose)." % where)


def _check_poses(poses, controls):
    """Raises on the first thing wrong with key_poses' poses, before anything is keyed."""
    for index, pose in enumerate(poses):
        where = "Pose %d" % index
        if not isinstance(pose, dict):
            raise ValueError("%s must be an object with frame and controls." % where)
        unknown = set(pose) - _POSE_KEYS
        if unknown:
            raise ValueError("%s has unknown keys %s (use frame, controls, copy_from, relative_to, between)." % (where, sorted(unknown)))
        if not _is_int(pose.get("frame")):
            raise ValueError("%s needs a whole-number frame." % where)
        where = "Pose at frame %d" % pose["frame"]
        for key in ("copy_from", "relative_to"):
            if key in pose and not _is_int(pose[key]):
                raise ValueError("%s: %s must be a whole-number frame." % (where, key))
        if "between" in pose:
            if "copy_from" in pose:
                raise ValueError("%s has both copy_from and between; give one." % where)
            _check_between(where, pose["between"])
        entries = pose.get("controls", {})
        if not isinstance(entries, dict):
            raise ValueError("%s: controls must be an object by control name." % where)
        if not entries and "copy_from" not in pose and "between" not in pose:
            raise ValueError("%s keys nothing: give controls, copy_from to repeat another frame's pose, or between for a breakdown." % where)
        for name, entry in entries.items():
            info = controls.get(name)
            if info is None:
                raise ValueError("%s: the rig has no control %s (get_character_frame and list_controls give the names)." % (where, name))
            if not info.keyable:
                raise ValueError("%s: %s cannot be keyed." % (where, name))
            if not isinstance(entry, dict) or not entry:
                raise ValueError('%s: %s needs an object, for example {"move": [0, 0, 10]}.' % (where, name))
            unknown = set(entry) - _ENTRY_KEYS
            if unknown:
                raise ValueError("%s: %s has unknown keys %s (use move, to, turn, value, amount)." % (where, name, sorted(unknown)))
            if "amount" in entry:
                if "between" not in pose:
                    raise ValueError("%s: %s has an amount, which needs the pose's between." % (where, name))
                if not _is_number(entry["amount"]) or not -1.0 <= entry["amount"] <= 2.0:
                    raise ValueError("%s: %s's amount must be a number from -1 to 2." % (where, name))
                if info.type in common.NUMBER_TYPES:
                    raise ValueError("%s: %s is a %s control: between blends transform controls only." % (where, name, info.type))
            if info.type in common.NUMBER_TYPES:
                if set(entry) != {"value"}:
                    raise ValueError('%s: %s is a %s control: give only "value".' % (where, name, info.type))
            else:
                if "value" in entry:
                    raise ValueError("%s: %s is a %s control: use move, to or turn, not value." % (where, name, info.type))
                if "move" in entry and "to" in entry:
                    raise ValueError("%s: %s has both move and to; give one." % (where, name))


def _check_inbetweens_layer(sequence, role, poses, types):
    """On an in-betweens layer, the key poses stay as the animator made them: refuses keys on them (and on switches)."""
    layer = inbetween.key_layer(sequence, role)
    key_poses = set(layer.key_poses) if layer is not None else set()
    if not key_poses:
        return
    for pose in poses:
        if pose["frame"] in key_poses:
            raise ValueError("Frame %d is one of the key poses %s fills between (%s): keying it there would change the animator's pose. "
                             "Key the frames between the key poses; to change a key pose itself, key on Base (set_layer Base "
                             "keys_go_here)." % (pose["frame"], layer.name, ", ".join(str(f) for f in sorted(key_poses))))
        for name, entry in pose.get("controls", {}).items():
            if types.get(name) in common.NUMBER_TYPES:
                raise ValueError("Frame %d: %s is a %s control; switches and number controls are keyed on Base, not on %s."
                                 % (pose["frame"], name, types[name], layer.name))
        if "copy_from" in pose and any(t in common.NUMBER_TYPES for t in types.values()):
            raise ValueError("Frame %d: copy_from keys every control, switches included; on %s use between instead (amount 0 or 1 "
                             "repeats one pose)." % (pose["frame"], layer.name))


def _copy_value(source):
    value = unreal.AnimBenchControlValue()
    value.control = source.control
    value.transform = source.transform
    value.number = source.number
    value.type = source.type
    return value


def _apply_body_terms(body, transform, entry):
    """A control's transform (in the mesh's space) after the entry's turn, to and move."""
    location = transform.translation
    rotation = transform.rotation
    if "turn" in entry:
        rotation = body.turn_quat(entry["turn"]) * rotation
    if "to" in entry:
        location = body.from_body(entry["to"], "to")
    if "move" in entry:
        location = location + body.from_body(entry["move"], "move")
    return unreal.Transform(location, rotation.rotator(), transform.scale3d)


def _key_one_pose(body, sequence, role, pose, types):
    frame = pose["frame"]
    copy_from = pose.get("copy_from")
    relative_to = pose.get("relative_to", copy_from if copy_from is not None else frame)
    entries = pose.get("controls", {})

    out = {}
    if copy_from is not None:
        common.start()
        copied = LIBRARY.get_control_values(sequence, [], copy_from, role)
        if not copied:
            common.fail("Could not read the pose at frame %d" % copy_from)
        for value in copied:
            out[str(value.control)] = _copy_value(value)

    blended = 0
    between = pose.get("between")
    if between is not None:
        # A breakdown: every transform control keyed between the two poses (a control's own amount if it has one), then the
        # controls' moves and turns start from there.
        common.start()
        poses = [{str(v.control): v for v in LIBRARY.get_control_values(sequence, [], f, role)} for f in (between["from"], between["to"])]
        if not poses[0] or not poses[1]:
            common.fail("Could not read the poses at frames %d and %d" % (between["from"], between["to"]))
        values = []
        for name, first in poses[0].items():
            if types.get(name) in common.NUMBER_TYPES or name not in poses[1]:
                continue
            amount = float(entries.get(name, {}).get("amount", between["amount"]))
            value = _copy_value(first)
            value.transform = inbetween.blend_transform(first.transform, poses[1][name].transform, amount)
            values.append(value)
        common.start()
        blended = LIBRARY.set_control_values(sequence, values, frame, role)
        if blended == 0:
            common.fail("Nothing was keyed at frame %d" % frame)
        entries = {name: entry for name, entry in entries.items() if set(entry) - {"amount"}}
        if not entries:
            return blended

    if entries:
        common.start()
        base = {str(v.control): v for v in LIBRARY.get_control_values(sequence, [unreal.Name(n) for n in entries], relative_to, role)}
        if len(base) != len(entries):
            common.fail("Could not read the controls at frame %d" % relative_to)
        parents_before = parents_after = {}
        if body.fk_rig and any(_BODY_KEYS & set(entry) for entry in entries.values()):
            # The Basic FK rig keys each bone relative to its parent: go through the parent bone's place to work in the body's space.
            parent_bones = sorted({p for p in (body.parents.get(body.control_bone(n)) for n in entries) if p})
            if parent_bones:
                parents_before = body.bones_at(relative_to, parent_bones)
                parents_after = parents_before if relative_to == frame else body.bones_at(frame, parent_bones)
        for name, entry in entries.items():
            now = base[name]
            value = _copy_value(now)
            if types[name] in common.NUMBER_TYPES:
                number = entry["value"]
                value.number = (1.0 if number else 0.0) if isinstance(number, bool) else float(number)
            else:
                transform = now.transform
                if {"location", "rotation", "scale"} & set(entry):
                    transform = common.dict_to_transform(entry, transform)
                if _BODY_KEYS & set(entry):
                    if body.fk_rig:
                        parent = body.parents.get(body.control_bone(name))
                        before = parents_before.get(parent, unreal.Transform())
                        after = parents_after.get(parent, unreal.Transform())
                        transform = _apply_body_terms(body, transform * before, entry) * after.inverse()
                    else:
                        transform = _apply_body_terms(body, transform, entry)
                value.transform = transform
            out[name] = value

    # Switches first, so a limb switched in this pose follows its own controls.
    ordered = [v for n, v in out.items() if types.get(n) in ("Bool", "Integer")] + \
              [v for n, v in out.items() if types.get(n) not in ("Bool", "Integer")]
    common.start()
    keyed = LIBRARY.set_control_values(sequence, ordered, frame, role)
    if keyed == 0:
        common.fail("Nothing was keyed at frame %d" % frame)
    return max(keyed, blended)


def _angle_between(a, b):
    length = a.length() * b.length()
    if length < 1e-6:
        return 0.0
    return math.degrees(math.acos(max(-1.0, min(1.0, a.dot(b) / length))))


def _describe_frame(body, bones, summary_only):
    """Where the body is at one frame, in body terms."""
    at = {key: bones[bone] for key, bone in body.landmarks.items() if bone in bones}
    rest = {key: body.rest[bone] for key, bone in body.landmarks.items()}
    out = {}
    if not summary_only:
        out["positions"] = {key: body.to_body(t.translation) for key, t in sorted(at.items())}

    feet = {}
    for side in "lr":
        lifts = [round(at[k].translation.z - rest[k].translation.z, 1) for k in ("ankle_" + side, "toes_" + side) if k in at]
        if lifts:
            feet[side] = {"lift": min(lifts), "heel_lift": lifts[0], "planted": min(lifts) < 2.0}
    out["feet"] = feet

    def facing(key):
        if key not in at:
            return None
        delta = at[key].rotation * rest[key].rotation.inversed()
        direction = delta.rotate_vector(body.forward)
        flat = unreal.Vector(direction.x, direction.y, 0.0)
        tip = round(math.degrees(math.asin(max(-1.0, min(1.0, -direction.dot(body.up))))), 1)
        return {"turned_left": body.yaw_of(flat) if flat.length() > 1e-3 else 0.0, "tipped_down": tip}

    out["facing"] = {key: facing(key) for key in ("pelvis", "chest", "head") if key in at}
    if "pelvis" in at and "chest" in at:
        spine = at["chest"].translation - at["pelvis"].translation
        f, l, u = spine.dot(body.forward), spine.dot(body.left), spine.dot(body.up)
        out["torso"] = {"bent_forward": round(math.degrees(math.atan2(f, u)), 1), "leaning_left": round(math.degrees(math.atan2(l, u)), 1)}

    limbs = {}
    for side in "lr":
        for name, (a, b, c) in (("elbow", ("shoulder", "elbow", "hand")), ("knee", ("hip", "knee", "ankle"))):
            keys = [k + "_" + side for k in (a, b, c)]
            if all(k in at for k in keys):
                angle = _angle_between(at[keys[0]].translation - at[keys[1]].translation, at[keys[2]].translation - at[keys[1]].translation)
                limbs["%s_%s_bend" % (name, side)] = round(180.0 - angle, 1)
        if "hand_" + side in at and "chest" in at:
            limbs["hand_%s_from_chest" % side] = body.to_body(at["hand_" + side].translation - at["chest"].translation)
    out["limbs"] = limbs

    if "pelvis" in at:
        support = [at["ankle_" + s].translation for s in "lr" if "ankle_" + s in at and feet.get(s, {}).get("planted")]
        if not support:
            support = [at["ankle_" + s].translation for s in "lr" if "ankle_" + s in at]
        if support:
            middle = unreal.Vector(sum(v.x for v in support) / len(support), sum(v.y for v in support) / len(support), 0.0)
            offset = body.to_body(at["pelvis"].translation - middle)
            out["balance"] = {"pelvis_over_feet": offset[:2], "pelvis_height": round(at["pelvis"].translation.z, 1),
                              "feet_planted": [s for s in "lr" if feet.get(s, {}).get("planted")]}
    return out


@unreal.uclass()
class AnimBenchMotionTools(unreal.ToolsetDefinition):
    """AnimBench: animate a character yourself, from a description, in body terms. Use when making a motion by keying poses over
    time (a jump, a wave, a punch, a bow, an idle, a walk or run cycle, a reaction...) and when checking what you made. Positions are
    [forward, left, up] in centimetres from the character's origin on the floor, in the character's own directions (its facing in
    its mesh's pose, the same at every frame). Turns are degrees: bend (the top tips forward), lean (the top tips to the character's
    left) and twist (turns to the character's left). Start with get_character_frame, key the motion with key_poses (many frames
    in one undo step), then check it with describe_pose. auto_pose places the hips, spine and head around where a hand or foot is
    (a reach, a pick-up). Read the AnimBench skill on animating from a description first: GetSkills in
    ToolsetRegistry.AgentSkillToolset with SkillPaths ["/AnimBench/Python/animbench_toolset/skills_PY.AnimBenchAnimateFromDescriptionSkill"]."""

    @toolset_registry.tool_call
    @staticmethod
    def get_character_frame(sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> str:
        """The character in body terms, for planning a motion: its axes in the rig's space, its standing pose (pelvis, chest, head,
        shoulders, elbows, hands, hips, knees, ankles, toes as [forward, left, up] cm), limb lengths, which rig controls move each body
        part, the controls that move the whole body, the IK/FK switches and their values now, the playback range and the frame rate.

        Args:
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            JSON.
        """
        sequence = common.resolve(sequence)
        body = Body(sequence, role or "")
        rest = {key: body.rest[bone].translation for key, bone in body.landmarks.items()}

        def length(a, b):
            return round((rest[a] - rest[b]).length(), 1) if a in rest and b in rest else None

        lengths = {
            "upper_arm": length("shoulder_l", "elbow_l"), "forearm": length("elbow_l", "hand_l"),
            "thigh": length("hip_l", "knee_l"), "shin": length("knee_l", "ankle_l"),
            "shoulder_width": length("shoulder_l", "shoulder_r"), "hip_width": length("hip_l", "hip_r"),
        }
        common.start()
        infos = [c for c in LIBRARY.get_rig_controls(sequence, role or "") if c.keyable]
        names = [str(c.name) for c in infos]
        switches = [str(c.name) for c in infos if c.type == "Bool"]
        switch_values = {}
        if switches:
            switch_values = {str(v.control): bool(v.number > 0.5)
                             for v in LIBRARY.get_control_values(sequence, [unreal.Name(n) for n in switches], -1, role or "")}
        whole_body = [n for n in names if any(t in n.lower() for t in ("body", "root", "global", "cog", "torso"))]
        start, end, fps = LIBRARY.get_playback_range(sequence) or (0, 0, 0.0)
        rig = LIBRARY.get_control_rig(sequence, role or "")
        return common.to_json({
            "axes_in_rig_space": {"forward": common.rounded([body.forward.x, body.forward.y, body.forward.z]),
                                  "left": common.rounded([body.left.x, body.left.y, body.left.z]), "up": [0.0, 0.0, 1.0]},
            "control_rig": common.asset_path(rig) or "Basic FK rig (one control per bone, keyed relative to its parent bone)",
            "standing_pose": {key: body.to_body(v) for key, v in sorted(rest.items())},
            "lengths_cm": {k: v for k, v in lengths.items() if v is not None},
            "body_part_controls": body.landmark_controls(names),
            "whole_body_controls": whole_body,
            "switches_now": switch_values,
            "playback_range": [start, end],
            "frame_rate": fps,
            "missing_body_parts": sorted(k for k in (["pelvis", "chest", "neck", "head"] + ["%s_%s" % (p, s)
                                         for p in ("shoulder", "elbow", "hand", "hip", "knee", "ankle", "toes") for s in "lr"])
                                         if k not in body.landmarks),
        })

    @toolset_registry.tool_call
    @staticmethod
    def key_poses(poses: str, sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> str:
        """Keys a run of poses, frame by frame, in body terms (one undo step). The whole call is checked before anything is keyed.

        Args:
            poses: JSON list of poses, keyed in the order given. Each pose: "frame" (timeline frame), "controls" (object by control
                name), and optionally "copy_from" (a frame: first key every control to its value there, to hold a pose or close a
                loop) and "relative_to" (a frame: move and turn start from the controls' values there; default: copy_from, else this
                frame as it is when this pose is reached, earlier poses of the call included). For a transform control give any of:
                "move" [forward, left, up] cm from where it is; "to" [forward, left, up] cm from the character's origin on the floor;
                "turn" {"bend", "lean", "twist"} degrees about its own pivot, in the character's directions. For a switch or other
                number control give "value". Example: [{"frame": 0, "copy_from": 0}, {"frame": 8, "controls": {"body_ctrl": {"move":
                [0, 0, -15]}, "spine_03_ctrl": {"turn": {"bend": 10}}}}, {"frame": 14, "controls": {"body_ctrl": {"move": [0, 0, 40]},
                "foot_l_ik_ctrl": {"move": [0, 0, 30]}}}]. For a breakdown give "between": {"from": frame, "to": frame, "amount":
                0 to 1}: every transform control is first keyed that far from the from pose to the to pose (0.5 halfway; below 1 favours
                from, above 0 favours to; beyond 0..1 overshoots), then its move and turn start from there; a control's own "amount"
                lets it lag or lead, for example {"frame": 14, "between": {"from": 10, "to": 20, "amount": 0.5}, "controls":
                {"hand_r_ik_ctrl": {"amount": 0.3, "move": [0, 0, 12]}}}. On an in-betweens layer (start_inbetweening) the key pose
                frames cannot be keyed: key the frames between them.
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            JSON: controls keyed per frame, and any frames outside the playback range.
        """
        sequence = common.resolve(sequence)
        try:
            wanted = json.loads(poses)
        except ValueError as error:
            raise ValueError("poses is not valid JSON: %s" % error)
        if isinstance(wanted, dict):
            wanted = [wanted]
        if not isinstance(wanted, list) or not wanted:
            raise ValueError('poses must be a JSON list of poses, for example [{"frame": 10, "controls": {"head_ctrl": {"turn": {"twist": 30}}}}].')
        common.start()
        controls = {str(c.name): c for c in LIBRARY.get_rig_controls(sequence, role or "")}
        if not controls:
            common.fail("The character has no Control Rig controls")
        _check_poses(wanted, controls)
        types = {name: info.type for name, info in controls.items()}
        _check_inbetweens_layer(sequence, role, wanted, types)
        body = Body(sequence, role or "")
        start, end, _ = LIBRARY.get_playback_range(sequence) or (0, 0, 0.0)

        keyed = []
        with unreal.ScopedEditorTransaction("AnimBench: Key Poses"):
            for pose in wanted:
                keyed.append({"frame": pose["frame"], "controls_keyed": _key_one_pose(body, sequence, role or "", pose, types)})
        outside = sorted({p["frame"] for p in wanted if not start <= p["frame"] <= end})
        result = {"keyed": keyed}
        if outside:
            result["outside_playback_range"] = {"frames": outside, "playback_range": [start, end],
                                                "hint": "set_playback_range or fit_playback_range to include them"}
        return common.to_json(result)

    @toolset_registry.tool_call
    @staticmethod
    def describe_pose(frames: list[int], summary_only: bool = False, sequence: unreal.AnimBenchSequence | None = None,
                      role: str | None = None) -> str:
        """Where the body is at frames, in body terms, to check a motion: body part positions [forward, left, up] cm; each foot's lift
        above where it stands at rest (0: flat on the floor, negative: through it) and whether it is planted; which way the pelvis,
        chest and head face (degrees turned left, tipped down); how far the torso bends and leans; elbow and knee bend (0: straight);
        the hands from the chest; and balance (the pelvis over the feet). With several frames it also reports feet that slide while
        planted, feet through the floor and the fastest body part. The playhead does not move.

        Args:
            frames: Timeline frames (at most 120). An empty list describes the playhead's frame.
            summary_only: True to leave out the body part positions.
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            JSON by frame, then "checks" when there are several frames.
        """
        sequence = common.resolve(sequence)
        frames = list(frames) or [LIBRARY.get_current_frame(sequence)]
        if len(frames) > 120:
            raise ValueError("Describe at most 120 frames at a time (for a long motion, every second or third frame is enough).")
        body = Body(sequence, role or "")
        wanted_bones = sorted(set(body.landmarks.values()))
        frames = sorted(set(int(f) for f in frames))
        at = {f: body.bones_at(f, wanted_bones) for f in frames}
        result = {"frames": {str(f): _describe_frame(body, at[f], summary_only) for f in frames}}
        if len(frames) > 1:
            _, _, fps = LIBRARY.get_playback_range(sequence) or (0, 0, 30.0)
            fps = fps or 30.0
            slides, through_floor, fastest = [], [], (0.0, None, None)
            for a, b in zip(frames, frames[1:]):
                feet_a, feet_b = result["frames"][str(a)]["feet"], result["frames"][str(b)]["feet"]
                for side in "lr":
                    key = "toes_" + side if "toes_" + side in body.landmarks else "ankle_" + side
                    if key not in body.landmarks or not feet_a.get(side, {}).get("planted") or not feet_b.get(side, {}).get("planted"):
                        continue
                    bone = body.landmarks[key]
                    move = at[b][bone].translation - at[a][bone].translation
                    slide = unreal.Vector(move.x, move.y, 0.0).length()
                    if slide > 1.0:
                        slides.append({"foot": side, "from": a, "to": b, "cm": round(slide, 1)})
                for key, bone in body.landmarks.items():
                    speed = (at[b][bone].translation - at[a][bone].translation).length() * fps / (b - a)
                    if speed > fastest[0]:
                        fastest = (speed, key, [a, b])
            for f in frames:
                for side, foot in result["frames"][str(f)]["feet"].items():
                    if foot["lift"] < -2.0:
                        through_floor.append({"frame": f, "foot": side, "cm": foot["lift"]})
            result["checks"] = {"planted_feet_sliding": slides, "feet_through_floor": through_floor,
                                "fastest": {"body_part": fastest[1], "frames": fastest[2], "cm_per_second": round(fastest[0])}}
        return common.to_json(result)

    @toolset_registry.tool_call
    @staticmethod
    def auto_pose(frame: int = -1, targets: str | None = None, keep: str | None = None, keep_balance: bool = True,
                  head: str = "follow_reach", look_at: str | None = None, sequence: unreal.AnimBenchSequence | None = None,
                  role: str | None = None) -> str:
        """Places the rest of the body to suit the hands and feet at one frame (Pose > Auto Pose): the hips, spine, clavicles, neck and
        head move so each hand reaches its target, the weight stays over the feet and the head follows the reach. Use it after you key
        where a hand or foot goes (a reach, a pick-up, a step), instead of working out the hips and spine yourself. Keyed on the
        Auto-pose layer, held at no change on the key poses before and after, so only this pose changes; one undo step. Without
        targets a hand reaches its IK control, and only while its arm is on IK (on CR_Mannequin_Body set arm_r_fk_ik_switch to 1);
        with a target the hand reaches it on IK or FK (an FK arm turns too). The feet stay where they are unless given a target.
        The playhead moves to frame.

        Args:
            frame: The timeline frame (-1: the playhead).
            targets: JSON object, body part to [forward, left, up] cm from the character's origin on the floor; parts are hand_l,
                hand_r, foot_l and foot_r. Example: {"hand_r": [45, -25, 15]}. Leave out to use where the IK controls are.
            keep: Controls that must not change, comma-separated ("spine_03_ctrl, head_ctrl").
            keep_balance: Keep the centre of mass over the feet on the floor.
            head: follow_reach (look at a far reach, else stay level), keep_level, look_at (at look_at) or free.
            look_at: With head look_at: JSON [forward, left, up] cm.
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            JSON: frame, layer, keyed_controls, misses_cm (how far each placed part still is from its target: more than 1 means out
            of reach), off_balance_cm (the centre of mass outside the feet; -1 with no foot on the floor) and message.
        """
        sequence = common.resolve(sequence)
        body = Body(sequence, role or "")
        settings = unreal.AnimBenchAutoPoseSettings()
        parts = []
        if targets:
            try:
                wanted = json.loads(targets)
            except ValueError as error:
                raise ValueError("targets is not valid JSON: %s" % error)
            if not isinstance(wanted, dict):
                raise ValueError('targets must be a JSON object, for example {"hand_r": [45, -25, 15]}.')
            for part, where in wanted.items():
                if part not in ("hand_l", "hand_r", "foot_l", "foot_r"):
                    raise ValueError("%r is not a part auto_pose can place: use hand_l, hand_r, foot_l or foot_r." % part)
                target = unreal.AnimBenchAutoPoseTarget()
                target.part = unreal.Name(part)
                target.location = body.from_body(where, "targets[%s]" % part)
                parts.append(target)
        settings.targets = parts
        settings.keep_controls = [unreal.Name(n) for n in _names(keep)]
        settings.keep_balance = bool(keep_balance)
        heads = {"follow_reach": unreal.AnimBenchAutoPoseHead.FOLLOW_REACH, "keep_level": unreal.AnimBenchAutoPoseHead.KEEP_LEVEL,
                 "look_at": unreal.AnimBenchAutoPoseHead.LOOK_AT, "free": unreal.AnimBenchAutoPoseHead.FREE}
        if head not in heads:
            raise ValueError("head must be one of %s, got %r." % (", ".join(heads), head))
        settings.head = heads[head]
        if head == "look_at":
            if not look_at:
                raise ValueError("head look_at needs look_at: [forward, left, up] cm.")
            try:
                point = json.loads(look_at) if isinstance(look_at, str) else look_at
            except ValueError as error:
                raise ValueError("look_at is not valid JSON: %s" % error)
            settings.look_at = body.from_body(point, "look_at")
        common.start()
        result = LIBRARY.auto_pose(sequence, settings, int(frame), role or "")
        if not result.done:
            LIBRARY.take_last_warning()  # the same reason as result.message
            raise RuntimeError("Auto Pose could not run: %s" % (result.message or "the Output Log says why"))
        return common.to_json({
            "frame": result.frame, "layer": "Auto-pose",
            "keyed_controls": [str(n) for n in result.keyed_controls],
            "misses_cm": {str(p): round(m, 1) for p, m in zip(result.parts, result.misses)},
            "off_balance_cm": round(result.off_balance, 1),
            "message": result.message,
        })


def _layers_json(sequence, role):
    layers = []
    for l in LIBRARY.get_layers(sequence, role or ""):
        info = {"index": l.index, "name": l.name, "on": l.on, "keys_go_here": l.keys_go_here, "keyed_frames": l.keyed_frames}
        if list(l.key_poses):
            info["key_poses"] = list(l.key_poses)
        layers.append(info)
    return layers


def _names(text):
    """A comma-separated list ("1, 3", "head_ctrl, neck_01_ctrl"). A string rather than a list parameter: the registry makes a list
    parameter required, even with a default."""
    if isinstance(text, (list, tuple)):
        return [str(t).strip() for t in text if str(t).strip()]
    return [t.strip() for t in str(text or "").split(",") if t.strip()]


def _layer_index(sequence, role, layer):
    """A layer given by index ("2", 2) or by name ("Variation 2", "Base")."""
    layers = LIBRARY.get_layers(sequence, role or "")
    text = str(layer).strip()
    if text.lstrip("-").isdigit():
        index = int(text)
        if 0 <= index < len(layers):
            return index
    for info in layers:
        if info.name.lower() == text.lower():
            return info.index
    raise ValueError("There is no layer %r. The layers are: %s." % (layer, ", ".join("%d %s" % (l.index, l.name) for l in layers)))


@unreal.uclass()
class AnimBenchLayerTools(unreal.ToolsetDefinition):
    """AnimBench: layers of rig keys and variations. Layer 0 (Base) is the animation's own keys; every other layer adds to it, so
    turning a layer off takes its change away without touching Base. New keys (key_pose, set_control_values, key_poses, the tween
    tools) go to one layer: keys_go_here. Use for: making variations of an animation (several slightly different takes of an idle or a
    hit reaction, each on its own layer, then export_layers), trying a change you can reject (add_layer, key on it, turn it off or
    remove it), and showing one take at a time (solo_layer). A layer is given by its index or its name."""

    @toolset_registry.tool_call
    @staticmethod
    def list_layers(sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> str:
        """The character's layers: Base first, each with its index, name, whether it is on, whether new keys go to it, and how many
        frames it keys.

        Args:
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            JSON list.
        """
        sequence = common.resolve(sequence)
        return common.to_json(_layers_json(sequence, role))

    @toolset_registry.tool_call
    @staticmethod
    def add_layer(name: str | None = None, sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> str:
        """Adds an empty layer on top; new keys go to it.

        Args:
            name: Its name (empty: Layer N).
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            JSON: the new layer's index and every layer.
        """
        sequence = common.resolve(sequence)
        common.start()
        index = LIBRARY.add_layer(sequence, name or "", role or "")
        if index < 0:
            common.fail("No layer was added")
        return common.to_json({"layer": index, "layers": _layers_json(sequence, role)})

    @toolset_registry.tool_call
    @staticmethod
    def set_layer(layer: str, on: bool | None = None, keys_go_here: bool | None = None, name: str | None = None,
                  sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> str:
        """Turns a layer on or off, makes new keys go to it, or renames it. Leave out what should not change.

        Args:
            layer: The layer's index or name (Base is 0; Base cannot be turned off or renamed).
            on: True to turn it on, False to turn it off (its keys stay; new keys go to Base if they went to it).
            keys_go_here: True to make new keys go to it (turns it on).
            name: A new name.
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            JSON: every layer.
        """
        sequence = common.resolve(sequence)
        index = _layer_index(sequence, role, layer)
        common.start()
        if name is not None and not LIBRARY.rename_layer(sequence, index, name, role or ""):
            common.fail("The layer was not renamed")
        if on is not None and not LIBRARY.set_layer_on(sequence, index, on, role or ""):
            common.fail("The layer was not turned %s" % ("on" if on else "off"))
        if keys_go_here and not LIBRARY.set_key_layer(sequence, index, role or ""):
            common.fail("Keys could not be sent to the layer")
        return common.to_json(_layers_json(sequence, role))

    @toolset_registry.tool_call
    @staticmethod
    def solo_layer(layer: str, sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> str:
        """Shows one layer alone on Base (every other layer off) and makes new keys go to it: how that take exports. Base (0) turns every
        layer off.

        Args:
            layer: The layer's index or name.
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            JSON: every layer.
        """
        sequence = common.resolve(sequence)
        index = _layer_index(sequence, role, layer)
        common.start()
        if not LIBRARY.solo_layer(sequence, index, role or ""):
            common.fail("The layer could not be shown alone")
        return common.to_json(_layers_json(sequence, role))

    @toolset_registry.tool_call
    @staticmethod
    def remove_layer(layer: str, sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> str:
        """Deletes a layer and its keys (not Base). Base does not change.

        Args:
            layer: The layer's index or name.
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            JSON: the layers left.
        """
        sequence = common.resolve(sequence)
        index = _layer_index(sequence, role, layer)
        common.start()
        if not LIBRARY.remove_layer(sequence, index, role or ""):
            common.fail("The layer was not deleted")
        return common.to_json(_layers_json(sequence, role))

    @toolset_registry.tool_call
    @staticmethod
    def make_variations(count: int = 3, timing: float = 1.5, amplitude: float = 0.15, drift: float = 2.0, keep_feet: bool = True,
                        keep_start_and_end: bool = True, key_every: int = 2, seed: int = 1, controls: str | None = None,
                        sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> str:
        """Makes variations of the animation (Base alone, over the playback range): each is the animation changed a little, on its own
        new layer named Variation N. Body parts move a little earlier or later (timing), a little more or less (amplitude) and turn
        slowly away and back (drift). The first new variation is shown alone. One undo step. For subtle takes of an idle keep the
        defaults; for clearly different takes raise timing to 3, amplitude to 0.3 and drift to 5. Check the result with describe_pose or
        get_control_values, change a variation by keying on its layer, and export them with export_layers.

        Args:
            count: How many variations (1 to 10).
            timing: Up to how many frames a body part moves earlier or later.
            amplitude: Up to how much bigger or smaller a movement is (0.15 = 15 %).
            drift: Up to how many degrees a body part turns away and back.
            keep_feet: Leave the feet (and on the Basic FK rig the legs) alone, so planted feet do not slide.
            keep_start_and_end: Start and end on the original pose (a looping animation loops instead).
            key_every: A key every this many frames.
            seed: The same seed gives the same variations; change it for others.
            controls: Only these controls, separated by commas (leave out: every transform control except whole-character ones and, with
                keep_feet, the feet).
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            JSON: the new layers' indices and every layer.
        """
        sequence = common.resolve(sequence)
        settings = unreal.AnimBenchVariationSettings()
        settings.count = int(count)
        settings.timing = float(timing)
        settings.amplitude = float(amplitude)
        settings.drift = float(drift)
        settings.keep_feet = bool(keep_feet)
        settings.keep_start_and_end = bool(keep_start_and_end)
        settings.key_every = int(key_every)
        settings.seed = int(seed)
        settings.controls = [unreal.Name(c) for c in _names(controls)]
        common.start()
        made = list(LIBRARY.make_variations(sequence, settings, role or ""))
        if not made:
            common.fail("No variation was made")
        return common.to_json({"new_layers": made, "layers": _layers_json(sequence, role)})

    @toolset_registry.tool_call
    @staticmethod
    def export_layers(package_name: str, layers: str | None = None, sequence: unreal.AnimBenchSequence | None = None,
                      role: str | None = None) -> list[str]:
        """Exports Base with each layer alone, one Animation Sequence per layer, named package_name_<layer name> (/Game/Anims/AS_Idle
        gives AS_Idle_Variation1, AS_Idle_Variation2...). The layers are put back as they were. The export checks run first.

        Args:
            package_name: For example /Game/Anims/AS_Idle.
            layers: The layers to export, by index or name, separated by commas ("1, 3" or "Variation 1, Variation 3"; leave out:
                every layer).
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            The exported assets' paths.
        """
        sequence = common.resolve(sequence)
        indices = [_layer_index(sequence, role, l) for l in _names(layers)]
        common.start()
        exported = LIBRARY.export_layers(sequence, package_name, indices, role or "")
        if not exported:
            common.fail("Nothing was exported")
        return [a.get_path_name() for a in exported]


@unreal.uclass()
class AnimBenchInbetweenTools(unreal.ToolsetDefinition):
    """AnimBench: in-between the animator's key poses. Use when the user has keyed the main poses of a motion and asks you to fill,
    in-between, smooth out or add breakdowns to the frames between them. start_inbetweening adds a layer held still on every key pose,
    so your keys (key_poses, with between for breakdowns) change only the frames between them and the user can turn the layer off or
    delete it; review_motion checks the result (paths in a straight line, everything moving at once, even spacing, pops, sliding feet,
    overstretched limbs). Read the AnimBench in-betweening skill first: GetSkills in ToolsetRegistry.AgentSkillToolset with SkillPaths
    ["/AnimBench/Python/animbench_toolset/skills_PY.AnimBenchInbetweenSkill"]."""

    @toolset_registry.tool_call
    @staticmethod
    def start_inbetweening(start: int = -1, end: int = -1, name: str | None = None, sequence: unreal.AnimBenchSequence | None = None,
                           role: str | None = None) -> str:
        """Adds a layer for in-betweening the key poses from start to end, held still on each key pose (the frames where a layer that
        is on has a key, and start and end), so what you key on it changes only the frames between them. New keys go to it. One undo
        step. Returns the key poses, the gaps between them and a review of the motion as it is now.

        Args:
            start: The first frame (-1 with end -1: the playback range).
            end: The last frame.
            name: The layer's name (leave out: In-betweens).
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            JSON: layer, name, key_poses, gaps ([from, to] pairs with frames between them), and review (as review_motion).
        """
        sequence = common.resolve(sequence)
        common.start()
        index = LIBRARY.start_inbetweening(sequence, int(start), int(end), name or "", role or "")
        if index < 0:
            common.fail("In-betweening could not start")
        layer = list(LIBRARY.get_layers(sequence, role or ""))[index]
        key_poses = list(layer.key_poses)
        body = Body(sequence, role or "")
        return common.to_json({
            "layer": index, "name": layer.name, "key_poses": key_poses,
            "gaps": [[a, b] for a, b in zip(key_poses, key_poses[1:]) if b - a >= 2],
            "review": inbetween.review(body, sequence, role or "", key_poses[0], key_poses[-1], key_poses),
        })

    @toolset_registry.tool_call
    @staticmethod
    def review_motion(start: int = -1, end: int = -1, sequence: unreal.AnimBenchSequence | None = None, role: str | None = None) -> str:
        """Reviews the motion from start to end, gap by gap between the key poses, for what in-betweens fix: for each gap, how far each
        body part travels, how far its path bows off a straight line (arc_cm), and when it is fastest; notes on paths in a straight
        line, everything moving fastest at the same frame (no overlap) and even spacing; and problems over the range: one-frame pops,
        planted feet sliding, feet through the floor and limbs stretched past their length. The playhead does not move.

        Args:
            start: The first frame (-1: the in-betweens layer's first key pose when keys go to one, else the playback range's start).
            end: The last frame (-1: likewise). At most 300 frames.
            sequence: The AnimBench Sequence. Leave out to use the one open in a tab.
            role: Which character (empty: the first).

        Returns:
            JSON: key_poses, gaps (moving body parts and notes), problems and a summary.
        """
        sequence = common.resolve(sequence)
        first, last = inbetween.review_range(sequence, role or "", int(start), int(end))
        key_poses = inbetween.key_poses_between(sequence, role or "", first, last)
        body = Body(sequence, role or "")
        return common.to_json(inbetween.review(body, sequence, role or "", first, last, key_poses))


TOOLSET_CLASSES = [AnimBenchSequenceTools, AnimBenchPoseTools, AnimBenchGroupAndLibraryTools, AnimBenchMotionTools, AnimBenchLayerTools,
                   AnimBenchInbetweenTools]
TOOLSET_NAMES = [cls.__name__ for cls in TOOLSET_CLASSES]
registration = Registration(TOOLSET_CLASSES)
