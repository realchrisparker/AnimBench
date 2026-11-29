# AnimBench test for issue #22 (Skeleton tools). Internal, not shipped.
#
# Run with Tools > Execute Python Script. It copies the UE5 Mannequin skeleton and the UE4 one (engine content) into /Game/_AnimBenchTest/Skeleton (nothing is
# saved, the originals are not touched), runs every check, shows the results in a dialog, and leaves the UE5 copy open so you can see
# the virtual bones (skeleton tree) and the slot (Window > Anim Slot Manager). Delete /Game/_AnimBenchTest afterwards (don't save it).
#
# Python cannot point a mesh at a copied skeleton, so the AnimBench part (Montage Slot list, no FK controls on VB bones) is a hand step:
# see the test comment on issue #22.
#
# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import abtest  # noqa: E402

SHOW_DIALOG = True
FOLDER = abtest.fresh_folder("/Game/_AnimBenchTest/Skeleton")
K = unreal.AnimBenchSkeletonLibrary
R = abtest.Results("AnimBench #22: Skeleton tools")
source = unreal.load_asset("/Game/Characters/Mannequins/Meshes/SK_Mannequin")
skel = abtest.copy("/Game/Characters/Mannequins/Meshes/SK_Mannequin", FOLDER, "SK_Test")
ue4 = abtest.copy("/Engine/Tutorial/SubEditors/TutorialAssets/Character/TutorialTPP_Skeleton", FOLDER, "SK_UE4Test")


def slots(s):
    return dict((str(k), str(v)) for k, v in K.get_skeleton_slots(s).items())


def vbs(s):
    return [(str(b.get_editor_property("name")), str(b.get_editor_property("source_bone")), str(b.get_editor_property("target_bone"))) for b in K.get_virtual_bones(s)]


# Slots
R.check("Slot TestUpper added in TestGroup", K.add_skeleton_slot(skel, "TestUpper", "TestGroup") and slots(skel).get("TestUpper") == "TestGroup")
R.check("Same slot, same group: True, no change", K.add_skeleton_slot(skel, "TestUpper", "TestGroup"))
R.check("Same slot, other group: refused", not K.add_skeleton_slot(skel, "TestUpper", "DefaultGroup") and slots(skel).get("TestUpper") == "TestGroup")
abtest.undo()
R.check("Undo removes the slot", "TestUpper" not in slots(skel))
K.add_skeleton_slot(skel, "TestUpper", "TestGroup")
R.check("It can be added again after undo", slots(skel).get("TestUpper") == "TestGroup")

# Virtual bones
R.check("VB weapon_target (root -> hand_r) added", K.add_virtual_bone(skel, "root", "hand_r", "weapon_target") and ("VB weapon_target", "root", "hand_r") in vbs(skel))
pose = unreal.AnimPoseExtensions.get_reference_pose(skel)
R.check("...and it is in the skeleton's reference pose", "VB weapon_target" in [str(b) for b in unreal.AnimPoseExtensions.get_bone_names(pose)])
R.check("Missing bone refused", not K.add_virtual_bone(skel, "root", "no_such_bone", "x"))
R.check("Same bone twice refused", not K.add_virtual_bone(skel, "hand_r", "hand_r", "x"))
R.check("Same name refused", not K.add_virtual_bone(skel, "root", "hand_l", "weapon_target"))
R.check("Same pair of bones refused", not K.add_virtual_bone(skel, "root", "hand_r", "other_name"))
R.check("A name with 'VB ' already on it is not doubled", K.add_virtual_bone(skel, "root", "foot_l", "VB ik_foot_test") and ("VB ik_foot_test", "root", "foot_l") in vbs(skel))
abtest.undo()
R.check("Undo removes the last one", ("VB ik_foot_test", "root", "foot_l") not in vbs(skel) and len(vbs(skel)) == 1)
for name, follows in (("ik_foot_l", "foot_l"), ("ik_foot_r", "foot_r"), ("ik_hand_l", "hand_l")):  # hand_r already has weapon_target
    K.add_virtual_bone(skel, "root", follows, name)
R.check("IK virtual bones added for you to look at", len(vbs(skel)) == 4, str([v[0] for v in vbs(skel)]))

# Blend profiles
names = [str(n) for n in K.get_blend_profile_names(source)]
R.check("SK_Mannequin has 5 blend profiles", len(names) == 5, str(names))
R.check("Same skeleton twice refused", K.copy_blend_profiles(skel, skel) == 0)
R.check("Source without profiles refused", K.copy_blend_profiles(ue4, skel) == 0)
R.check("5 profiles copied to the UE4 skeleton", K.copy_blend_profiles(source, ue4) == 5 and [str(n) for n in K.get_blend_profile_names(ue4)] == names)
all_ok = True
for name in names:
    mode_s, scales_s = K.get_blend_profile_bone_scales(source, name)
    mode_t, scales_t = K.get_blend_profile_bone_scales(ue4, name)
    same = mode_s == mode_t and all(abs(scales_t[b] - v) < 1e-6 for b, v in scales_s.items() if b in scales_t)
    R.note("%s: %s, %d of %d bones copied (the UE4 skeleton lacks the rest)" % (name, mode_t, len(scales_t), len(scales_s)))
    all_ok = all_ok and same
R.check("Modes and scales copied exactly", all_ok)
abtest.undo()
R.check("Undo removes the copied profiles", len(K.get_blend_profile_names(ue4)) == 0)

R.check("No asset outside the test folder changed", not abtest.dirty_outside("/Game/_AnimBenchTest"), str(abtest.dirty_outside("/Game/_AnimBenchTest")))

unreal.get_editor_subsystem(unreal.AssetEditorSubsystem).open_editor_for_assets([skel])
skel = ue4 = source = None
R.finish(SHOW_DIALOG, "SK_Test is open: the skeleton tree shows the VB bones under root; Window > Anim Slot Manager shows TestUpper.\n"
                      "Delete /Game/_AnimBenchTest when you are done (don't save it).")
