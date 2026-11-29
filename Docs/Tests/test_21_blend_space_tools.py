# AnimBench test for issue #21 (Blend Space tools). Internal, not shipped.
#
# Run with Tools > Execute Python Script. It builds blend spaces in /Game/_AnimBenchTest/BlendSpace from the Mannequin's Unarmed walks
# and jogs (read only; nothing is saved), runs every check, shows the results in a dialog, and leaves BS_Locomotion open: hold Ctrl and
# move the preview point to see it blend. Delete /Game/_AnimBenchTest afterwards (don't save it).
#
# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import abtest  # noqa: E402

SHOW_DIALOG = True
ANIMS = "/Game/Characters/Mannequins/Anims/Unarmed"
FOLDER = abtest.fresh_folder("/Game/_AnimBenchTest/BlendSpace")
B = unreal.AnimBenchBlendSpaceLibrary
L = unreal.AnimBenchAnimSequenceLibrary
R = abtest.Results("AnimBench #21: Blend Space tools")
skeleton = unreal.load_asset("/Game/Characters/Mannequins/Meshes/SK_Mannequin")
idle = unreal.load_asset(ANIMS + "/MM_Idle")


def axes(bs, count=2):
    return [(str(p.get_editor_property("display_name")), round(p.get_editor_property("min"), 2), round(p.get_editor_property("max"), 2))
            for p in bs.get_editor_property("blend_parameters")[:count]]


def points(bs):
    return [(round(s.get_editor_property("sample_value").x, 1), round(s.get_editor_property("sample_value").y, 1)) for s in bs.get_editor_property("sample_data")]


bs = B.create_blend_space(FOLDER, "BS_Locomotion", skeleton, False)
R.check("Blend space created", bs is not None and bs.get_class().get_name() == "BlendSpace")
R.check("Same path again refused", B.create_blend_space(FOLDER, "BS_Locomotion", skeleton, False) is None)
R.check("Path without a leading / refused", B.create_blend_space("Game/NoSlash", "BS_X", skeleton, False) is None)

R.check("Direction axis set", B.set_blend_space_axis(bs, 0, "Direction", -180, 180, 8, False, True))
R.check("Speed axis set", B.set_blend_space_axis(bs, 1, "Speed", 0, 600, 4, False, False))
R.check("Max below Min refused", not B.set_blend_space_axis(bs, 1, "Speed", 10, 5, 4, False, False))
R.check("Axis 2 refused", not B.set_blend_space_axis(bs, 2, "Z", 0, 1, 4, False, False))
R.check("Axes read back", axes(bs) == [("Direction", -180.0, 180.0), ("Speed", 0.0, 600.0)], str(axes(bs)))

added = 0
for folder in ("Walk", "Jog"):
    for d in ("Fwd", "Fwd_Right", "Right", "Bwd_Right", "Bwd", "Bwd_Left", "Left", "Fwd_Left"):
        clip = unreal.load_asset("%s/%s/MF_Unarmed_%s_%s" % (ANIMS, folder, folder, d))
        velocity, speed, direction = L.get_anim_move_speed(clip)
        direction = round(direction / 45.0) * 45.0
        for x in ([-180.0, 180.0] if abs(direction) == 180.0 else [direction]):
            added += 1 if B.add_blend_space_sample(bs, clip, x, round(speed), 1.0) >= 0 else 0
added += 1 if B.add_blend_space_sample(bs, idle, 0, 0, 1.0) >= 0 else 0
R.check("19 samples placed (walks at 300, jogs at 600, idle at 0)", added == 19 and len(points(bs)) == 19)

R.check("Point outside the range refused", B.add_blend_space_sample(bs, idle, 0, 900, 1.0) == -1)
R.check("...and the axis was not widened", axes(bs)[1] == ("Speed", 0.0, 600.0), str(axes(bs)[1]))
R.check("Point already taken refused", B.add_blend_space_sample(bs, idle, 0, 0, 1.0) == -1)
ue4 = unreal.load_asset("/Engine/Tutorial/SubEditors/TutorialAssets/Character/Tutorial_Walk_Fwd")  # UE4 Mannequin, in engine content
if ue4:
    R.check("Clip on another skeleton refused", B.add_blend_space_sample(bs, ue4, 45, 100, 1.0) == -1)

before = points(bs)
R.check("Rescale Speed to 0..1200", B.rescale_blend_space_axis(bs, 1, 0, 1200))
R.check("Every sample doubled", sorted(points(bs)) == sorted((x, y * 2) for x, y in before))
abtest.undo()
R.check("Undo puts the axis and samples back", axes(bs)[1] == ("Speed", 0.0, 600.0) and sorted(points(bs)) == sorted(before))

R.check("Clear", B.clear_blend_space_samples(bs) and len(points(bs)) == 0)
abtest.undo()
R.check("Undo brings the 19 samples back", len(points(bs)) == 19)

one = B.create_blend_space(FOLDER, "BS_Order", skeleton, one_dimensional=True)
R.check("Blend Space 1D created", one is not None and one.get_class().get_name() == "BlendSpace1D")
R.check("Axis 1 refused on a 1D blend space", not B.set_blend_space_axis(one, 1, "Y", 0, 1, 4, False, False))
B.set_blend_space_axis(one, 0, "Speed", 0, 200, 4, False, False)
B.add_blend_space_sample(one, idle, 50)
B.add_blend_space_sample(one, unreal.load_asset(ANIMS + "/Walk/MF_Unarmed_Walk_Fwd"), 100)
B.rescale_blend_space_axis(one, 0, 0, 100)
R.check("Rescale moves a sample onto a place another one leaves (50, 100 -> 25, 50)", points(one) == [(25.0, 0.0), (50.0, 0.0)], str(points(one)))

R.check("No asset outside the test folder changed", not abtest.dirty_outside("/Game/_AnimBenchTest"), str(abtest.dirty_outside("/Game/_AnimBenchTest")))

unreal.get_editor_subsystem(unreal.AssetEditorSubsystem).open_editor_for_assets([bs])
bs = one = None
R.finish(SHOW_DIALOG, "BS_Locomotion is open: hold Ctrl and move the preview point.\n"
                      "Delete /Game/_AnimBenchTest when you are done (don't save it).")
