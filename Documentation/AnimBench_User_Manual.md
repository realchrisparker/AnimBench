# AnimBench User Manual

Version 1.0.0 · Unreal Engine 5.8 · Windows

AnimBench lets you pose and animate characters inside the Unreal Editor and save the result as an ordinary Animation Sequence. You work in a dedicated tab with your character, its Control Rig and a Sequencer timeline. No level, no Level Sequence and no actors in your map are involved.

## Contents

1. [Requirements](#1-requirements)
2. [Installing](#2-installing)
3. [Quick start](#3-quick-start)
4. [The AnimBench tab](#4-the-animbench-tab)
5. [Choosing the character and the Control Rig](#5-choosing-the-character-and-the-control-rig)
6. [Posing and keying](#6-posing-and-keying)
7. [Animating on top of an existing animation](#7-animating-on-top-of-an-existing-animation)
8. [Notifies, sync markers and montage sections](#8-notifies-sync-markers-and-montage-sections)
9. [Exporting to an Animation Sequence](#9-exporting-to-an-animation-sequence)
10. [Paired animations: two characters](#10-paired-animations-two-characters)
11. [Undo, saving and reopening](#11-undo-saving-and-reopening)
12. [Project settings](#12-project-settings)
13. [Python scripting](#13-python-scripting)
14. [Scripting tools: sequences, blend spaces and skeletons](#14-scripting-tools-sequences-blend-spaces-and-skeletons)
15. [Working with an AI agent (experimental)](#15-working-with-an-ai-agent-experimental)
16. [Packaging your game](#16-packaging-your-game)
17. [Troubleshooting](#17-troubleshooting)
18. [Known limitations](#18-known-limitations)

## 1. Requirements

- Unreal Engine 5.8 on Windows.
- A skeletal mesh to animate. Any skeleton works: humanoid or not, with or without a Control Rig of its own.
- The Control Rig and RigVM plugins. They ship with the engine and are turned on automatically when AnimBench is enabled.

## 2. Installing

**From Fab:** install AnimBench to your engine from the Epic Games Launcher or Fab, then open your project and turn it on in **Edit > Plugins** (search for "AnimBench"). Restart the editor when asked.

**From a zip:** unzip it so that the `AnimBench` folder sits in your project's `Plugins` folder (`YourProject/Plugins/AnimBench/AnimBench.uplugin`), then open the project. If the plugin is not on yet, turn it on in **Edit > Plugins**.

AnimBench is an editor tool. It adds nothing to your packaged game (see [Packaging your game](#16-packaging-your-game)).

## 3. Quick start

1. In the Content Browser, click **Add > Animation > AnimBench Sequence** and name the new asset.
2. Double-click it. The AnimBench tab opens.
3. In the **Details** panel, pick your character's skeletal mesh as the **Preview Mesh**. The character appears in the viewport.
4. Optionally pick a **Control Rig** made for that character (see [section 5](#5-choosing-the-character-and-the-control-rig)). Without one, AnimBench gives you a basic FK rig with one control per bone, which works on any skeleton.
5. Click a control in the viewport and drag its gizmo. Auto-key is on, so the change is keyed at the current frame.
6. Move the playhead to another frame and pose again. Scrub the timeline to see the motion.
7. Click **Export** in the toolbar and choose where to save the Animation Sequence.
8. Save the AnimBench Sequence too (Ctrl+S), so you can come back and change the animation later.

## 4. The AnimBench tab

![The AnimBench tab: the viewport over the timeline on the left, Details over the Pose Library on the right. Manny waves on CR_Mannequin_Body keys, layered over the MM_Idle animation.](Images/AnimBench_Tab.jpg)

*The viewport and the timeline on the left; Details and the Pose Library on the right. Here Manny waves: keys on CR_Mannequin_Body, layered over the MM_Idle animation.*

- **Viewport:** the character with its Control Rig controls. The camera works as in other editor viewports (see [Posing and keying](#6-posing-and-keying)).
- **Details:** the Preview Mesh and the Control Rig, the playback range, and the export settings. **Preview Scene Settings** opens as a tab beside it (see [Viewport and preview settings](#viewport-and-preview-settings)).
- **Pose Library:** saved poses to reuse (see [Pose Library](#pose-library)).
- **Control Groups:** a tab beside the Pose Library. Named groups of controls (Left Arm, Fingers...) that you select with one click (see [Control Groups](#control-groups)).
- **Timeline:** a full Sequencer. The character has a Control Rig track, and you can add an Animation track or a Transform track to it. Sequencer's curve editor, key menus and playback controls all work as usual.

After Save and Browse, the toolbar has these AnimBench tools, in groups separated by a line:

- **Output:** **Export** bakes the animation into an Animation Sequence asset.
- **Source animation:** **Base Animation** picks an existing animation to build on (see [Animating on top of an existing animation](#7-animating-on-top-of-an-existing-animation)).
- **Timing:** the **Timing** menu adds foot sync markers and footstep notifies, and measures how fast the animation travels (see [The Timing menu](#the-timing-menu)).
- **Posing and keying:** **Key Pose** keys the rig's pose at the playhead (see [Posing and keying](#6-posing-and-keying)); **Pose** copies, pastes and mirrors poses. With a second character, the **character picker** (which character the tools act on) and **Match** come first (see [Paired animations](#10-paired-animations-two-characters)).
- **In-betweens:** **Tween** and its slider make in-between poses from the keys around the playhead.
- **View:** **Frame Character** points the camera at the character; **Onion Skin** shows ghosts of the character on nearby frames, and the paths of the selected controls.

**Playback** (Details panel): the **Playback Range** is the frames Export bakes, the same as the timeline's green and red markers; the line under it gives its length. **Fit to Clips** sets it to the animation clips, **Fit to Keys** from the first key to the last. **Loop Playback** makes the timeline play the range over and over (only the preview; whether the exported animation loops is **Export > Loop**).

### Viewport and preview settings

The viewport toolbar is the one Unreal's asset editors have: move / rotate / scale and snapping on the left; on the right the **camera** menu (Perspective and the orthographic views, field of view, camera speed), the **view mode** (Lit, Unlit, Wireframe...), **Show** flags, performance, and the **Preview Scene** menu. None of these settings change your keys or the exported animation.

**Preview Scene** menu (the last icon on the viewport toolbar):

- **Preview scene profiles:** the lighting, sky and floor presets of Unreal's asset viewers (Epic Headquarters, Grey Wireframe, Grey Ambient, and any you make).
- **Background**, **Floor** and **Post Processing** turn those parts of the scene on and off (shortcuts I, O and P with the viewport focused).
- **Floor Height** moves the floor up or down (cm), for characters whose feet are not at the origin. It is saved with the AnimBench Sequence; the skeletal mesh is not changed.
- **Preview Scene Settings...** opens Unreal's Preview Scene Settings panel as a tab beside Details: light strength and colour, the sky picture, the background colour (with Background off), the floor mesh and material, and post processing. **Add Profile** makes your own profile.
- Hold **K** and drag in the viewport to turn the sky, or hold **L** and drag to turn the light.

Profiles are Unreal's own and shared with the other asset editors (the Skeletal Mesh, Animation and Static Mesh editors). Changing one changes it there too, and the shared profiles are saved in your project's `Config/DefaultEditor.ini`.

**Camera** menu (Perspective), AnimBench section:

- **Follow:** **Off** (the camera stays where you put it), **Character** (moves with the middle of the character), **Root** (moves with the root bone, at the height of the character's middle) or **Bone** (pick any bone from a searchable list). The camera keeps its angle and distance, so a character that travels, or a hand you are working on, stays in view. Orbiting (Alt + drag) still works. Kept per user.
- **Save Camera as Default:** this AnimBench Sequence opens with the current view (Perspective only). **Clear Default Camera** goes back to framing the character when it opens. The view is saved with the asset.

**Show** menu, AnimBench section:

- **Reference Pose:** a light grey, see-through copy of the character in its reference pose (the pose the mesh was modelled in), to compare against. The animation keeps playing and stays editable. Like the onion skin, it is left out of pose thumbnails. Kept per user.

## 5. Choosing the character and the Control Rig

### Preview Mesh

Any skeletal mesh can be the Preview Mesh. You can change it at any time:

- **A mesh on the same skeleton** (for example another outfit of the same character) is swapped in place. Keys and animation clips stay.
- **A mesh on a different skeleton** needs a different rig. The Control Rig track is rebuilt for the new skeleton, which removes its keys, and animation clips made for the old skeleton are removed. AnimBench asks before it removes anything, and the change can be undone.

When the asset has no Preview Mesh yet, or the mesh cannot be loaded, the viewport says so.

### Control Rig

Click the **Control Rig** row in the Details panel to open the rig picker:

- **Works on any skeleton:** the **Basic FK rig**. It builds one control per bone from the mesh's own skeleton.
- **Made for <skeleton>:** Control Rigs in your project that were made for the Preview Mesh's skeleton. Pick one of these when it exists. For example, the UE5 Mannequin comes with `CR_Mannequin_Body`.
- **Rigs made for other skeletons:** everything else. A rig made for another skeleton can still work when the bone names match.

Both kinds of Control Rig work: Control Rig Blueprints, and the Control Rig assets that Unreal 5.8 creates by default.

AnimBench checks that the rig fits the mesh. A rig fits when it has at least 60% of the mesh's bones. If it does not, AnimBench asks whether to use it anyway; its controls for bones the mesh lacks then do nothing. If you say no, the Basic FK rig is used.

Two kinds of rig cannot be used, and AnimBench falls back to the Basic FK rig with a message:

- **Rig modules**, which are parts for building modular rigs, not rigs to pose with.
- **Rigs without a Backwards Solve event.** AnimBench always uses the rig as a layer, and a layer needs it.

Changing the rig replaces the Control Rig track, so its keys are removed. AnimBench asks first, and the change can be undone.

### Creating a Control Rig

When no rig is made for your character's skeleton (a bought character, an enemy, anything that came without a rig), AnimBench can make one. Use any of these:

- **Details panel:** click **Create Control Rig** on the line under the Control Rig row. The line shows while the Basic FK rig is used and no rig is made for the skeleton.
- **Rig picker:** choose **Create Control Rig for <skeleton>...**.
- **Content Browser:** right-click a Skeleton or a Skeletal Mesh > **AnimBench > Create Control Rig...**.

A Save dialog asks where to put it. The default is `CR_<name>` next to the skeleton, without the `SK_` (SK_Mannequin gives `CR_Mannequin`). Picking an existing Control Rig rebuilds it in place, so assets that use it keep their reference. The rig is created and compiled but not saved: save it with **File > Save All**. Made from the Details panel, the character then uses it; AnimBench asks first when the rig track has keys.

What the rig has:

The controls are the ones of the Unreal mannequin's own rig (`CR_Mannequin_Body`): the same names, shapes, colors and places, sized to your character. Left side blue, right side red, middle yellow and orange.

- **The whole character:**
  - `global_ctrl` (the hexagon on the ground) moves everything.
  - `root_ctrl` (the arrow) moves the root bone only.
  - `body_offset_ctrl` (the square) moves the body over the root.
- **Body:**
  - `body_ctrl` moves the hips and back together. `hips_ctrl` turns the hips and leaves the back where it is.
  - `spine_01_ctrl` and up bend the back. With `spine_fk_ik_switch` on (under `hips_ctrl`), `chest_ctrl` and two tangent controls bend it as a curve instead.
  - The neck and head work the same way, with `neck_fk_ik_switch` and `head_ik_ctrl`.
- **Arms and legs:** FK controls (`upperarm_l_fk_ctrl`, `calf_r_fk_ctrl`...), an IK target (`hand_l_ik_ctrl`, `foot_l_ik_ctrl`) and a pole for the elbow or knee (`arm_l_pv_ik_ctrl`, `leg_l_pv_ik_ctrl`).
  - The switches are under `global_ctrl`: `arm_l_fk_ik_switch`, `leg_l_fk_ik_switch` and the same for the right. On is IK. **Legs start on IK, arms on FK.** Only the controls in use show.
  - **Stretch** (under the IK target) lets the limb get longer to reach its target. **Softness** (0 to 2) eases it out before it is straight.
  - **local** (under the upper arm's FK control) makes the arm turn with the shoulder. The head has one too, on from the start: off, the head keeps its angle when the neck turns.
- **Feet:** turn `foot_roll_l_ctrl` about its Z to roll a planted foot: back over the heel one way, up over the ball and then the toe tip the other way. `heel_l_ctrl`, `tip_l_ctrl` and `foot_bk1_l_ctrl` turn the foot about the heel, toe tip and ball by hand; `ball_l_ik_ctrl` turns the toes.
- **Fingers, toes and everything else the mesh skins** (a tail, hair, a jaw): an FK control per bone, named `<bone>_ctrl`. Helper bones (the same ones the Basic FK rig hides, see below) get none.
- **ShowBodyControls** (under `global_ctrl`) hides all other controls.
- **A Construction Event**, which puts the controls on the bones of the mesh the rig is used with. A rig made for one character fits the others on its skeleton (made for Manny, it fits Quinn).
- **Control Groups:** the starter groups (Left Arm, Right Leg, Left Fingers and so on) for the new rig, ready in the Control Groups panel (see [Control Groups](#control-groups)).
- **A Forward Solve and a Backwards Solve**, so it works as AnimBench's layer. With no keys, the animation underneath comes through exactly, IK limbs included.
- **Only Epic's own nodes.** The rig works without AnimBench: open it in the Control Rig editor to change or add to it, or use it in a Level Sequence.

AnimBench finds the body by bone names: hands and feet (`hand_l`, `LeftHand`, `foot_r`, `R_Foot` and similar) and the two bones above each, the pelvis or hips, the spine, neck and head. What it does not find gets plain FK controls; the message after Create says which limbs got IK.

**Rigs made before this version** had other control names (`pelvis_ctrl`, `calf_l_pole_ctrl`, `leg_l_fk`...). They keep working as they are. Rebuilding one in place gives it the new controls, so keys on controls whose names changed are lost: make a new rig instead if you still need them.

### Helper controls (Basic FK rig)

Many skeletons have bones that are not meant to be posed by hand: IK targets, twist bones, weapon and attach points. On the Basic FK rig their controls clutter the viewport and the timeline, so AnimBench hides them. A hidden control is also switched off: its bone follows the animation underneath, and it cannot be keyed.

- To show them, tick **Show Helper Controls** in the Details panel (it appears while the Basic FK rig is used). Untick it to hide them again. Either way it is one undoable step, and keys you made on helper controls come back when they are shown.
- A bone is a helper when its name matches **Project Settings > Plugins > AnimBench > Helper Bone Patterns**, or when the Preview Mesh does not skin it (no vertex is weighted to it, as with weapon, prop and attach bones), whatever its name (see [section 12](#12-project-settings)). Posing an unskinned bone changes nothing you can see on that mesh.
- A bone is only treated as a helper when every bone below it is one too, so a helper bone with posable children (for example an unskinned root, or a face attach bone) stays visible.
- For example, Paragon's TwinBlast hides 90 of its 204 bone controls: 33 by name and 57 unskinned (its ultimate-weapon bones, collar flaps and dog tag). A line from a visible bone to its first hidden child is still drawn by Unreal's FK display.

Rigs made for a character are not affected; they have their own designed controls.

### Preview attachments (weapons and props)

To animate with a weapon or prop in view, attach it to the character in the **Preview Attachments** section of the Details panel. Attachments are only for the view: they are not keyed or exported, and the skeleton and mesh are not changed. They follow their socket or bone as the animation plays and as you pose, and they are left out of pose thumbnails.

- Click **+** to add an entry, then pick the **Mesh** (a static or skeletal mesh) and **Attach To**: the mesh's sockets are listed first, then every bone. **Location**, **Rotation** and **Scale** move it from there (in the socket's or bone's own space); untick **Visible** to hide it without removing it. The entries are saved with the AnimBench Sequence and can be undone.
- **Show Skeleton Preview Assets** (on by default) also shows what was attached in Unreal's Skeleton editor (right-click a bone or socket > **Add Preview Asset**), on the skeleton or on the mesh. Set it up there once and every AnimBench Sequence for that character shows it.
- **Edit Sockets...** opens the Skeleton editor for the character's skeleton. Add a socket there (right-click a bone > **Add Socket**) and place it with the gizmo; it then appears in **Attach To**.

## 6. Posing and keying

**Selecting controls**

- Click a control to select it.
- Shift+click adds a control to the selection; Ctrl+click toggles one.
- **Box select:** press the left mouse button on empty space (not on a control or the gizmo) and drag. The controls inside the box are selected. Hold Shift to add them to the current selection. Clicking empty space clears the selection.
- Selecting a control also selects its row in the timeline, and the other way round.
- **Control Groups** select a whole arm, a hand or both legs with one click (see [Control Groups](#control-groups)).

**Moving controls:** drag the gizmo. Switch between move, rotate and scale with the buttons at the top left of the viewport. While auto-key is on (the default), every change is keyed at the playhead.

**Camera**

- Alt + left drag: orbit.
- Right drag: look around (and fly with W, A, S, D while held).
- Middle drag: pan.
- Mouse wheel: zoom.
- **Frame Character** (toolbar): point the camera at the character again.
- **Follow** and **Save Camera as Default** (the viewport's **Perspective** menu): see [Viewport and preview settings](#viewport-and-preview-settings).
- **Orthographic views** (the viewport's **Perspective** menu): the character stands at the origin facing +Y, the way skeletal meshes are modelled, as in Unreal's own animation and Control Rig editors. The view names are world directions, so **Left** shows the character's front, **Right** its back, and **Front** and **Back** its sides. (The mesh is not turned to face +X as in a level: Epic's Control Rig controls are only drawn in the right place on an unturned mesh outside the level editor.)

A left drag without Alt is a box select, not a camera move, as in Epic's Control Rig editor. You can turn this off with Epic's Control Rig Editor setting **Left Mouse Drag Does Marquee** (search for it in **Edit > Editor Preferences**).

**Key Pose** (toolbar): keys the Control Rig at the playhead with the pose it has now, so the pose is held there. With controls selected it keys only those, and the button reads **Key Selected (N)**; with none selected it keys every control. Use it to block out key poses, or to lock a pose before you change the frames around it. It is one undo step.

**Pose** (toolbar):

- **Copy Pose** copies the pose at the playhead: of the selected controls, or of every control when none is selected.
- **Paste Pose** pastes it at the playhead and keys it, so a pose can be repeated on another frame (a hold, a cycle's last frame).
- **Paste Pose Mirrored** pastes it onto the other side: a left arm's pose goes onto the right arm, and the other way round. Copy one side, paste mirrored, and the character is symmetric.
- **Mirror Pose** mirrors the whole pose at the playhead (left onto right and right onto left) and keys it.

Each paste is one undo step. Left and right are matched by name, with the rules in **Project Settings > Engine > Animation > Mirroring** (`_l` and `_r`, `Left` and `Right`, and similar). Mirroring assumes the character's reference pose is symmetric, as it is for most characters. With the Basic FK rig, poses are pasted and mirrored as the character looks, so the animation underneath is included.

### Auto Pose

Place a hand or a foot, and **Pose > Auto Pose** places the rest of the body to suit it. For a pick-up, put the hand's IK control on the object, and the hips go back and down, the spine bends, the clavicle reaches and the head looks at the hand. The feet stay where they are and the weight stays over them.

- **What moves:** the hips, the spine, the pelvis, the clavicles, the neck and the head, and FK legs to keep their feet in place. It moves each part about as much as a person would: the hips and spine share the bend, and the clavicle helps only near the end of the reach.
- **What it aims for:** each hand reaches its IK control. On CR_Mannequin_Body the arms start on FK, so switch the arm to IK first (`arm_r_fk_ik_switch`); a hand on FK is left alone. It also keeps the centre of mass over the feet on the floor. The head follows a long reach and otherwise stays level.
- **Selected controls stay as they are.** Select the chest to keep it upright and let the hips do the work, or select the head to keep its look.
- **The result is keyed on a layer named Auto-pose,** at the playhead. The layer is held at no change on the key poses before and after, so only this pose changes and it blends in and out with the frames around it. Turn the layer off to compare, or delete it to reject the change. New keys still go where they went before. Running it again, on this frame or another, keys the same layer.
- **It is one undo step.** If a hand is out of reach, or the weight cannot stay over the feet, a message says how far off it is.

**Auto Pose After Dragging** (in the same menu) runs Auto Pose each time you finish dragging a hand or foot IK control in the viewport. Drag the hand, and the body follows when you let go. It is a separate undo step: Ctrl+Z once takes the body back, and twice takes the drag back too. Dragging any other control does nothing extra. The setting is kept per user.

It works on any rig. It finds the pelvis, spine, arms and legs by their bone names, then moves each control a little to see what it does, so control names don't matter. No model is involved and nothing leaves your machine.

### Control Groups

A Control Group is a named set of controls, for example **Left Arm**, **Fingers R** or **Legs and Pelvis**. Click it and its controls are selected. Then Key Selected, the tween slider, Copy Pose, Match and Match Selected to Animation work on that part of the body, without picking controls one by one in the viewport.

The **Control Groups** panel is a tab beside the Pose Library. Each group is a colored button with its name and how many controls it has (hover over it to see them).

- **Click:** select the group's controls (the old selection is replaced).
- **Shift+click:** add them to the selection, for example Left Leg then Shift+click Right Leg for both legs.
- **Ctrl+click:** take them out of the selection.
- **Alt+click:** select the other side's controls (right for left, left for right). Left and right are matched by name, with the same rules as Paste Pose Mirrored.
- **New Group:** makes a group of the selected controls. It asks for a name.
- **Starter Groups:** makes the usual groups for the character's rig in one click:
  - **Root**, **Torso** and **Head**;
  - **Left Arm** and **Right Arm**;
  - **Left Fingers** and **Right Fingers**, and **Hands**: both hands' fingers;
  - **Left Leg** and **Right Leg**, **Legs**: both legs from the thigh down (the lower body, below Torso), and **Feet**: both feet (foot, heel, ankle, ball and toe controls, without the thighs, calves and knees).

  Hands, Legs and Feet share their controls with the one-side groups, so for example a foot control is in Left Leg, Legs and Feet.

  The groups come from the rig's control names. AnimBench looks for body-part words such as thigh, calf, foot, upperarm, hand, index, spine and neck, and for the side (`_l`/`_r`, `Left`/`Right`). This works with the Basic FK rig, `CR_Mannequin_Body`, MetaHuman rigs, rigs made by Create Control Rig, and Mixamo-style names. Groups that already exist by name are kept as they are, so clicking it again is safe. Create Control Rig makes these groups for its new rig by itself.

Right-click a group for more:

- **Select**, **Add to Selection**, **Remove from Selection** and **Select Mirrored**: the same as the clicks above.
- **Key Group:** keys the group's controls at the playhead with the pose they have now. The selection stays as it is.
- **Add Selected Controls** / **Remove Selected Controls:** change which controls the group has.
- **Create Mirrored Group:** makes the group for the other side. Left Arm makes Right Arm with the right side's controls; Fist_L makes Fist_R.
- **Rename**, **Color** and **Delete**.
- **Show Asset in Content Browser.**

**Where groups are kept.** Groups belong to the rig, not to one AnimBench Sequence. Each rig has one **AnimBench Control Groups** asset, which every sequence that uses the rig shares. That means groups made once for `CR_Mannequin_Body` are there in every sequence that uses it, and you can share them with your team through source control. The asset is made the first time you make a group for a rig:

- It goes in **Project Settings > Plugins > AnimBench > Control Groups Folder** (`/Game/AnimBench/ControlGroups` by default).
- It is named `CG_<rig>`. `CR_Mannequin_Body` gives `CG_Mannequin_Body`.
- The Basic FK rig's controls are the skeleton's bones, so its groups are kept per skeleton, as `CG_<skeleton>_FK`.

You can move or rename the asset; AnimBench finds it by the rig it is for. The asset is not saved until you save it (**File > Save All**). Changes to groups can be undone; selecting a group cannot, just like selecting controls in the viewport. With two characters, the panel shows the groups of the active character's rig and selects on that character.

A group may name controls the rig no longer has, for example after the rig was changed. They are skipped, and a message says how many.

### Pose Library

The **Pose Library** panel (under Details) keeps poses you reuse: stances, guards, hit reactions, hand poses such as a fist or a gun grip. Each pose is an asset in your project with a picture of the pose, so it is saved, shared through source control and usable in every AnimBench Sequence.

- **Save Pose** saves the pose at the playhead. Give it a name and, if you like, a **category** (a sub-folder such as Stances, Hits or Hands; `Combat/Hits` makes nested folders). With **Selected controls only** ticked (the default when controls are selected) only those controls are saved, for example a hand pose. The picture is the middle of the viewport, made square, without the controls or the onion skin: frame the pose the way you want it pictured before saving. A name that is already used asks whether to replace that pose or keep both. New poses are not saved to disk until you save them (File > Save All).
- The panel shows the poses of the category picked in its drop-down (**All poses** shows every category), as thumbnails, with a search box. Right-click a pose for the same actions, and **Show in Content Browser** to rename, move or delete it.
- **Paste** (or double-click a pose) keys the pose at the playhead. Controls the pose has no value for are left as they are, so a hand pose changes only the hand.
- **Paste Mirrored** pastes it onto the other side (a left-hand grip onto the right hand), with the same mirror rules as the Pose menu.
- **Blend** gets the pose ready to mix in: the tween slider switches to **Blend to Copied Pose**, so dragging it right blends in more of the library pose (see Tween below).
- **Select Controls** selects the controls the pose has values for.

Each paste is one undo step. The poses are kept in **Project Settings > Plugins > AnimBench > Pose Library Folder** (`/Game/AnimBench/Poses` by default); its sub-folders are the categories.

Two kinds of pose asset are used, and the panel shows the kind that fits the character's rig:

- With rigs such as `CR_Mannequin_Body`, poses are Epic's **Control Rig Pose** assets, the same kind Epic's Pose Library uses in the level editor's Animation mode.
- With the Basic FK rig, poses are **AnimBench FK Pose** assets: each bone as the character looked (an animation underneath included), which is what makes mirroring exact on the FK rig.

A pose works on any character whose rig has controls of the same names (the UE5 Mannequins Manny and Quinn, for example). Controls the character does not have are skipped, and a message says how many.

**Tween** (toolbar): makes in-between poses. Key the main poses of a move, put the playhead on a frame between two of them, and drag the slider. The pose at the playhead changes as you drag and is keyed. It works on the selected controls, or on every control when none is selected, and each drag is one undo step. The slider is Epic's tween slider, the same one Animation mode has in the level editor. Pick the tool from the **Tween** menu:

| Tool | Slider left (-100 %) | Middle (0) | Slider right (+100 %) |
| --- | --- | --- | --- |
| **Tween** | the pose of the key before | halfway between the keys | the pose of the key after |
| **Blend Neighbor** | moves the pose toward the key before | no change | moves it toward the key after |
| **Push / Pull** | softens the pose toward the halfway pose | no change | exaggerates it away from the halfway pose |
| **Blend Ease** | like Blend Neighbor, with an ease (S-curve) falloff | no change | |
| **Move Relative** | shifts the pose toward the key before | no change | shifts it toward the key after |
| **Smooth / Rough** | evens the pose out between its neighbours | no change | sharpens the change |
| **Blend to Copied Pose** | moves away from the copied pose | no change | the pose copied with **Pose > Copy Pose** |

- "The key before" and "the key after" are each control's nearest keys on either side of the playhead. A control without a key on both sides is left alone. With none at all, a message says so.
- The button after the slider (or Ctrl+U) turns on **overshoot**, which doubles the range to ±200 %: for example, a Tween slightly past the next key adds overshoot to a move.
- Shortcuts, with the viewport focused: **End** and **Home** move the slider fully right or left. **Shift+End** and **Shift+Home** move it a quarter. Hold **U** and move the mouse to drag the slider without reaching for it, and **Shift+U** picks the next tool.
- The tools blend each control's values, the way Epic's own tweening does. The values come from the Control Rig's own keys. With a base animation under the rig, the tween blends your layer on top of the animation, which keeps playing underneath.
- To tween keys you select in the curves, use the slider in **Sequencer Curves**. Open it with the timeline's Curve Editor button. Epic's version there also has **Time Offset**, and it works on several selected keys at once, for example to smooth jittery mocap with Smooth / Rough.

**Onion Skin** (toolbar):

- **Show Onion Skin** shows see-through copies of the character on frames before (blue) and after (green) the playhead. **Ghosts Before**, **Ghosts After** and **Frames Between** set how many and how far apart. Ghosts are hidden while the timeline plays.
- **Show Trajectories** draws the path of each selected control across the playback range, with a dot on every frame; the white dot is the playhead. Use it to judge arcs and spacing.

Both update shortly after you change a key, move the playhead or select controls (not during a drag), and are kept per user. On a long playback range, trajectories take a moment to work out after each change.

**Keys and timing:** use the timeline as in any Sequencer: move, copy, paste and delete keys, change their interpolation, or edit them in the curve editor (the timeline's Curve Editor button opens **Sequencer Curves** in its own window).

## 7. Animating on top of an existing animation

The Control Rig is always a **layer**. Its keys are added on top of whatever plays underneath, so you can adjust an existing animation without rebuilding it:

1. Click **Base Animation** in the toolbar.
2. Pick the animation to build on. The list shows only animations made for the Preview Mesh's skeleton (or a compatible one); type in the search box to narrow it down.
3. The animation is placed under the Control Rig at frame 0, and the playback range (what Export bakes) is set to its length. It replaces the animation clips that were there. The playhead stays on its frame (unless that frame is outside the new range). Undo puts everything back.
4. Pose the character with the Control Rig. Your keys offset the animation underneath. With no keys, the animation plays as it is, apart from what the rig itself does: some rigs nudge a few bones even without keys (the UE5 Mannequin's `CR_Mannequin_Body` moves the calves and feet slightly, exactly as it does in Epic's own Level Sequences). The Basic FK rig changes nothing.

**Your keyed poses stay as they look.** When the animation under the rig changes (Base Animation, Remove Animation Clips, Key Pose and Remove Clips, Bake Clips to Rig Keys), AnimBench keys each keyed control again on its key frames, so those frames look the same as before; in between, the new animation (or the rest pose) plays. Only controls with keys are kept, so a hand keyed on frame 20 keeps its pose there while the rest of the body follows the animation. Deleting a clip yourself in the timeline is Sequencer's own action and does not do this.

**Base Animation > Remove Animation Clips** takes every clip away again. Frames without keys go back to the rest pose.

**Edit in AnimBench** (Content Browser). Right-click an Animation Sequence and choose **Edit in AnimBench**. AnimBench creates an AnimBench Sequence next to it (`AB_<name>`, on the animation's preview mesh or another mesh made for its skeleton), puts the animation under the rig as its base, and opens it. Adjust it with the rig, then **Export**: by default that writes a new animation (`AS_<name>`); pick the original in the export dialog to replace it. Save the new AnimBench Sequence to keep your changes editable.

**Editing a shipped animation key by key.** Layering (above) is usually the quickest way to change an animation: the clip stays as it is and your keys adjust it. To turn the animation into rig keys instead, choose **Base Animation > Bake Clips to Rig Keys**. Every frame of the playback range is keyed onto the Control Rig and the animation clips are removed, so you can edit any frame directly. It is one undo step; a long range shows a progress bar (a 43 frame walk takes about ten seconds). With the Basic FK rig the result matches the animation exactly; with a rig like `CR_Mannequin_Body` the knees can move slightly, as below. Keys the rig already had on those frames are replaced.

**Starting from a pose in an animation.** Pick the animation with **Base Animation**, move the playhead to the frame you want, then choose **Base Animation > Key Pose and Remove Clips**. The pose at the playhead is keyed onto the Control Rig and the animation clips are removed, so the character keeps the pose as rig keys you can edit, save and export. It is one undo step.

The pose taken is the animation's own pose at the playhead. Keys you already have on that same frame are kept on top of it; keys on other frames are not, so you can build a pose-to-pose animation from several animations: unarmed idle as Base Animation, Key Pose and Remove Clips on frame 0; then the pistol idle as Base Animation, Key Pose and Remove Clips on frame 30. The character moves from one pose to the other between the two keys. (Until you click Key Pose and Remove Clips, frame 30 still shows the frame 0 pose: that key holds to the end of the timeline, and AnimBench keeps it looking the same.)

- With the Basic FK rig the pose is kept exactly.
- With a rig like `CR_Mannequin_Body` it is kept very closely. Its legs are solved partly from the pose underneath, so the knees can move slightly (a few centimetres).
- Keys the rig already has on other frames keep the pose they show (see above). To key two poses from one animation, pick it as the Base Animation, use this on the first frame, pick it again, and use this on the second frame.
- Hidden helper controls are not keyed, so those bones (twist bones, IK targets) go back to their rest pose.

**Taking part of a pose from another animation (Match Selected to Animation).** Select the controls to match, then choose **Base Animation > Match Selected to Animation**, pick the frames, and pick the animation. The selected controls are keyed so they land where that animation puts them; the animation under the rig and the other controls stay as they are. It is one undo step.

For example, to make a pistol idle's legs the same as the unarmed idle's (so the game blends from one idle to the other without the feet sliding): put the pistol idle under the rig with **Base Animation**, select the leg controls, then **Match Selected to Animation > Playback Range** and pick the unarmed idle.

- **Playback Range** (the default) keys every frame of the playback range, so the controls follow the other animation's motion (weight shifts, breathing). Frame N takes that animation's frame N; when it is shorter, it loops. **This Frame** keys the playhead's frame only.
- Choose what to select by rig. On a rig with IK legs like `CR_Mannequin_Body`, select the feet and knees (the foot IK and pole controls): the feet land where the other animation puts them and the hips keep the base animation. On the Basic FK rig the legs hang from the pelvis, so select the pelvis too for the feet to land in the same place (the upper body then turns with the pelvis).
- Keys the selected controls already have on those frames are replaced. Controls that are not selected keep their keys.
- The animation must be made for the character's skeleton (the picker only lists those).

To stack several animation clips, click **+** on the character's **Animation** track (or add the track from the character's **+** (Add) button) and pick more. Trim and blend them as in Sequencer. Clips added this way do not change the playback range: set it yourself.

### Layers and variations

The rig's keys can be split into **layers**. **Base** is the rig's keys as you have made them so far. Each layer you add holds more keys that add to everything below it, so you can try a change and take it away again without touching Base. The **Layers** button in the toolbar (next to Base Animation) lists them:

- **Base**, then each layer. "(new keys go here)" marks the one that receives new keys from Key Pose, dragging a control and the tween slider. Click Base to key on Base again.
- Each layer's submenu: **On** (off keeps its keys but takes its change away), **Key on This Layer**, **Show Alone on Base** (this layer on, every other layer off, and keys go to it: what it would export), **Name** (type and press Enter) and **Delete Layer**.
- **Add Layer** adds an empty layer on top; new keys go to it. **Show Base Alone** turns every layer off.

Each layer is a section on the character's Control Rig track in the timeline, so its keys can be moved and edited there like any other keys. Every change is one undo step. Changing the Base Animation (or the other Base Animation commands) keys on Base, wherever new keys are going.

**Make Variations** makes a few takes of the animation that differ a little: three idles, or two hit reactions that don't look the same every time. Choose **Layers > Make Variations...**, set the options and click **Make Variations**. Each variation is the animation as it is (Base alone, over the playback range) changed a little, on its own new layer named Variation 1, Variation 2 and so on. The first one is then shown alone; switch between them with **Show Alone on Base**.

| Option | What it does |
| --- | --- |
| **Count** | How many variations (1 to 10). |
| **Timing** | Up to how many frames a body part moves earlier or later. |
| **Amplitude** | Up to how much bigger or smaller a body part's movement is (0.15 is 15 %). |
| **Drift** | Up to how many degrees a body part slowly turns away and back over the animation. |
| **Keep Feet** | Planted feet stay where they are: the foot, toe and leg pole controls are left alone, and the hips go no higher than they do in the animation (on the Basic FK rig, the legs and pelvis are left alone). |
| **Keep Start and End** | The variations start and end on the original pose, so they blend in and out of other animations the same way. A looping animation (**Export > Loop** on) loops instead: its variations go round smoothly. |
| **Key Every** | A key on every this many frames (and the last frame). |
| **Seed** | The same seed gives the same variations; change it for others. |
| **Controls** | (Advanced) Only these controls. Empty: every transform control except those that move or offset the whole character, and the feet with Keep Feet. |

The defaults are subtle, for idles. For takes that clearly differ, try Timing 3, Amplitude 0.3 and Drift 5. Make Variations is one undo step. Refine a variation by keying on its layer.

**Export Layers...** exports Base with each layer alone, one Animation Sequence per layer, named after the layer: `AS_Idle` gives `AS_Idle_Variation1`, `AS_Idle_Variation2` and so on. The export checks and export settings are the same as for **Export**. Afterwards, the layers are as they were.

**Start In-betweening** adds a layer for filling the frames between your key poses, by hand or by an AI agent (see [Asking an agent to in-between](#asking-an-agent-to-in-between)). The layer, named In-betweens, is held still on every key pose over the playback range: the frames where a layer that is on has a key, and the first and last frames. So what you key on it changes only the frames between your key poses, and the poses themselves stay exactly as you made them. New keys go to it. Turn it off to compare with the plain curves, or delete it to reject it. It is held on the key poses there were when it started; after adding a key pose, start a new one.

> Note: Epic's own "Anim Layers" panel is tied to Level Sequences and is not used here. The layering above is AnimBench's own.

## 8. Notifies, sync markers and montage sections

The timing of an animation is authored on the timeline too, and Export writes it into the animation and the Montage. Because it lives in the AnimBench Sequence, exporting again never loses it.

On the character's row in the timeline, click **+** (Add) and add any of these tracks:

- **Notifies:** anim notifies and notify states. Click the track's **+** button and pick one; it is added at the playhead:
  - a named notify the skeleton already knows (such as a footstep), or type a new name and press Enter;
  - **Notify:** any Anim Notify class, including your project's Blueprint notifies;
  - **Notify State:** any Anim Notify State class.
- **Sync Markers:** named markers such as `L` and `R` for foot plants. Click **+**, type the name and press Enter. Names already used on the track are offered too.
- **Montage Sections:** named sections such as Windup, Hit and Recover, for the exported Montage (see [The Montage](#the-montage)).

Working with them:

- A notify fires at the **start** of its item. A notify state is active for the **length** of its item: drag its ends to change it.
- Drag items to move them. Copy, paste and delete them like any timeline item. Undo and redo work.
- Right-click an item > **Properties** to rename it, or to edit a notify's settings (for example the sound of a Play Sound notify).
- Notifies are blue, sync markers green and montage sections orange.

On export:

- Notifies and sync markers are written into the Animation Sequence on a notify track of their own, named **AnimBench**. Each export replaces what is on that track. Notifies and markers you add in the animation editor on other tracks are kept.
- A named notify the skeleton does not know yet is added to the skeleton's list of notifies, as the animation editor does, so the skeleton may need saving too.
- Montage sections replace the sections AnimBench made on the last export. Sections you add in the montage editor stay. AnimBench links its sections in time order, so the Montage plays through them; a link you change in the montage editor is kept. A section at the very start replaces the Montage's automatic "Default" section.
- Items outside the playback range are not exported; the Output Log says so.

### The Timing menu

For walks, jogs, runs and strafes, the **Timing** menu on the toolbar does the foot work for you. It looks at the animation as it plays now (the animation clips plus your keys, over the playback range), the same way Export bakes it.

- **Add Foot Sync Markers:** finds where each foot plants and puts **LeftFootDown** and **RightFootDown** markers on the Sync Markers track (added if missing). A foot counts as planted when it is down and has stopped moving over the ground. Running it again replaces the markers it added before; other markers stay.
- **Add Footstep Notifies at Markers:** pick a notify class (for example your footstep Blueprint, or Play Sound) and a notify goes on the Notifies track at each foot marker. The markers are added first when there are none. Notifies of that class added before are replaced, so it can run again.
- **Measure Move Speed:** shows how fast (cm/s) and which way the animation travels: from its root motion when the root moves, otherwise from its planted feet. Use it to place the exported animation on a blend space.

Each is one undo step, and the results export like hand-made markers and notifies. The foot bones are `foot_l` and `foot_r`; for a skeleton without them AnimBench asks once which bones are the feet and remembers the answer in **Project Settings > AnimBench > Foot Tools**.

## 9. Exporting to an Animation Sequence

Click **Export** in the toolbar. A save dialog opens:

- By default the new asset is named with Epic's `AS_` prefix after the AnimBench Sequence (`Punch` and `AB_Punch` both export to `AS_Punch`) and placed next to it.
- To replace an animation you exported before, pick that existing asset. The dialog warns before overwriting.

The export bakes everything the character does in the timeline: the animation clips underneath and the Control Rig layer on top. It uses the Preview Mesh's skeleton, and an existing asset you overwrite must use the same skeleton. The retarget source of the exported animation is set from the Preview Mesh, so it retargets correctly onto other characters.

**What gets exported:** the timeline's **playback range**, the area between the green and red markers (also shown and editable in the Details panel's **Playback** rows). Set the range to the length you want before exporting. AnimBench keeps the range where you put it; it does not resize it to fit your keys.

A message appears when the export is done, with a link to the new asset in the Content Browser. **Save the exported animation** (it is created or changed, not saved).

Exporting is not an undo step. Undo after an export undoes your last edit, not the export.

### Checks before exporting

Before it writes anything, Export checks the animation for common mistakes:

- **Errors stop the export.** A window lists the problems and nothing is written. It stays open beside the editor while you fix them.
- **Warnings ask first.** The same list, with **Export Anyway** and **Cancel**.
- **Nothing found:** Export goes ahead as usual.

Double-click a line to move the playhead to its frame. To run the checks without exporting, use the small menu next to **Export** > **Check Without Exporting**.

| Check | Default | What it catches |
| --- | --- | --- |
| Nothing To Export | Error | No character, or a playback range with no frames. |
| Wrong Skeleton | Error | An animation clip on the timeline made for another skeleton. |
| Additive Base Pose | Error | Additive export with no base pose animation where one is needed, a base pose animation on another skeleton, or a base frame past its end. |
| Montage Slot | Error | Also Export a Montage, with a slot the skeleton doesn't have: the montage would not play. |
| Montage Sections | Error | Montage sections without a name, with a repeated name, or on one frame. |
| Missing Notify Class | Error | A notify with no class (usually a deleted Blueprint): it would do nothing. |
| Keys Outside Range | Warning | Rig keys before the start or after the end of the playback range: they are not exported. |
| Loop Seam | Warning | Loop is on, but the last frame differs from the first by more than 1 cm or 2°: the animation pops each time it loops. |
| Root Motion | Warning | Root motion on with a root that doesn't move; or a root that travels with root motion and Force Root Lock off (the character snaps back). |
| Foot Sync Markers | Warning | A looping animation that travels has no sync markers: in a blend space the feet drift. **Timing > Add Foot Sync Markers** fixes it. |
| Stretched Bones | Warning | Location keys on a bone's FK control that change its length by more than 1%, usually a slip with the move tool. |
| Past The End | Warning | Notifies, sync markers or montage sections outside the playback range: they are not exported. |

Each check can be made an error, a warning or turned off, and the thresholds changed, in **Project Settings > AnimBench > Export Checks** ([section 12](#12-project-settings)). There you can also turn the checks off for Export altogether.

### Export settings

The **Export** section of the Details panel holds what Export writes besides the motion. The settings are saved in the AnimBench Sequence, so every export gives the same result. They are applied to the exported assets each time, so change them here rather than in the exported animation.

- **Root Motion:** Enable Root Motion, Root Motion Root Lock and Force Root Lock, the same settings as on any Animation Sequence. **Keep Root Travel From Clips** (on by default): many locomotion animations have Force Root Lock on in their own settings, so they play in place under the rig, in AnimBench as in Sequencer. With this on, Export still writes their root bone's travel, so the exported animation moves forward and the game can use it as root motion. Turn it off to export in place, as shown. The animations themselves are not changed.
- **Animation:** Loop; Export Curves (animation and material curves); Export Morph Targets.
- **Additive:** export an additive animation (Additive Type), and what it is relative to (Base Pose Type, Base Pose Animation, Base Pose Frame).
- **Montage:** tick **Also Export a Montage** to get a Montage that plays the exported animation, with the Montage Slot (picked from the character's skeleton), Blend In Time, Blend Out Time and Enable Auto Blend Out.

### The Montage

The Montage is named after the exported animation with Epic's `AM_` prefix (`AS_Punch` plays in `AM_Punch`) and placed in the same folder. Export creates it the first time and **updates it in place** after that:

- AnimBench sets the Montage's first slot track (its slot, and the exported animation as its only segment), its length, its blend times and its preview mesh.
- Everything else stays as you made it: notifies on the Montage, other slot tracks, its play rate, and the sections you added in the montage editor (AnimBench's own sections come from the Montage Sections track, see [chapter 8](#8-notifies-sync-markers-and-montage-sections)). A section that now starts after the end of a shorter animation is removed.
- If something other than a Montage already has that name, or a Montage for another skeleton, the animation is still exported and a message explains why no Montage was made.

Save the Montage together with the animation.

## 10. Paired animations: two characters

Grapples, tackles, throws, takedowns, finishers, carries: moves where two characters touch. They have to be animated together, on one timeline, so that a hand lands on a shoulder on exactly the right frame. An AnimBench Sequence can hold **two characters** for this. Both are posed in one viewport and keyed on one timeline, and Export writes **one animation per character**, in one shared space: put both characters on the same spot in your game, play both animations together, and they line up as they did in AnimBench.

### Adding the second character

In the **Details** panel, under **Character**, click **Add Second Character**. The second character appears in front of the first one, facing it, with the same mesh to start with. The Details panel now has:

- **Character:** the first character, with a **Role Name** (Attacker by default).
- **Second Character:** its **Role Name** (Victim by default), **Preview Mesh**, **Control Rig** and **Show Helper Controls** (the same as the first character's), and:
  - **Start Location:** where it stands, in cm, from the first character. The first character faces +Y (the way the UE5 Mannequin is modelled), so +Y is in front of it.
  - **Start Yaw:** which way it faces, in degrees turned from the first character's facing. 180 faces the first character.
  - **Enable Root Motion:** Export's Enable Root Motion for this character's animation (see below).
  - **Remove Second Character:** removes it, with its tracks and keys.

Each character can have its own mesh and rig; the two can even use different skeletons. Changing a mesh or rig works as it does for one character, with the same questions before keys are lost. Everything here is undoable.

**How it stays lined up.** Each character's mesh stays at the world origin (Control Rig draws its controls correctly only there), and the second character's placement lives in its root bone: in its animation clips' root offset, or in keys on its rig's top control (root_CONTROL on the Basic FK rig, global_ctrl on CR_Mannequin_Body and on rigs made by Create Control Rig). So the controls are drawn right on each mesh, and the exported root bone carries the offset from the shared origin. Changing Start Location or Start Yaw moves the character with all its keys and clips.

### Working with two characters

- **The timeline** has a row per character (named after its role), each with its own Control Rig track, Animation track and timing tracks.
- **The active character.** Toolbar tools act on one character: the one picked in the **character picker** on the toolbar (it shows the role name, for example **Attacker**). Selecting a control in the viewport makes its character the active one. The active character is the one that Base Animation, Key Pose, the Pose menu, the tween slider, the Pose Library and the Timing menu act on.
- **Frame Character** frames both characters. **Onion skin** shows ghosts of both, and **trajectories** draw the selected controls of either.
- **Base Animation** on the second character starts where it stands, and its root travel turns with it. In a pair, both characters' clips play their root travel, even when the animation has Force Root Lock on, so you see them move the way the exported animations will.
- **Notifies, sync markers and montage sections:** add their tracks on a character's row (the **+** button of its row in the timeline). They go into that character's animation: the Victim's hit-react notify goes into the Victim's animation.
- **One playback range** for both. Base Animation and Fit to Clips cover both characters' clips.
- **Preview attachments** (weapons and props) are shown on the first character.

### Match to Other Character: making them touch

**Match**, on the toolbar next to the character picker, puts a control of one character exactly on a control of the other at the playhead, and keys it: a hand on a shoulder, a hand around a neck, a foot on a back.

1. Click the control to reach (the Attacker's chest, say).
2. **Ctrl+click** the control to move (the Victim's hand). The control clicked last moves, and its character becomes the active one.
3. Click **Match**. A message says what was matched.

- **On the Basic FK rig** a bone can't move away from its parent without stretching, so Match bends the two bones above it to reach, in the plane they bend in now: the upper arm and forearm for a hand, the thigh and calf for a foot. The root and the pelvis move to the target instead.
- **On other rigs** the control itself is put on the target, so pick an IK control for a hand or a foot (`hand_r_ik_ctrl` on CR_Mannequin_Body and on rigs made by Create Control Rig). Their arms are in FK until their switch is keyed to IK (`arm_r_fk_ik_switch` under the Victim's rig track); until then Match says the control did not get there.
- **Out of reach:** the limb reaches as far as it goes without stretching, and the message says how far away it still is. Move the characters closer, or move the body first (match the pelvis), then the hand.
- The small menu next to Match has **Match Rotation Too** (also turn the control the way the target is turned; off, only its location is matched) and **Keep Matched Over the Selection Range**. That keys the match on every frame of the timeline's selection range (in the timeline press **I** on the first frame and **O** on the last), so the contact holds while both characters move: a hand stays on a shoulder through a walk.

Each Match is one undo step. The keys are ordinary keys: edit them, or pose around them, as you like.

### Exporting a pair

Click **Export** and pick a name, for example `AS_Takedown`. Export writes one animation per character, named after the role: `AS_Takedown_Attacker` and `AS_Takedown_Victim`, plus `AM_Takedown_Attacker` and `AM_Takedown_Victim` when **Also Export a Montage** is on.

- The export settings are shared by both characters, except **Enable Root Motion**: the first character uses Export's own setting, the second its **Enable Root Motion** in the Second Character section. A victim who is thrown usually needs root motion even when the attacker's animation does not.
- The checks before exporting run for both characters; each line names its character, for example `AB_Takedown [Victim]`.
- **In your game,** put both characters on the same spot (the same location and rotation) and start both animations on the same frame. How you trigger and align them (Montages, Motion Warping, Epic's Contextual Animation plugin) is up to your game.

Version 1 holds at most two characters, and it does not write a Contextual Animation Scene asset.

## 11. Undo, saving and reopening

- Undo and redo (Ctrl+Z, Ctrl+Y) work for posing, keys, timeline edits, animation clips, changing the Preview Mesh or the Control Rig, and adding, placing or removing a second character. The characters in the viewport follow undo and redo.
- The tab title shows an asterisk (*) when the asset has unsaved changes. Save with Ctrl+S or the save button in the toolbar.
- Closing the tab does not ask to save; the editor lists unsaved assets when you quit, as for every asset in Unreal.
- Everything is stored in the AnimBench Sequence asset: the meshes, the rigs, keys, animation clips and timeline settings. Reopen it any time to keep working.

## 12. Project settings

**Project Settings > Plugins > AnimBench** has these settings:

- **Default Preview Mesh:** the mesh every new asset gets.
- **Default Control Rig:** the rig every new asset gets. Leave it empty to start with the Basic FK rig.
- **Helper Bone Patterns:** bones whose Basic FK rig controls are hidden (see [Helper controls](#helper-controls-basic-fk-rig)). `*` matches anything, and case does not matter. The defaults are `ik_*`, `*twist*`, `*weapon*`, `*attach*`, `*socket*`, `*_end`, `VB *`, `interaction` and `center_of_mass`. A changed list applies to an asset the next time it is opened.
- **Hide Unskinned Bones** (on by default): also hide the Basic FK rig controls of bones the Preview Mesh does not skin.
- **Pose Library Folder:** where the Pose Library keeps its poses (`/Game/AnimBench/Poses` by default). Its sub-folders are the library's categories.
- **Control Groups Folder:** where each rig's Control Groups asset is made (`/Game/AnimBench/ControlGroups` by default). See [Control Groups](#control-groups).
- **Export Checks:**
  - **Check Before Export** (on by default) runs the checks before every export, from the toolbar and from Python.
  - **Severity** sets each check to Error, Warning or Off (see [Checks before exporting](#checks-before-exporting)). The same severities apply when you check existing animations from the Content Browser.
  - **Thresholds:**
    - Loop Seam Distance (1 cm) and Angle (2°);
    - Stretched Bone Percent (1%);
    - Blend Space Length Percent (10%).
- **Foot Bones** (Foot Tools): for skeletons whose feet are not `foot_l` and `foot_r`, their foot bones and which way the character faces (**Forward Yaw**: 90 when it faces +Y like the UE5 Mannequin, 0 when it faces +X). The foot tools fill this in the first time they meet such a skeleton; edit it here.

The two defaults for new assets are optional. When they are empty, new assets start without a mesh and you pick one in the Details panel. The settings are saved to `Config/DefaultAnimBench.ini`, so they can be shared with your team through source control.

## 13. Python scripting

AnimBench can be driven from editor Python (and from Editor Utility Blueprints) through `unreal.AnimBenchEditorLibrary`. The **Python Editor Script Plugin** must be enabled in your project; blank projects do not have it on by default.

| Function | What it does |
| --- | --- |
| `set_preview_mesh(sequence, mesh)` | Sets the Preview Mesh, the same as the Details panel, without asking questions. Undoable. |
| `set_control_rig(sequence, rig, use_even_if_it_does_not_fit=False)` | Sets the Control Rig: a Control Rig Blueprint, its class, or a Control Rig asset. `None` means the Basic FK rig. A rig that does not fit is replaced by the FK rig unless `use_even_if_it_does_not_fit` is `True`. |
| `set_show_helper_controls(sequence, show)` | Shows or hides the Basic FK rig's helper controls, the same as the Show Helper Controls checkbox. Undoable. |
| `set_base_animation(sequence, animation)` | Same as the Base Animation button: the animation becomes the only clip under the rig, at frame 0, and the playback range is set to its length. With the tab open, keyed poses stay as they look and the playhead stays. The asset must have been opened in its AnimBench tab once. Undoable. |
| `key_pose(sequence, only_selected=False)` | Same as the Key Pose button: keys the rig at the playhead with its current pose (all controls, or only the selected ones). Returns how many controls were keyed. The tab must be open. Undoable. |
| `key_pose_and_remove_clips(sequence)` | Same as Base Animation > Key Pose and Remove Clips. The tab must be open. Undoable. |
| `match_selected_to_animation(sequence, animation, whole_range, controls)` | Same as Base Animation > Match Selected to Animation (Playback Range, or This Frame with `whole_range=False`). `controls` names the controls to match, for example `["foot_l_ik_ctrl", "foot_r_ik_ctrl"]`; pass `[]` to use the controls selected in the tab. Returns the number of controls keyed. The tab must be open. Undoable. |
| `bake_clips_to_rig_keys(sequence)` | Same as Base Animation > Bake Clips to Rig Keys. The tab must be open. Undoable. |
| `edit_in_anim_bench(animation)` | Same as Edit in AnimBench in the Content Browser: returns the new AnimBench Sequence (opened, not saved). |
| `copy_pose(sequence, only_selected=False)`, `paste_pose(sequence, mirrored=False)`, `mirror_pose(sequence)` | Same as the Pose menu, at the playhead. The tab must be open. Pastes are undoable. |
| `save_pose_to_library(sequence, name, category, only_selected=False, replace=False)` | Same as the Pose Library's Save Pose: returns the new pose asset (created, not saved to disk). `category` may be empty. The tab must be open. |
| `apply_library_pose(sequence, pose, mirrored=False)`, `select_library_pose_controls(sequence, pose)` | Same as the Pose Library's Paste (or Paste Mirrored) and Select Controls. The tab must be open. Pastes are undoable. |
| `copy_library_pose(sequence, pose)` | Puts a library pose on the pose clipboard, so `paste_pose` or `blend_pose(..., BLEND_TO_COPIED_POSE, amount)` uses it. |
| `list_library_poses(category)`, `get_pose_library_folder()` | Object paths of the library's poses (both kinds; empty category for all), and the library folder. |
| `create_starter_control_groups(sequence)` | Same as the Control Groups panel's Starter Groups. Returns how many groups were made (0 when they were all there), -1 when it could not run. The tab must be open. Undoable. |
| `create_control_group(sequence, group, controls)` | Makes a group of `controls` (names); pass `[]` to use the selected controls. `False` when the name is taken. The tab must be open. Undoable. |
| `select_control_group(sequence, group, add=False, mirrored=False, remove=False)` | Same as clicking the group (Shift: `add`, Alt: `mirrored`, Ctrl: `remove`). Returns how many of its controls the rig has, -1 when there is no such group. The tab must be open. |
| `get_control_groups(sequence)`, `get_control_group_controls(sequence, group)`, `delete_control_group(sequence, group)` | The groups' names, a group's control names, and Delete (undoable). The tab must be open. |
| `get_control_groups_asset(sequence)`, `get_selected_controls(sequence)` | The rig's Control Groups asset (`None` when it has none yet), and the names of the selected controls. The tab must be open. |
| `blend_pose(sequence, tool, amount)` | Same as the tween slider at the playhead: `tool` is an `unreal.AnimBenchTweenTool` (`TWEEN`, `BLEND_NEIGHBOR`, `PUSH_PULL`, `BLEND_EASE`, `MOVE_RELATIVE`, `SMOOTH_ROUGH`, `BLEND_TO_COPIED_POSE`), `amount` -1 to 1 is -100 % to +100 % (up to ±2 overshoots). Selected controls, or all when none is selected. Returns `False` when there is nothing to blend. The tab must be open. Undoable. |
| `set_current_frame(sequence, frame)`, `get_current_frame(sequence)` | Move the playhead (timeline frames) or read where it is. The tab must be open. |
| `fit_playback_range_to_clips(sequence)`, `fit_playback_range_to_keys(sequence)` | Same as Fit to Clips and Fit to Keys. Undoable. The playback range itself can be set with `unreal.MovieSceneSequenceExtensions.set_playback_start` and `set_playback_end`. |
| `set_onion_skin(show, ghosts_before=2, ghosts_after=2, frames_between=5)`, `set_trajectories(show)` | Same as the Onion Skin menu (kept per user). |
| `set_camera_follow(mode, bone="")` | Same as Camera > Follow (kept per user): `mode` is an `unreal.AnimBenchCameraFollow` (`OFF`, `CHARACTER`, `ROOT`, `BONE`); `bone` is the bone for `BONE`. |
| `set_show_reference_pose(show)`, `is_reference_pose_shown(sequence)` | Same as Show > Reference Pose (kept per user), and whether the open tab shows it. |
| `set_preview_floor_height(sequence, height)`, `get_preview_floor_height(sequence)` | Same as Preview Scene > Floor Height (cm), saved with the asset. Works with the tab closed too. |
| `save_preview_camera(sequence)`, `clear_preview_camera(sequence)` | Same as Camera > Save Camera as Default and Clear Default Camera. Saving needs the tab open, in Perspective. |
| `get_viewport_camera(sequence)`, `set_viewport_camera(sequence, location, rotation)` | Read (returns location and rotation) or move the camera of the open tab. |
| `get_control_rig(sequence)` | The Control Rig the sequence uses, or `None` for the Basic FK rig. |
| `find_control_rigs(mesh, only_made_for_mesh=True)` | Object paths of the Control Rigs the rig picker would list for the mesh. |
| `create_control_rig(mesh_or_skeleton, object_path="")` | The same as Create Control Rig: builds a rig for a skeletal mesh or a skeleton (a skeleton uses its preview mesh). An empty `object_path` means `CR_<name>` next to the skeleton; an existing Control Rig there is rebuilt in place. Not saved. Returns the rig, to pass to `set_control_rig`, or `None`. |
| `export_to_anim_sequence(sequence, target)` | Same as the Export button, into an existing Animation Sequence, using the sequence's export settings (including the Montage). The sequence's AnimBench tab must be open. The export checks run first: an error stops the export (returns `False`), warnings are written to the Output Log and the export goes ahead. |
| `check_export(sequence)` | The export checks without exporting: a list of problems, each with `asset`, `check`, `severity` (`unreal.AnimBenchCheckSeverity.ERROR` or `WARNING`), `message` and `frame` (a timeline frame, or -1). Empty when there is nothing to report. |
| `add_foot_sync_markers(sequence, left_foot="", right_foot="")`, `add_footstep_notifies(sequence, notify_class)`, `measure_move_speed(sequence)` | Same as the Timing menu. Empty foot names use the skeleton's foot bones. The first two return how many they added (-1 when they could not run); `measure_move_speed` returns `(velocity, speed, direction)` or `None`. The tab must be open. |
| `add_preview_attachment(sequence, mesh, attach_to, location, rotation, scale)`, `clear_preview_attachments(sequence)` | Add an entry to Preview Attachments, or remove them all. Undoable. |
| `get_shown_preview_attachments(sequence)` | What the open tab shows on the character, as `"Mesh@Socket"`. |
| `export_animations(sequence, package_name)` | Same as the Export button without its Save dialog: exports to `package_name` (for example `/Game/Anims/AS_Takedown`), creating or replacing the asset (and the Montage). A paired animation exports one per character, `AS_Takedown_Attacker` and `AS_Takedown_Victim`. The export checks run first. Returns the exported animations. |
| `remove_animation_clips(sequence)` | Same as Base Animation > Remove Animation Clips. Undoable. |
| `get_playback_range(sequence)`, `set_playback_range(sequence, start, end)` | The playback range (what Export bakes) as `(start, end, frame_rate)`, or set it in timeline frames. Undoable. |

These read and key single controls. They work on the character in the sequence's open tab and take an optional `role`:

| Function | What it does |
| --- | --- |
| `get_rig_controls(sequence)` | Every control of the character's rig, each with `name`, `parent`, `type` (`Transform`, `EulerTransform`, `Float`, `Bool`...), `keyable`, `visible` and `selected`. |
| `get_control_values(sequence, controls, frame=-1)` | What the rig gives `controls` (names; `[]` for every keyable control) at a frame (-1: the playhead), with the base animation and all keys applied. Each value has `control`, `type`, `transform` (transform controls) and `number` (float, integer and bool controls; a bool is 0 or 1). The playhead does not move. On a rig made for animating (CR_Mannequin_Body, Create Control Rig) the transform is in the character's space: centimetres from its origin, Z up. On the Basic FK rig it is the bone's transform relative to its parent bone. |
| `set_control_values(sequence, values, frame=-1)` | Keys controls so the rig gives `values` (a list of `unreal.AnimBenchControlValue`, in the spaces `get_control_values` reads), whatever is under the rig. So a value read, changed and given back keys just that change. Bools and integers (IK switches) are keyed first. The playhead moves to the frame. One undo step. Returns how many controls were keyed. |
| `select_controls(sequence, controls, add=False)` | Selects controls by name (`[]` clears the selection). Returns how many the rig has. |
| `get_bone_transforms(sequence, bones, frame=-1, reference_pose=False)` | Where the character's bones are at a frame (-1: the playhead), with the base animation and all keys applied: each has `name`, `parent` and `transform`, in the mesh's space. `bones` are names (`[]`: every bone). `reference_pose=True` gives the mesh's own pose instead (no animation, no keys). The playhead does not move. |
| `get_keyed_frames(sequence, controls)`, `remove_keys(sequence, frames, controls)` | The frames with rig keys on `controls` (`[]`: any control), and removing the keys on some frames (one undo step; returns how many channel keys went). |
| `take_last_warning()` | The last warning AnimBench wrote to the Output Log (why a call returned `False` or 0), forgotten once read. |

These are the Layers menu ([Layers and variations](#layers-and-variations)). Layer 0 is Base. They work on the character in the open tab, take an optional `role`, and each change is one undo step:

| Function | What it does |
| --- | --- |
| `get_layers(sequence)` | Base and each layer, each with `index`, `name`, `on`, `keys_go_here`, `keyed_frames` (how many frames it keys), `frames` (which) and `key_poses` (for an in-betweens layer: the key poses it is held still on). |
| `add_layer(sequence, name)` | Adds an empty layer on top (an empty name gives "Layer N"); new keys go to it. Returns its index. |
| `remove_layer(sequence, layer)`, `rename_layer(sequence, layer, name)` | Delete Layer, and the layer's Name. Base cannot be deleted or renamed. |
| `set_layer_on(sequence, layer, on)`, `solo_layer(sequence, layer)`, `set_key_layer(sequence, layer)` | The layer's On, Show Alone on Base (`0`: Show Base Alone) and Key on This Layer. |
| `make_variations(sequence, settings)` | Make Variations with an `unreal.AnimBenchVariationSettings` (`count`, `timing`, `amplitude`, `drift`, `keep_feet`, `keep_start_and_end`, `key_every`, `seed`, `controls`). Returns the new layers' indices. |
| `export_layers(sequence, package_name, layers)` | Export Layers without its Save dialog: one animation per layer (`[]`: every layer), named `package_name_<layer name>`. The export checks run first. Returns the exported animations. |
| `start_inbetweening(sequence, start_frame=-1, end_frame=-1, name="")` | Start In-betweening from `start_frame` to `end_frame` (both -1: the playback range). Returns the new layer's index; `get_layers` gives its key poses. |
| `auto_pose(sequence, settings, frame=-1)` | **Pose > Auto Pose** at `frame` (-1: the playhead; the playhead moves there), with an `unreal.AnimBenchAutoPoseSettings`: `targets` (`unreal.AnimBenchAutoPoseTarget` with `part` hand_l, hand_r, foot_l or foot_r and `location` in the mesh's space; a hand with a target reaches it on IK or FK), `keep_controls`, `keep_balance`, `head` (`unreal.AnimBenchAutoPoseHead` FOLLOW_REACH, KEEP_LEVEL, LOOK_AT or FREE) and `look_at`. Returns `done`, `frame`, `keyed_controls`, `parts` and `misses` (cm from where each should be), `off_balance` (cm outside the feet) and `message`. |
| `set_auto_pose_after_dragging(on)`, `is_auto_pose_after_dragging_on()` | **Pose > Auto Pose After Dragging** (kept per user). |

```python
lib = unreal.AnimBenchEditorLibrary
settings = unreal.AnimBenchVariationSettings(count=3, timing=3.0, amplitude=0.3, drift=5.0)
lib.make_variations(sequence, settings)                  # Variation 1, 2 and 3
lib.export_layers(sequence, "/Game/Anims/AS_Idle", [])   # AS_Idle_Variation1, _Variation2, _Variation3
```

```python
lib = unreal.AnimBenchEditorLibrary
foot = lib.get_control_values(sequence, ["foot_l_ik_ctrl"], 10)[0]
transform = foot.transform                     # lift the left foot 20 cm at frame 10
transform.translation = transform.translation + unreal.Vector(0.0, 0.0, 20.0)
foot.transform = transform
lib.set_control_values(sequence, [foot], 10)
```

**Paired animations** ([chapter 10](#10-paired-animations-two-characters)). The functions above that act on "the character" (setting the mesh, rig, base animation, keying, poses, Control Groups, the Timing menu, `get_control_rig`, `export_to_anim_sequence`) take an optional `role`: the character's Role Name. Left out, they act on the first character, so scripts written for one character keep working. For example `set_base_animation(sequence, walk, role="Victim")`. These are for the pair itself:

| Function | What it does |
| --- | --- |
| `add_second_character(sequence, mesh=None, role_name="")` | Same as Add Second Character: `mesh` empty uses the first character's mesh, `role_name` empty is Victim. Undoable. |
| `remove_second_character(sequence)` | Same as Remove Second Character. The tab must be open. Undoable. |
| `set_role_placement(sequence, role, location, yaw)` | The second character's Start Location (cm) and Start Yaw (degrees); its keys and clips move with it. The tab must be open. Undoable. |
| `set_role_name(sequence, role, new_name)`, `get_role_names(sequence)` | Rename a character, and the role names, first character first. |
| `set_role_root_motion(sequence, role, enable)` | Enable Root Motion for one character's export. Undoable. |
| `set_active_role(sequence, role)`, `get_active_role(sequence)` | The toolbar's character picker. |
| `match_to_other_character(sequence, control, target, match_rotation=False, start_frame=-1, end_frame=-1, role=None)` | Same as the Match button: keys `role`'s `control` so it lands on the other character's `target` (a control or a bone), at the playhead, or on every frame from `start_frame` to `end_frame`. The tab must be open. Undoable. The Output Log says when it could not reach. |

The export settings are the sequence's `export_settings` property:

```python
settings = sequence.get_editor_property("export_settings")
settings.set_editor_property("enable_root_motion", True)
settings.set_editor_property("export_montage", True)
settings.set_editor_property("montage_slot", "UpperBody")
sequence.set_editor_property("export_settings", settings)
```

When the AnimBench tab is open, changing the mesh or the rig rebuilds the character right away. When it is closed, the setting is stored and the character is built the next time the asset opens.

Keys can be set with Unreal's Sequencer scripting API, because an AnimBench Sequence is a regular movie scene sequence. The same API adds notifies, sync markers and montage sections; the track classes are `unreal.AnimBenchNotifyTrack`, `unreal.AnimBenchSyncMarkerTrack` and `unreal.AnimBenchMontageSectionTrack`:

```python
character = unreal.MovieSceneSequenceExtensions.get_bindings(sequence)[0]
track = unreal.MovieSceneBindingExtensions.add_track(character, unreal.AnimBenchSyncMarkerTrack)
marker = unreal.MovieSceneTrackExtensions.add_section(track)
marker.set_range(12, 13)                         # frame 12
marker.set_editor_property("marker_name", "L")
# On a notifies track: set "notify_name", or set "notify" / "notify_state" to a new notify object, for example
# section.set_editor_property("notify", unreal.new_object(unreal.AnimNotify_PlaySound, outer=section))
```

The `Documentation/Python` folder of the plugin has complete examples:

- `01_create_sequence.py`: create an AnimBench Sequence for a mesh, give it the best-fitting rig, and open it.
- `02_key_a_control.py`: key a control's rotation at two frames.
- `03_batch_export.py`: export every AnimBench Sequence in a folder to an Animation Sequence next to it.
- `04_prepare_locomotion_clips.py`, `05_build_locomotion_blend_space.py`, `06_set_up_skeleton.py`: the scripting tools of [section 14](#14-scripting-tools-sequences-blend-spaces-and-skeletons).
- `07_paired_animation.py`: set up a takedown with two characters, give each its own animation and export both.

Run them with **Tools > Execute Python Script**, or paste them into the Output Log with the command box set to **Python**. Edit the paths at the top of each file first.

## 14. Scripting tools: sequences, blend spaces and skeletons

Besides AnimBench Sequences, AnimBench has script functions for the animation assets you already have: Animation Sequences, Blend Spaces and Skeletons, and checks for common mistakes in them ([Checking animations](#checking-animations)). They do jobs that otherwise mean clicking through each asset by hand, and that Unreal's own Python API cannot do. Call them from editor Python or from Editor Utility Blueprints (category **AnimBench**).

They all work the same way:

- **One undo step each.** Ctrl+Z in the editor (or `TRANSACTION UNDO`) reverses the last call.
- **Nothing is saved for you.** The changed asset is marked as changed; save it, for example with `unreal.EditorAssetLibrary.save_loaded_asset(asset)`.
- **Bad input changes nothing.** When a call cannot do what was asked (a bone that is missing, a sample point that is taken), it returns `False`, `0`, `-1`, an empty list or `None`, writes the reason to the Output Log (`LogAnimBench`), and leaves the asset as it was.
- **The "AnimBench" notify track is left alone.** AnimBench's Export rewrites that track every time, so the functions that add markers or notifies refuse to write there.
- In Python, a function that returns `True`/`False` and also gives values back returns only the values, or `None` when it fails: `speed = get_anim_move_speed(clip)` is a tuple `(velocity, speed, direction)` or `None`.

### From the Content Browser

The most used tools are on the Content Browser's right-click menu, under **AnimBench**, and work on everything selected at once (one undo step for the lot). A message says what was done, and what was skipped and why.

| Right-click on | Item | What it does |
| --- | --- | --- |
| Folders | **Check Animations...** | Runs the checks (see [Checking animations](#checking-animations)) on every sequence, montage and blend space in the folder and its sub-folders, optionally against the skeleton they should all use. |
| Sequences, Montages, Blend Spaces | **Check** | The same checks on the selected assets. |
| | **Describe** | A summary of each selected asset that you can copy. |
| Animation Sequences | **Add Foot Sync Markers** | LeftFootDown / RightFootDown sync markers where the feet plant, on a **Sync** notify track. |
| | **Add Footstep Notifies at Markers...** | Asks for a notify class (and track name); a notify goes at each foot marker. Clips without markers get them first. |
| | **Measure Move Speed** | A list of each clip's speed and direction, which you can copy. |
| | **Create Locomotion Blend Space...** | Asks for a name and folder; makes a Direction by Speed blend space with each clip at its own direction and speed, and the first clip that does not travel as the idle at the centre. Then opens it. |
| | **Sequence Settings...** | Root motion, loop, rate scale, additive, interpolation and compression: tick the ones to write, then Apply to all the selected clips. |
| | **Fix Missing Notifies...** | Lists the notifies whose class is missing (they do nothing, often after migrating content) and gives them a class you pick. Also on Montages. |
| Blend Spaces | **Rescale Axis...** | A new range for an axis; the samples move with it. |
| Skeletons | **Copy Blend Profiles From...** | Copies another skeleton's blend profiles onto the selected ones. |
| Skeletons and Skeletal Meshes | **Create Control Rig...** | Makes a Control Rig for the skeleton (see [Creating a Control Rig](#creating-a-control-rig)). One Save dialog per skeleton. |

The foot tools use the skeleton's foot bones as in [The Timing menu](#the-timing-menu).

### Animation Sequences

`unreal.AnimBenchAnimSequenceLibrary`:

| Function | What it does |
| --- | --- |
| `apply_sequence_settings(sequences, settings)` | Writes settings onto many sequences at once, then rebuilds each one once (as an edit in the Details panel does). `settings` is an `unreal.AnimBenchAnimSequenceSettings`; only the fields whose `override_...` flag is on are written: root motion, root lock, force root lock, loop, rate scale, additive type and base pose, interpolation, bone and curve compression. A sequence whose skeleton differs from the base pose clip's is skipped. Returns how many sequences changed. |
| `add_foot_sync_markers(sequence, left_foot_bone="foot_l", right_foot_bone="foot_r", left_marker="LeftFootDown", right_marker="RightFootDown", track_name="Sync")` | Finds where each foot plants in a looping locomotion clip and adds a sync marker there. Markers with those names are replaced, so it can run again. Returns how many markers it added. |
| `get_anim_move_speed(sequence, left_foot_bone="foot_l", right_foot_bone="foot_r", mesh_forward_yaw=90)` | How fast (cm/s) and which way (degrees: 0 forward, 90 right, -90 left, 180 back) a clip travels. A clip with root motion is measured from its root, exactly; an in-place clip from its planted feet. `mesh_forward_yaw` is the way the character faces in mesh space: 90 for the UE5 Mannequin, 0 for a mesh that faces +X. |
| `add_notifies_at_sync_markers(sequence, marker_names, notify_class, notify_track_name="Footsteps", clear_track=True)` | Adds a notify of `notify_class` at every sync marker with one of the names, for example footsteps at LeftFootDown and RightFootDown. `clear_track` empties the track first, so running it again does not double the notifies. |
| `replace_notify_states(asset, notify_name, notify_state_class)` | Gives every notify with that name a new notify state of `notify_state_class`, keeping its time, length and track. For notifies whose Blueprint class went missing (common after migrating content from a sample project). Works on sequences and montages. Returns the new notify states, so you can set their properties. |
| `replace_notifies(asset, notify_name, notify_class)` | The same for instant notifies: each notify with that name gets a new notify of `notify_class`, at the same time and on the same track. |
| `find_missing_notifies(asset)` | The notifies whose class is missing, one entry per name, with `notify_name`, `count` and `has_length` (a length means it was a notify state). The skeleton's named notifies (such as Footstep) have no class either but work, so they are not listed. |
| `set_curve_windows(sequence, curve_name, windows, blend_time=0.1, inside_value=1, outside_value=0)` | Rewrites a float curve as `inside_value` during each time window and `outside_value` elsewhere, ramping over `blend_time` seconds at each edge. Windows are `unreal.Vector2D(start, end)` in seconds; windows closer than two ramps merge. For gating curves, such as turning hand IK off during a reload. Works on sequences and montages. |

The settings enums that Blueprints cannot use are set from Python:

```python
settings = unreal.AnimBenchAnimSequenceSettings()
settings.set_editor_property("override_loop", True)
settings.set_editor_property("loop", True)
settings.set_editor_property("override_root_motion_root_lock", True)
settings.set_editor_property("root_motion_root_lock", unreal.RootMotionRootLock.ANIM_FIRST_FRAME)
settings.set_editor_property("override_additive", True)
settings.set_editor_property("additive_anim_type", unreal.AdditiveAnimationType.AAT_LOCAL_SPACE_BASE)
settings.set_editor_property("ref_pose_type", unreal.AdditiveBasePoseType.ABPT_ANIM_FRAME)
settings.set_editor_property("ref_pose_seq", unreal.load_asset("/Game/Animations/Idle"))
changed = unreal.AnimBenchAnimSequenceLibrary.apply_sequence_settings(clips, settings)
```

**How the feet are read.** A foot counts as planted when it is near its lowest point and has stopped moving over the ground: relative to the root it slides back at the same speed as on the other planted frames. A sync marker goes on the first planted frame of each step. On the Mannequin's walks the markers land within a frame of the markers Epic placed by hand. For an in-place clip the speed is how fast the planted feet slide; clips whose feet slip a little on the ground read a few percent slow. An idle (no travel, feet that do not step) returns `None`.

### Blend Spaces

`unreal.AnimBenchBlendSpaceLibrary`. Axis 0 is the horizontal axis, axis 1 the vertical one; a Blend Space 1D only has axis 0.

| Function | What it does |
| --- | --- |
| `create_blend_space(package_path, asset_name, skeleton, one_dimensional=False)` | Creates an empty Blend Space (or Blend Space 1D) for a skeleton, previewing on the skeleton's preview mesh. Use it instead of `AssetTools.create_asset` with a blend space factory, which can crash the editor from Python. Returns the new asset, or `None` when the path is not valid or an asset is already there. |
| `set_blend_space_axis(blend_space, axis, display_name, min, max, grid_num=4, snap_to_grid=False, wrap_input=False)` | Sets an axis: label, range, grid divisions, snapping and wrapping. Samples are not moved; one outside the new range turns invalid (red in the blend space editor). Wrap Input suits angles such as Direction, -180 to 180. |
| `rescale_blend_space_axis(blend_space, axis, min, max)` | Changes an axis range and moves every sample with it, so samples keep their relative places. Samples within 5 % of an end go onto the end. Refused, with no change, when two samples would land on the same point. |
| `add_blend_space_sample(blend_space, animation, x, y=0, rate_scale=1)` | Adds an animation at a point and rebuilds the blend space. Returns the sample's index, or -1 when it is refused: a sample is already at that point, the point is outside the axis ranges (widen the axis first; the blend space is not widened for you), the animation is on another skeleton, or its additive type does not suit the blend space. |
| `clear_blend_space_samples(blend_space)` | Removes every sample and keeps the axes. |
| `create_locomotion_blend_space(clips, package_path, asset_name, direction_step=45, min_speed=10, left_foot_bone="foot_l", right_foot_bone="foot_r", mesh_forward_yaw=90)` | Same as Create Locomotion Blend Space in the Content Browser: each clip that travels goes at its own direction (rounded to `direction_step`; a backward clip on both -180 and 180) and speed; the first clip slower than `min_speed` is the idle at the centre. Direction runs -180 to 180 (wrapped), Speed from 0 to the fastest clip rounded up to 100. Returns the new blend space, or `None` when no clip travels. |

Example 5 does the same step by step with `get_anim_move_speed`, if you want to change how clips are placed.

### Checking animations

The checks Export runs also work on animations you already have: bought packs, retargeted clips, the files of a whole character. Use the Content Browser (above) or Python. The results window lists errors first. Double-click a line to open its asset.

| On | Check | Default |
| --- | --- | --- |
| Any | **Wrong Skeleton**, when you give the skeleton they should use | Error |
| Animation Sequences | **Zero Length** | Error |
| | **Additive Base Pose**: the base pose animation is missing, on another skeleton, or too short for its frame | Error |
| | **Missing Notify Class** | Error |
| | **Loop Seam**, **Root Motion**, **Foot Sync Markers** (as for Export, from the clip's own settings) | Warning |
| | **Stretched Bones**: a bone whose length changes during the clip by more than 1% (being steadily a little off the reference pose, as retargeted clips often are, is not reported) | Warning |
| Montages | **Zero Length**, **Missing Notify Class** | Error |
| | **Montage Slot**: a slot the skeleton doesn't have | Error |
| | **Montage Sections**: no name, a repeated name, two on one frame, or a link to a section that does not exist | Error |
| Blend Spaces | **Blend Space Samples**: no samples, a sample without an animation, an invalid sample | Error |
| | **Blend Space Additive Mix**: additive and full-pose samples mixed | Error |
| | **Blend Space Sync**: sample lengths differing by more than 10% with no sync marker shared by every sample, or markers on only some samples (the feet drift) | Warning |
| | **Blend Space Root Motion Mix**: root motion and in-place samples mixed | Warning |

`unreal.AnimBenchReportLibrary`:

| Function | What it does |
| --- | --- |
| `check_anim_assets(assets, expected_skeleton=None)` | Checks a list of animation assets. Returns the problems (`asset`, `check`, `severity`, `message`, `frame`), errors first; empty when clean. |
| `check_anim_folder(path, expected_skeleton=None, recursive=True)` | The same for every sequence, montage and blend space in a folder. |
| `lint_anim_folder(path, expected_skeleton=None, recursive=True)` | The same as text, one line per problem (`Error   AS_Walk (frame 12): ...`). |
| `describe_anim_asset(asset)` | The summary, one line per fact: skeleton, length and frames, loop, root motion, additive, compression, sync markers, notifies and curves; a montage's slots and sections; a blend space's axes and samples. |

### Skeletons

`unreal.AnimBenchSkeletonLibrary`:

| Function | What it does |
| --- | --- |
| `add_skeleton_slot(skeleton, slot_name, group_name="DefaultGroup")` | Adds a montage slot (for example `UpperBody`, so attacks can play over locomotion) to a slot group, creating the group if needed. The slot then appears in AnimBench's **Montage Slot** export setting. Returns `True` when the slot is already in that group; `False` when it is in another group (move it in the Skeleton editor's Anim Slot Manager). |
| `add_virtual_bone(skeleton, source_bone, target_bone, bone_name)` | Adds a virtual bone parented to `source_bone` that follows `target_bone`, for bones a mesh lacks: IK foot and hand bones, an aim target, a weapon point. `bone_name` is given without the "VB " prefix, which is added (`ik_foot_l` becomes `VB ik_foot_l`). Every mesh on the skeleton gets it. Refused when a bone is missing, the two bones are the same, or a virtual bone already has that name or that pair of bones. A virtual bone can be the source of another. |
| `copy_blend_profiles(source, target)` | Copies every blend profile (and blend mask) from one skeleton to another: name, mode and per-bone scales. A profile with the same name on the target is overwritten. Bones the target lacks are skipped and listed in the Output Log. Returns how many profiles were copied. |
| `get_skeleton_slots(skeleton)` | The skeleton's slots, as a dict of slot name to group name. |
| `get_virtual_bones(skeleton)` | The virtual bones, each with `name`, `source_bone` and `target_bone`. |
| `get_blend_profile_names(skeleton)`, `get_blend_profile_bone_scales(skeleton, profile_name)` | The blend profiles' names, and one profile's mode (`TimeFactor`, `WeightFactor` or `BlendMask`) with its bone-to-scale dict (`None` when there is no such profile). |

Real bones cannot be added, removed or moved: they come from the mesh, which is made in a 3D package.

## 15. Working with an AI agent (experimental)

Unreal Engine 5.8 has an experimental way for AI agents to use the editor: plugins register **toolsets** (tools an agent can call), and Epic's **AI Assistant** or the **Unreal MCP** server hands them to an agent. AnimBench registers six toolsets and two agent skills, so you can ask an agent things like:

- "Lift the left foot 20 cm at frame 10 and key it."
- "Put the right arm on IK and move the hand to the chest at frame 24."
- "Mirror the pose at frame 30 onto frame 60, then tween frame 45 halfway."
- "Select the Left Arm group and key it on every 5th frame from 0 to 30."
- "Check the export and tell me what is wrong."
- "Make a 2-second idle with a small weight shift that loops."
- "Animate a jump forward: crouch, take off, land and settle."
- "Make three variations of this idle and export them."
- "I've keyed the main poses of this punch. In-between them."

Everything the agent does is an ordinary AnimBench edit, the same as doing it by hand: you see it in the tab as it happens, and **Ctrl+Z** undoes it one step at a time.

### Turning it on

1. **Edit > Plugins**: enable **Python Editor Script Plugin** and **Toolset Registry** (both from Epic). Then enable one of these:
   - **AI Assistant**, to talk to an agent inside the editor.
   - **Unreal MCP**, to let an agent outside the editor (a coding agent or an IDE that supports MCP) use it.
2. Restart the editor. The Output Log then says `AnimBench: agent toolsets registered`.
3. For Unreal MCP: in **Editor Preferences > Model Context Protocol**, turn on **Auto Start Server** (or type `ModelContextProtocol.StartServer` in the console). The server runs at `http://localhost:8000/mcp`. `ModelContextProtocol.GenerateClientConfig All` writes the configuration files for the agents Epic supports (type the command without `All` to see their names).
4. For Unreal MCP: choose **Tools > Write Agent Instructions (AnimBench)**. An agent connected through Unreal MCP first sees only three general tools (`list_toolsets`, `describe_toolset`, `call_tool`), so it doesn't know AnimBench is there until it looks. This command adds a short AnimBench section to **AGENTS.md** and **CLAUDE.md** in your project folder, which agents read when they start: what an AnimBench Sequence is, how to see what is open in AnimBench, the six toolsets and where the skills are. It asks first. A missing file is made; the rest of an existing file is kept, and choosing the command again replaces the AnimBench section instead of adding another. Restart the agent afterwards.

These are Epic's experimental plugins. They may change in later engine versions. AnimBench works the same without them.

### The toolsets

| Toolset | Tools |
| --- | --- |
| **AnimBenchSequenceTools** | `list_open_sequences`, `get_sequence_info`, `create_sequence`, `open_sequence`, `edit_animation`, `find_control_rigs`, `create_control_rig`, `set_character`, `set_base_animation`, `bake_base_animation_to_keys`, `remove_base_animation`, `set_playback_range`, `fit_playback_range`, `set_current_frame`, `add_second_character`, `set_character_placement`, `match_to_other_character`, `check_export`, `export_animation` |
| **AnimBenchPoseTools** | `list_controls`, `get_control_values`, `set_control_values`, `key_pose`, `get_keyed_frames`, `remove_keys`, `select_controls`, `copy_pose`, `paste_pose`, `mirror_pose`, `tween_pose`, `match_controls_to_animation` |
| **AnimBenchGroupAndLibraryTools** | `list_control_groups`, `select_control_group`, `create_control_group`, `create_starter_control_groups`, `delete_control_group`, `list_library_poses`, `apply_library_pose`, `save_pose_to_library` |
| **AnimBenchMotionTools** | `get_character_frame`, `key_poses`, `describe_pose`, `auto_pose` |
| **AnimBenchLayerTools** | `list_layers`, `add_layer`, `set_layer`, `solo_layer`, `remove_layer`, `make_variations`, `export_layers` |
| **AnimBenchInbetweenTools** | `start_inbetweening`, `review_motion` |

Tools that take a sequence use the AnimBench Sequence open in a tab when none is given, so the agent works on what you are looking at. `get_control_values` and `set_control_values` are the functions of the same name in [section 13](#13-python-scripting): the agent reads where controls are, changes them and keys the result.

**Tips**

- Have the sequence open before you ask. Then the agent doesn't have to find it.
- Name controls or groups when you can ("the Left Arm group", "foot_l_ik_ctrl"). The agent can also list them itself.
- Arms start on FK and legs on IK on the mannequin rigs. Ask for "the arm on IK" when you want the agent to place a hand.
- Agents are good at precise, repetitive edits (keying, mirroring, cleaning keys, checking) and at setting things up. Review what they key.

### Asking an agent to animate

The agent can also make a motion itself from a description: it is the animator, and AnimBench gives it the tools to see the body and key it. Nothing is generated by a model trained on motion: the agent plans the beats from what it knows about movement and keys them as you would.

- **The motion tools** work in body terms instead of raw transforms. `get_character_frame` gives the character's directions (forward, left, up), its standing pose, limb lengths and which controls move each body part. `key_poses` keys a run of poses in one undo step, with each control moved (`move` [forward, left, up] cm), placed (`to`, from the character's origin on the floor) or turned (`turn`: bend, lean, twist in degrees). `copy_from` repeats another frame's pose for holds and loops. `describe_pose` tells the agent where the body ended up: feet lifted or planted, which way the pelvis, chest and head face, how far the torso bends, knee and elbow bends, balance. Over several frames it also reports planted feet that slide and feet that go through the floor.
- **Reaches**: `auto_pose` is **Pose > Auto Pose** ([Auto Pose](#auto-pose)). The agent places the hand, or gives a target in body terms, and AnimBench places the hips, spine, clavicle and head around it on the Auto-pose layer. The agent doesn't have to work out the bend itself.
- **The skill**: AnimBench registers an agent skill, `AnimBenchAnimateFromDescriptionSkill`. Agents that support skills (the AI Assistant, Unreal MCP clients) read it before they animate. It covers setting up with a real Control Rig, planning the timing at the frame rate (anticipation, airtime, follow-through, walk and run cycles), keying the beats, checking with `describe_pose`, loops, and using the result as a base layer.
- **Variations**: `make_variations` is the Make Variations command ([Layers and variations](#layers-and-variations)). The agent can make the variations, look at each one, refine one by keying on its layer, or make one by hand on a new layer. Layers are given by index or by name.
- **As a base layer**: ask the agent to make the motion in its own sequence and export it, then use it as the base animation of the sequence you are working in (`set_base_animation`). Your keys then layer on top of it.

What you get is a blocked-in motion with the right beats and timing, not a finished animation. Work on it like any first pass: the tween tools, the Pose Library and your own keys.

Use a rig made for animating (CR_Mannequin_Body, or one from **Create Control Rig**): on the Basic FK rig the motion tools work, but the feet cannot stay planted.

### Asking an agent to in-between

Key the poses that matter (the extremes, the contacts, the poses that tell the story) at the frames you want, then ask the agent to in-between them. It fills the frames between your key poses the way an animator adds breakdowns: what leads and what follows, the arcs that hands, feet and the head travel on, the spacing (slow out of a pose, fast through the middle, slow into the next), and planted feet that stay put. Your key poses and their timing never change.

- `start_inbetweening` is **Layers > Start In-betweening** ([Layers and variations](#layers-and-variations)): a layer held still on every key pose. The agent keys only on it, so turning it off shows your plain curves again and deleting it takes the in-betweens away. On this layer `key_poses` refuses a key pose's frame and the IK/FK switches.
- `key_poses` takes `between` for a breakdown: every control part way from one key pose to the next (`amount` 0.5: halfway; lower: closer to the first pose), with a control's own `amount` to make it lag or lead, then the usual moves and turns to put it on an arc.
- `review_motion` tells the agent, gap by gap, how far each body part travels, how far its path bows off a straight line and when it is fastest. It notes paths in a straight line, everything moving fastest at the same frame (no overlap) and even spacing, and it finds pops, planted feet that slide, feet through the floor and limbs stretched past their length.
- The skill `AnimBenchInbetweenSkill` tells the agent how to plan each gap, key the breakdowns, review and fix, and what to tell you at the end.

The in-betweens come from the agent you connect, not from a model in AnimBench. Whether what it makes can be used commercially depends on that agent and its terms, so check them before you ship.

## 16. Packaging your game

AnimBench is an editor-only plugin. When you cook or package your project:

- **AnimBench Sequence assets are left out automatically**, even with "cook everything" settings. They are work files, like a source file.
- **The Animation Sequences you exported are normal game assets** and are packaged like any other animation.

Keep the plugin enabled in the project. It does not add code or content to your game.

## 17. Troubleshooting

**The viewport says "No character yet" or that the Preview Mesh could not be loaded.**
Pick a Preview Mesh in the Details panel. If the mesh was moved or deleted, pick it again from its new place.

**A message says the Control Rig "cannot be used" and the Basic FK rig is used instead.**
The message gives the reason: the rig could not be loaded, is a rig module, has no Backwards Solve event, or does not fit the mesh. Pick another rig, or use the FK rig.

**The rig picker says no Control Rig is made for this skeleton.**
Your project has no rig made for that skeleton. Click **Create Control Rig** to make one (see [Creating a Control Rig](#creating-a-control-rig)), use the Basic FK rig, or try a rig from "Rigs made for other skeletons".

**Export says the target uses a different skeleton.**
An existing Animation Sequence can only be overwritten by an export for the same skeleton. Choose a new asset name instead.

**`export_to_anim_sequence` returns False in Python.**
Open the sequence's AnimBench tab first (`unreal.AssetEditorSubsystem.open_editor_for_assets`). The Output Log says why the export failed.

**Moving a control does not create a key.**
Check that auto-key is on in the timeline toolbar. AnimBench turns it on when the tab opens, but you can turn it off.

**After switching to a mesh with a different skeleton, my keys are gone.**
A rig made for one skeleton cannot drive another, so the Control Rig track was rebuilt. Undo (Ctrl+Z) brings the old mesh, rig and keys back.

**A key pose I added after in-betweening does not look the way I keyed it.**
The In-betweens layer is held still only on the key poses there were when it started, so its in-betweens still add to a key pose added later. Delete the layer and start in-betweening again (or ask the agent to), so the new key pose is held still too.

**An agent connected through Unreal MCP says it can't see AnimBench, or takes screenshots instead.**
Choose **Tools > Write Agent Instructions (AnimBench)** and restart the agent (see [Turning it on](#turning-it-on)). For an agent already running, say: "Use the Unreal MCP `list_toolsets` tool and the AnimBench toolsets; start with `list_open_sequences`."

## 18. Known limitations

- Unreal Engine 5.8, Windows only.
- At most two characters per AnimBench Sequence (a paired animation, see [chapter 10](#10-paired-animations-two-characters)). AnimBench does not write a Contextual Animation Scene asset for a pair. Contacts are made with Match to Other Character, which keys them; there are no live constraints that keep following the other character when it changes later (match again after changing it).
- Epic's Anim Layers panel does not work with AnimBench Sequences (it is built for Level Sequences). Use AnimBench's **Layers** menu or the Animation track under the rig instead (see [section 7](#7-animating-on-top-of-an-existing-animation)).
- Exporting is not an undo step.
- Notifies do not play while you scrub or play the timeline in AnimBench (no sounds or effects); they show as items on the Notifies track and fire in the exported animation.
- Onion skin ghosts are hidden while the timeline plays, and trajectories are drawn for up to 12 selected controls. The first time ghosts appear in an editor session, Unreal compiles their see-through material, so they can show plain for a moment.
- The tween shortcuts (Home, End, U) work while the viewport has focus, not while the timeline has it. With the timeline focused, **U** is Sequencer's own shortcut for its **Keyed** filter, which hides every track without keys (the filter button turns red); press U again in the timeline, or untick Keyed in the filter menu, to show them again.
- A Transform track that moves the character away from the origin makes the Control Rig controls draw where the character would be at the origin: outside the level editor, Epic's Control Rig editing assumes an unmoved mesh. To move the character, key the rig's root control instead.
- Preview scene profiles are Unreal's and shared with the other asset editors. Turning the light with **L** + drag is saved into the profile, and **Reset Profile** in the Preview Scene Settings panel does not reset the light's direction; to undo it, turn the light back, or edit `DirectionalLightRotation` in `Config/DefaultEditor.ini` (the default is Pitch -40, Yaw -67.5).
- The character cannot be turned on a turntable, as in the Animation editor: Epic's Control Rig controls only line up with an unturned mesh outside the level editor. Orbit the camera instead (Alt + drag).
- Running several AnimBench Python calls in one go (one script, one editor tick) can put them in a single undo step: Sequencer finishes its own updates on the next tick.

---

AnimBench © 2026 Job Studios. Released under the MIT License; see `LICENSE`.
