# AnimBench tests

Internal, not shipped (`Docs/` is left out of the Fab package by `Config/FilterPlugin.ini`).

Each `test_<issue>_<what>.py` script checks one feature in the editor. It builds what it needs in its own folder under `/Game/_AnimBenchTest`, checks the results with numbers, and changes nothing else in the project. `abtest.py` holds the shared helpers.

## Running all of them

**From a command line** (the editor must be closed):

```
powershell -ExecutionPolicy Bypass -File Plugins\AnimBench\Docs\Tests\run_all.ps1
powershell -ExecutionPolicy Bypass -File Plugins\AnimBench\Docs\Tests\run_all.ps1 34 40      # only test_34_* and test_40_*
```

It starts the editor with `run_all.py`, runs every script one after another, writes the summary, quits, and removes `Content/_AnimBenchTest`. The summary is printed and saved to `<Project>/Saved/AnimBenchTests/summary.txt`; the exit code is 0 when everything passed. A full run takes several minutes; leave the editor window alone while it runs. Options: `-Editor <UnrealEditor.exe>` (default: UE 5.8 in Program Files), `-Project <.uproject>` (default: the project the plugin sits in), `-TimeoutMinutes` (default 60).

**In the editor:** Tools > Execute Python Script > `run_all.py`. The scripts run over the next few minutes, then a dialog shows the summary. To run only some of them, type into the Output Log's Cmd box: `py "<path>/run_all.py" 34 40`.

The summary lists each script with its checks and failures, every FAIL line, and a total, then `RESULT: PASS` or `RESULT: FAIL`. A script that raises, or takes longer than 15 minutes, is reported as ERROR and the run goes on with the next one.

## Running one

Tools > Execute Python Script > the script. It shows its PASS / FAIL lines in a dialog and leaves its assets open to look at. Delete `/Game/_AnimBenchTest` afterwards (don't save it).

## Content needed

The UE5 Mannequin from the Third Person template: `/Game/Characters/Mannequins` (SKM_Manny_Simple, SKM_Quinn_Simple, CR_Mannequin_Body and the Unarmed animations). Without it `run_all` stops and says so. The Python Editor Script Plugin must be enabled.

## Adding a test

1. Name it `test_<issue>_<what>.py`; `run_all` picks up every `test_*.py`.
2. Start like the others:

   ```python
   import abtest
   FOLDER = abtest.fresh_folder("/Game/_AnimBenchTest/<Name>")   # its own folder; deleted at the start of a run
   R = abtest.Results("AnimBench #<issue>: <what>")
   ```
3. Check with `R.check(name, ok, detail)` (numbers, not looks; say what was found in `detail`) and `R.note(text)`.
4. Anything that needs an AnimBench tab runs in steps over editor ticks: `abtest.run_steps([step, step, ...])`. The tab needs a few ticks to build its character, and Sequencer evaluates on the next tick, so set a frame in one step and read the pose in the next.
5. End with `R.finish(SHOW_DIALOG, "what is left open to look at")`. `run_all` waits for that call.
6. Find characters and rigs the way the existing scripts do (the skeletal mesh whose anim instance is a ControlRigLayerInstance), and call `abtest.close_animbench_tabs()` before opening your own sequence.
