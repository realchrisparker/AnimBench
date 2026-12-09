# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).
"""AnimBench's agent skills: guidance an AI agent reads before it uses the toolsets. Importing this module registers them (it needs
Epic's Toolset Registry plugin)."""

import unreal

from toolset_registry.agent_skill import agent_skill

_ANIMATE_FROM_DESCRIPTION = """\
You are the animator. Make the motion yourself by keying poses with AnimBench's tools; nothing generates it for you.

1. Set up
- get_sequence_info tells you what is open. For a new motion, create_sequence with the character's mesh and a Control Rig made for
  animating: find_control_rigs (CR_Mannequin_Body for Unreal's mannequins), or create_control_rig for any other mesh. Do not
  animate a body on the Basic FK rig: it has no IK, so feet cannot stay planted.
- get_character_frame: the character's axes, standing pose, limb lengths, which controls move each body part, the controls that
  move the whole body, and the IK/FK switches. Work in its terms: [forward, left, up] cm from the character's origin on the floor.
- set_playback_range to the motion's length. Frames are at the frame rate (30 fps: 1 second = 30 frames).

2. Plan before keying
Write the beats with their frames, for example a 30 cm jump at 30 fps: 0 stand, 8 crouch (anticipation), 12 push-off, 20 apex,
27 land, 32 absorb, 42 settle. Real timing:
- Airtime of a jump: t = 2 * sqrt(2h / 980) seconds (h in cm). 30 cm: 0.5 s. The body's path in the air is a parabola: it is slow
  near the apex and fast near the floor, so put the apex key in the middle of the airtime and the takeoff and landing keys close
  to the floor.
- Anticipation before every big action (crouch before a jump, wind-up before a punch or throw), about a third of the action's time.
- Follow-through and overlap: the head, arms and hands arrive 2 to 4 frames after the body and overshoot a little before settling.
- Walk cycle at 30 fps: about 32 frames for two steps; contact, down (pelvis lowest), passing (pelvis highest), up. Arms swing
  opposite the legs. Run: about 20 frames, with frames where both feet are off the floor.
- Idle: small, slow and asymmetric (breathing about every 3 to 4 seconds; a weight shift every few seconds); loops.
- Shift the weight over the standing foot before lifting the other one.

3. Key
- Start with key_poses [{"frame": 0, "copy_from": 0}]: it keys every control where it is, so later keys do not drift the start.
- Key the beats with key_poses, a few frames apart (3 to 8 frames), not every frame: AnimBench in-betweens with smooth curves.
  One call can hold every beat; the whole call is one undo step.
- move is relative to where the control is at that frame (keys you made earlier in the call count), so think from the previous
  beat; give relative_to to start from another frame. to places a control at an exact spot. copy_from repeats a frame's pose
  (a hold, or the last frame of a loop).
- turn rotates a control about its own pivot in the character's directions. bend: what is above the pivot goes forward and what is
  below goes back (bow the head or chest with a positive bend; swing a hanging arm forward with a negative bend). lean: above goes
  to the character's left, below to its right (a hanging right arm goes out to the side with a positive lean, the left arm with a
  negative one). twist: the front turns to the character's left.
- On CR_Mannequin_Body: body_ctrl moves the pelvis and everything above it while the IK feet stay where they are (crouch: move
  body_ctrl down). foot_l_ik_ctrl / foot_r_ik_ctrl place the feet. The arms start on FK: turn upperarm_*_fk_ctrl,
  lowerarm_*_fk_ctrl and hand_*_fk_ctrl, or key arm_*_fk_ik_switch true and place hand_*_ik_ctrl with to or move (easier for
  reaching, pointing and contact). Spine, neck and head controls bend the torso and aim the head. Leave root_ctrl at the origin
  unless the user wants root motion; game animations usually stay in place.
- A planted foot must not move: do not key it while it is planted, or key it with the same to value.
- Keep joints human: knees and elbows bend one way and at most about 150 degrees; do not stretch a limb past its length.

4. Check, then fix
- describe_pose over the range (every 2 or 3 frames, summary_only for long motions). Look at planted_feet_sliding,
  feet_through_floor, balance (the pelvis should be over the feet when standing still), the bends, the facing, and whether each beat
  reads clearly. Fix with more key_poses calls, then check again. Ctrl+Z undoes a whole key_poses call.
- check_export before exporting.

5. Loops and mirrored cycles
- The last frame of a loop is a copy of the first ({"frame": last, "copy_from": first}).
- For a walk or run, key the first contact, then copy_pose at that frame, set_current_frame to half the cycle and paste_pose with
  mirrored true for the other foot's contact.

6. As a base layer
To give the user a motion to build on in another sequence: export_animation the finished motion (for example
/Game/Animations/AS_Jump), then in their sequence set_base_animation with that asset. Their keys then layer on top of it.

7. Layers and variations (AnimBenchLayerTools)
- Base is the animation's own keys. A layer adds on top of everything below it; turning it off removes its change. list_layers
  shows them and which one receives new keys (keys_go_here). Keying tools, key_poses included, key on that layer.
- To change a finished motion without touching its keys: add_layer, key the change on it, and the user can turn it off or delete it.
- Variations of a motion (three idles, two attacks): make_variations makes each one on its own layer, from the Base motion, with
  small changes in timing (frames), amplitude (how far each control moves from its average pose) and slow drift (degrees). Feet stay
  planted and the first and last frames stay the same unless told otherwise, so the variations blend with the original. Defaults
  are subtle; for clearly different variations raise timing to 3, amplitude to 0.3 and drift to 5. A different seed gives
  different variations.
- Look at one with solo_layer (that layer alone on Base). Refine one with set_layer keys_go_here and key_poses, or make one by hand:
  add_layer, then key the differences.
- export_layers writes one animation per layer (each layer alone on Base), named package_name_<layer name>.
"""


@agent_skill
class AnimBenchAnimateFromDescriptionSkill(unreal.AgentSkill):
    """AnimBench: how to animate a character yourself from a description (a jump, a wave, a punch, an idle, a walk cycle...) with
    AnimBench's toolsets: setting up, planning timing at the frame rate, keying beats in body terms with key_poses, checking with
    describe_pose, loops, and using the result as a base layer. Read before making or changing a motion."""

    instructions = _ANIMATE_FROM_DESCRIPTION


SKILL_CLASSES = [AnimBenchAnimateFromDescriptionSkill]
