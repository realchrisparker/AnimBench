# AnimBench

A free Unreal Engine editor plugin for authoring character animation inside the engine. Standalone: it uses only the engine and engine plugins.

Status: Phase 0 spike works (v0.1.0). Target engine: 5.8. See [Docs/Phase0_Notes.md](Docs/Phase0_Notes.md).

## What it does

Create an **AnimBench Sequence** in the Content Browser and double-click it. A dedicated tab opens with the character and a Sequencer timeline, with no level involved:

```
+---------------------------+-----------+
|         Viewport          |  Details  |
+---------------------------+-----------+
|         Timeline (Sequencer)          |
+---------------------------------------+
```

Click a Control Rig control in the viewport, drag its gizmo, and it is keyed into the timeline. The asset stores the keys and the Sequencer state, so it can be saved, reopened and tweaked later.

The Control Rig is always a **layer** (additive), so an existing animation can sit under it: use Add on the Character in the timeline, add an Animation track and drop an Animation Sequence on it. **Export** bakes the result (animation plus rig) into an Animation Sequence asset; pick an existing one to overwrite it. See [Docs/Phase1_Notes.md](Docs/Phase1_Notes.md).

## Try it

1. Enable the plugin (it is found in `Plugins/`).
2. Project Settings > Plugins > AnimBench: set a default Preview Mesh and Control Rig for new assets (optional; otherwise set them in the asset's Details panel, and a basic FK rig is used when no rig is set).
3. In the Content Browser, use Add to create an AnimBench Sequence (registered under Animation; not yet checked in the menu), then double-click it.

## Module

`AnimBenchAuthoring` is Editor-type, so nothing ships in a game build.

## Later, not part of the proof of concept

- Import an existing AnimSequence as a base layer with one click.
- The editor scripting tools (blend spaces, anim Blueprint graphs, notifies, physics assets, lint and reports) as a second Editor module.

## Naming

- Brand and plugin: `AnimBench`
- Class prefix: `AB`
- Authoring asset: `UAnimBenchSequence`, shown as "AnimBench Sequence"
- Log category: `LogAnimBench`

## Status

- [x] Plugin and module scaffold
- [x] Phase 0 spike: asset, factory and editor tab; pose with gizmos, key, scrub, save and reopen
- [x] Layered Control Rig and export to AnimSequence (Phase 1, partly checked: see Docs/Phase1_Notes.md)
- [x] License (proprietary, all rights reserved: see `LICENSE`), file headers, placeholder icon (`Resources/Icon128.png`)
- [ ] Final icon, user manual and Fab listing
- [ ] Remaining work, ranked: see [Docs/Features.md](Docs/Features.md)
