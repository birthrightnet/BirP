# BirP test harness

An automated smoke-test harness for the Windows build ([issue #58](https://github.com/Shiryou/BirP/issues/58)).
It launches the deployed game, drives it with real mouse clicks like a player,
captures each screen, checks that screens change as expected, and reports crashes
or log errors.

## What it does today

- Launches `WINBR.EXE` from the install dir and waits for the game window.
- Captures the game's screen to PNG at each step.
- Clicks the window (real cursor moves and button presses, because the game reads
  the mouse by polling, not by window messages).
- Compares screens to confirm a click actually changed something.
- Watches `winbr.log` for errors and `Fatal.err` for crashes.
- Writes a per-run folder with screenshots, a run log, and a pass/fail report.
- Starts every run with no Adventures Only party or inventory, and puts the
  player's `advscn.dat` and `advinv.dat` back afterwards.

The first scenario, `boot-and-menus`, boots the game to the title screen, advances
through the attract loop to the main menu, checks that the window title and the main
menu both show the BirP version, then walks the top-level menu screens: it
opens Begin New Game (the game-type select panel) and backs out, opens Load Saved
Game (the load dialog) and backs out, opens Options and steps through all six
settings tabs (Game, Battle, Adventure, Music & Sound, Screen, Game Speed), opens and
closes the Help submenu, and finally quits from the menu through the confirmation
dialog - screenshotting and verifying each transition, and checking that the game
exits cleanly. (Multiplayer is skipped: from the boot menu it either does nothing or
drops into connection setup that is hard to back out of; it belongs to a later
in-game scenario.)

Four more scenarios cover the failures that happen when a new game is started
while one is already running (issues #9, #12, #13, #31). They share
`scenarios\adventure-route.ps1`, which knows how to reach the main menu, open the
game-type panel, enter Adventures Only, and launch an adventure:

- `new-game-adventures-only` - Adventures Only started from an Adventures Only
  game (#9). Menu-only and quick. It only reproduces with no `advscn.dat`: with
  that file present the game reconnects the party list and the bug is hidden.
  Every run now starts that way (see above), so nothing needs deleting by hand.
- `new-game-tutorial-from-adventure` - a Tutorial started from inside a running
  adventure (#13).
- `new-game-battles-from-adventure` - Battles Only started from inside a running
  adventure (#12). **Only reproduces while combat is live.** The scenario opens
  the game menu from exploration, so whether the party is engaged depends on when
  the enemies reach it; run it more than once.
- `new-game-expert-from-adventure` - an Expert Full Game started from inside a
  running adventure ([#31](https://github.com/Shiryou/BirP/issues/31)). Also
  checks the left window comes back, by clicking a playable realm and confirming
  the regent choices fill it in. It shortens the wait for the adventure scene so
  it acts while the party is still alive: left to settle on its own, a scene
  under attack only reaches a stable frame once the party is dead.

`battles-only-gorgon-report` covers the Battles Only battle report
([issue #55](https://github.com/Shiryou/BirP/issues/55)). It selects the Defeat
the Gorgon lesson, fights it, and captures the report so the enemy naming can be
read. Neither side advances unless commanded, so it retreats to end the battle;
the defeat text names the same realm the victory text would. It also picks
scenario 1 before scenario 30, because the game remembers the lesson you last
chose between sessions and a run starting on 30 could not tell a successful
click from a missed one.

`new-game-menu-hotkeys` covers the Begin New Game panel's underlined letters
([issue #54](https://github.com/Shiryou/BirP/issues/54)). It presses C for Cancel
first and only then A for Adventures Only. The C step is the control: it proves
the game is reading keys at all, so a failure on A cannot be mistaken for a test
that never delivered the key.

`adventure-carry-limit` covers how many different kinds of thing a character can
carry ([issue #60](https://github.com/Shiryou/BirP/issues/60)). It is the first
scenario to drive the F11 debug test window: it starts an adventure, presses the
"Fill the carry limit" action, and reads the reported number back out of the log,
then opens and scrolls the full inventory. Needs a DEBUG WIN build.

A further scenario, `load-saved-game`, is a regression test for the load path
([issue #132](https://github.com/Shiryou/BirP/issues/132)). It loads the first
saved game from the main menu, checks the realm map came up and the game button
still works, then loads a second time without quitting and checks the same
things again. The second load is the point: a screen region left unbalanced by
the first load shows up on the second pass, not the first. It needs at least one
file in `<install>\SaveGame` and says so plainly if there is none.

`realm-spell-caster-level` covers realm spells above the ruler's caster level
([issue #91](https://github.com/birthrightnet/BirP/issues/91)). It starts an
Expert game as Ilien with Rogr Aglondier, a level 3 wizard, and opens Realm
Spell on Ilien's own province. Clicking Legion of the Dead or Death Plague must
change nothing. Clicking Alchemy must open its options, which proves the clicks
land on the list.

`realm-holding-limits` covers the starting holdings
([issue #68](https://github.com/birthrightnet/BirP/issues/68)). It starts an
Expert game as Ilien and presses the F11 "Check holding limits" action, which
adds up every province's law, temple, guild and source levels. No province may
hold more than its level, or more sources than its magic level. Needs a DEBUG
WIN build.

`realm-ally-triggers` covers computer allies declaring war
([issue #96](https://github.com/birthrightnet/BirP/issues/96)). It starts an
Expert game as Ilien and presses the F11 "Check ally triggers" action. For each
realm, a trigger aimed at hated neighbours must pick nobody when every other
realm is a full ally, and must pick a neighbour when every other realm is
neutral. Needs a DEBUG WIN build.

`level-items` covers items that raise a character's level
([issue #67](https://github.com/birthrightnet/BirP/issues/67)). It starts an
adventure and presses the F11 "Check level items" action twice, once exploring
and once in a fight. The action puts each level increasing item on and off the
adventurers, and on another character when no adventurer can use it, checking
THAC0, hit points and spells; it also levels a character up while carrying one,
and lights and puts out the Candle of Invocation. It reads the result from the
log. `level-item-drop` drops an Ioun Fist by hand from the priest's inventory
mid-adventure and checks the spells it allowed are forgotten and cannot be cast
from the hot bar. `level-items-battle` runs the same check on a Battles Only
battlefield, where the Candle really works. All three need a DEBUG WIN build.

`Invoke-BirpClick -Right` clicks the right button, which opens a party
member's inventory from their portrait.

All of the new-game scenarios are written to fail loudly at the step that breaks: they check the
process is alive and no fresh `Fatal.err` exists after every risky click, and stop
rather than clicking on blindly into a dead game.

## Two run modes

- **Desktop** (default) - runs on this machine's own desktop. It works and is
  proven, but while a run is in progress it moves the real cursor and takes focus,
  so do not use the machine until it finishes.
- **VM** - runs the whole test inside a throwaway Windows virtual machine so your
  desktop is never touched. It provisions a guest from a Windows OS image, installs
  the game (official CD content + our patch) from the CD image via our installer,
  runs the scenario in the guest, and collects the results. **Not yet enabled** -
  deferred on host disk space and on making our installer scriptable. Running
  `-Mode VM` prints exactly what is still needed.

Both modes install/use the official game from the Birthright CD image. Only VM
mode needs the Windows OS image. See the working notes in
[bugs-and-enhancement-requests/docs-58-feature-automated-test-harness.md](../../bugs-and-enhancement-requests/docs-58-feature-automated-test-harness.md).

## Environment variables

Set these the same way as the build dependencies (user environment variables):

- `BIRTHRT_CD_ISO` - path to your Birthright game CD `.iso`. Used by both modes to
  install the official game content. Required for `-Install` and for VM mode.
- `BIRTHRT_WIN_ISO` - path to a Windows OS install `.iso`. VM mode only. Desktop
  mode ignores it.
- `BIRTHRT_INSTALL_DIR` - existing variable; the game install dir Desktop mode
  tests against (default `C:\Sierra\BIRTHRT`).

## Requirements

- Windows with the game deployed (build and deploy first, e.g.
  `.\birp-dev\scripts\build-and-deploy-win-debug.ps1`).
- Windows PowerShell 5.1 or later. No other dependencies - the Win32 capture and
  input code compiles inline via `Add-Type`.

## Usage

From the `birp-dev\test-harness` folder:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File run-smoke-tests.ps1
```

Options:

- `-Mode <Desktop|VM>` - run mode (default `Desktop`).
- `-Scenario <name>` - run `scenarios\<name>.ps1` (default `boot-and-menus`).
- `-Install` - Desktop mode: install the game fresh from `BIRTHRT_CD_ISO` via our
  installer before testing (requires the scriptable installer - see docs-58).
- `-InstallDir <path>` - override the install dir (default: `BIRTHRT_INSTALL_DIR`
  env var, else `C:\Sierra\BIRTHRT`).
- `-CdIso <path>` / `-WinIso <path>` - override the CD / Windows images (default:
  the env vars above).
- `-ArtifactsRoot <path>` - where per-run folders go (default
  `..\build-artifacts\test-harness`).
- `-UpdateReferences` - capture/refresh the committed reference images instead of
  checking against them (see below).
- `-ReferenceThreshold <0..1>` - allowed fraction of differing pixels for a
  reference match (default `0.05`).
- `-ScaledReferenceThreshold <0..1>` - the same, for the rough check against a
  reference of another screen size (default `0.15`).
- `-KeepGame` - leave the game running after the scenario.

The exit code is `0` on pass, `1` on fail (`2` if a mode is not yet enabled).

## Reference images

A scenario can verify that a **static** screen still looks right, not just that it
changed. Such screens are captured as committed baselines under
`references\<scenario>\<screen>.png` and compared on each run (a mismatch beyond
`-ReferenceThreshold` fails the run). Only reference-check static screens - do not
baseline the animated attract/title loop.

- Create or refresh baselines: run once with `-UpdateReferences`, review the
  images under `references\`, and commit them.
- References are kept per screen size. `references\<scenario>\` holds the original
  set (taken at 1600x1200); a set taken at another size lives in
  `references\<scenario>\<width>x<height>\`, e.g. `references\boot-and-menus\1024x768\`.
  A run uses the set for its own window size when there is one.
- With no set for its size, a run falls back to a rough check against the original
  set (`-ScaledReferenceThreshold`) and says so in the log. It catches a wrong dialog
  or menu, but not which Options tab is showing. Only the game's 4:3 sizes work.
- To make a set for a new size, run once at that size with `-UpdateReferences`, then
  review the images before committing them. The original set is never touched.
- Refresh the references when a screen legitimately changes.

### Running on a smaller screen

The whole game window, title bar included, must fit on the screen, because the
harness clicks at real screen positions. On a 1920x1080 screen, use 1280x960, which
has its own set.

1. Start the game, open Options, then Screen. Set Resolution Mode to Modern and
   Resolution Preset to 1280x960. Click Done, then Quit and confirm.
2. Run the harness as usual. The log should say `References: the 1280x960 set.`

## Layout

- `run-smoke-tests.ps1` - entry point: mode dispatch, launch, run a scenario,
  write the report.
- `HarnessCore.psm1` - reusable primitives (env-var resolution, ISO mount, launch,
  find window, capture, wait-until-stable, click, compare, log/crash checks).
- `modes\VmMode.psm1` - VM run mode (scaffolded / deferred).
- `modes\InstallGame.psm1` - fresh install from the CD image via our installer
  (scaffolded / gated on a scriptable installer).
- `scenarios\*.ps1` - one scenario per file. Each defines
  `Invoke-BirpScenario -Ctx`.
- `references\<scenario>\*.png` - committed baseline images for static screens,
  with sets for other screen sizes in `references\<scenario>\<width>x<height>\`.

## Writing a scenario

A scenario is a script under `scenarios\` that defines one function:

```powershell
function Invoke-BirpScenario {
    param([hashtable]$Ctx)
    # $Ctx.Hwnd, $Ctx.Process, $Ctx.InstallDir, $Ctx.RunDir
    # Helpers: & $Ctx.Shot 'name' [$true] [@(fx,fy,fw,fh)]  |  & $Ctx.Assert $cond 'message'
    #          & $Ctx.Note 'text'  |  & $Ctx.ExpectExit
    #   Shot's 2nd arg $true also checks the shot against references\<scenario>\name.png;
    #     the optional 3rd arg limits that check to a sub-rectangle (fractions of the frame).
    #   ExpectExit tells the harness the scenario is about to quit the game on purpose,
    #     so a clean process exit is scored as a pass, not a crash.
    # Module functions: Wait-BirpStable, Invoke-BirpClick, Send-BirpKey,
    #                   Compare-BirpFrame, Compare-BirpFrameRegion, Get-BirpClientSize,
    #                   Get-BirpWindowTitle, Get-BirpDarkFraction,
    #                   Open-BirpDebugWindow, Invoke-BirpDebugAction, Get-BirpLogLines
}
```

Prefer fraction-based clicks (`-Fx`/`-Fy`, 0..1) so coordinates survive different
resolutions, and use `Wait-BirpStable` after an action instead of fixed sleeps -
the game runs at about 18 frames per second and screens take a moment to settle.

Three things learned bringing up the menu walk:

- **Reach a known screen by matching its reference, not by "did it change."** The
  title is an attract loop (title art, logos, a flaming-Gorgon intro). Clicking until
  the screen merely differs from the title can settle on an intermediate attract
  frame. `Invoke-BirpClickUntilReference` instead clicks until a region matches the
  committed screen (e.g. the main menu), so it stops only on the real target.
- **Press keys with `Send-BirpKey`, not by typing at the desktop.** The game reads
  the mouse by polling, so injected clicks always land. Typing only reaches a window
  holding real keyboard focus, which a test cannot count on getting, so a typed ESC
  is silently dropped. `Send-BirpKey` posts the key to the game window instead and
  the game reads it from the same place a typed key would land.
- **A key is only read by whatever is open on top.** Each menu, panel or message
  box takes over key handling while it is showing, and keys registered against the
  screen underneath are hidden until it closes. This is why F11 does not open the
  debug test window from a menu or a setup screen: it only answers inside a
  running adventure or battle scene, where nothing is open over the game. The same
  rule bites after a debug action reports its result - clear the box before
  pressing another key.
- **Find the debug window by walking the open windows, not by class lookup.** The
  usual Windows "find a window by its class" call does not see the game's own
  registered classes from another process here. `Open-BirpDebugWindow` enumerates
  instead, which works. Its buttons are then pressed by control id with
  `Invoke-BirpDebugAction`, and the action reports its result to `winbr.log` as
  well as on screen, so `Get-BirpLogLines` can read the answer back.
- **Compare a region, not the whole frame, while a scene is running.** An
  adventure carries on underneath any dialog - enemies close in, characters take
  hits - so a frame captured twenty seconds apart differs whether or not the thing
  you were testing worked. Check the rectangle the dialog occupied instead.
- **Only compare the map-free interior of a dialog when checking a transition.** The
  map behind the menu shield scrolls continuously, so a check region that includes
  it shows a few percent of diff even when nothing changed - enough to fake a
  transition that did not happen. Also guard multi-step branch walks: only proceed to
  the next branch once you have confirmed you are back on the menu, so a missed
  back-out cannot cascade (e.g. a stray click starting a real game).

## Planned

- A virtual-machine run mode so a test never touches your desktop, including a
  from-clean install of the official game plus the patch via our own installer.
- Deeper scenarios reached via a planned DEBUG WIN debug-window jump seam: the
  in-game realm screens (status, inventory, reports, actions, atlas), Multiplayer
  (only reachable in a game), adventures, and battles.
