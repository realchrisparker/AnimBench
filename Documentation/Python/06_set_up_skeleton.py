# AnimBench example 6: set up a Skeleton for a character: an upper body montage slot, virtual IK bones, and blend profiles copied
# from another skeleton (for example the one a bought animation pack came with).
#
# Every step is skipped when the skeleton already has it, so the script can run more than once.
# Run with Tools > Execute Python Script. Edit the settings below first.
#
# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

import unreal

SKELETON = "/Game/Characters/Hero/SK_Hero"
UPPER_BODY_SLOT, SLOT_GROUP = "UpperBody", "DefaultGroup"
# Virtual bones: (name without "VB ", parent bone, bone it follows). These are the IK bones many locomotion setups expect.
VIRTUAL_BONES = [
    ("ik_foot_l", "root", "foot_l"),
    ("ik_foot_r", "root", "foot_r"),
    ("ik_hand_gun", "root", "hand_r"),
]
COPY_BLEND_PROFILES_FROM = ""  # for example "/Game/AnimPack/Mannequin/SK_Mannequin"; empty to skip
SAVE = True

sk_lib = unreal.AnimBenchSkeletonLibrary
skeleton = unreal.load_asset(SKELETON)

slots = sk_lib.get_skeleton_slots(skeleton)
if UPPER_BODY_SLOT not in [str(s) for s in slots]:
    sk_lib.add_skeleton_slot(skeleton, UPPER_BODY_SLOT, SLOT_GROUP)

existing = [str(b.get_editor_property("name")) for b in sk_lib.get_virtual_bones(skeleton)]
for name, parent, follows in VIRTUAL_BONES:
    if "VB " + name not in existing:
        sk_lib.add_virtual_bone(skeleton, parent, follows, name)  # logs why if a bone is missing

if COPY_BLEND_PROFILES_FROM:
    sk_lib.copy_blend_profiles(unreal.load_asset(COPY_BLEND_PROFILES_FROM), skeleton)  # bones the skeleton lacks are listed in the log

unreal.log("Slots: %s" % dict((str(k), str(v)) for k, v in sk_lib.get_skeleton_slots(skeleton).items()))
unreal.log("Virtual bones: %s" % [str(b.get_editor_property("name")) for b in sk_lib.get_virtual_bones(skeleton)])
unreal.log("Blend profiles: %s" % [str(n) for n in sk_lib.get_blend_profile_names(skeleton)])
if SAVE:
    unreal.EditorAssetLibrary.save_loaded_asset(skeleton)
