<#
    Scenario: realm-ally-triggers  (issue #96)

    A computer realm could take a full ally's army on its border as a threat.
    That set off its raid trigger, and the ally then kept announcing a war on
    you that never started.

    Route:
      title/attract -> main menu
        -> Begin New Game -> Full Game -> Expert -> realm selection
        -> Ilien -> Begin Rule -> court -> Done -> domain turn
        -> F11 -> "Check ally triggers"                    <-- the measurement
        -> Ok -> game menu -> Quit -> Yes

    For every realm the debug action asks a "hated neighbour" trigger for a
    target, with the realm hating every other realm: with every other realm
    made its full ally nobody may be picked, and with every other realm
    neutral a neighbour must be. It then puts every status and opinion back.
    It logs each wrong target and a summary, which this scenario reads.

    Run against a DEBUG WIN build - the debug test window is a debug-build
    feature.
#>

. (Join-Path $PSScriptRoot 'adventure-route.ps1')

# --- Begin New Game: Full Game, then Expert (as realm-spell-caster-level) ------
$script:TYPE_FULLGAME_Y = 0.4979
$script:CMPLX_EXPERT_X  = 0.5031
$script:CMPLX_EXPERT_Y  = 0.6146

# --- Realm selection: Ilien, then the first regent's Begin Rule ----------------
$script:REALM_ILIEN_X   = 0.6469
$script:REALM_ILIEN_Y   = 0.8958
$script:BEGIN_RULE_X    = 0.2094
$script:BEGIN_RULE_Y    = 0.6708
$script:LEFT_PANEL_REGION = @(0.0, 0.12, 0.20, 0.76)

# --- Court screen: Done --------------------------------------------------------
$script:COURT_DONE_X    = 0.4969
$script:COURT_DONE_Y    = 0.9375

# DBGWIND_CTL_ALLY_TRIGGERS_BTN in DBGWIND.CPP.
$script:DBG_ALLY_TRIGGERS_BTN = 4118

# The Ok button on the in-game box a debug action reports its result in.
$script:DEBUG_OK_X = 0.447
$script:DEBUG_OK_Y = 0.394

# --- In-game menu: Quit and its Yes (as boot-and-menus) -------------------------
$script:MENU_QUIT_X     = 0.46
$script:MENU_QUIT_Y     = 0.90
$script:QUIT_YES_X      = 0.345
$script:QUIT_YES_Y      = 0.44

function Exit-BirpAllyTriggersGame {
    <# Quit from the game menu. #>
    param([Parameter(Mandatory)][hashtable]$Ctx)

    & $Ctx.Note "Opening the game menu and quitting ..."
    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:GAMEBTN_X -Fy $script:GAMEBTN_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 15
    $null = & $Ctx.Shot 'game-menu'
    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:MENU_QUIT_X -Fy $script:MENU_QUIT_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 15
    $null = & $Ctx.Shot 'quit-confirm'
    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:QUIT_YES_X -Fy $script:QUIT_YES_Y
    & $Ctx.ExpectExit
}

function Invoke-BirpScenario {
    param([Parameter(Mandatory)][hashtable]$Ctx)

    $null = Enter-BirpMainMenu -Ctx $Ctx

    # 1. New Expert game.
    $panel = Open-BirpGameTypePanel -Ctx $Ctx -Label 'game-type'
    if ($null -eq $panel) { & $Ctx.Note "Cannot continue: the game-type panel did not open."; return }

    & $Ctx.Note "Choosing Full Game, then Expert ..."
    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:TYPE_X -Fy $script:TYPE_FULLGAME_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 20
    $cmplx = & $Ctx.Shot 'complexity'
    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:CMPLX_EXPERT_X -Fy $script:CMPLX_EXPERT_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 120 -RequiredStableFrames 4
    $charsel = & $Ctx.Shot 'realm-selection'
    if (-not (Test-BirpAlive -Ctx $Ctx -What "Starting an Expert Full Game")) { return }
    $inSel = ((Compare-BirpFrame -PathA $cmplx -PathB $charsel) -gt 0.30)
    & $Ctx.Assert $inSel "Expert opened realm selection."
    if (-not $inSel) { return }

    # 2. Ilien, then into the domain turn.
    & $Ctx.Note "Choosing Ilien ..."
    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:REALM_ILIEN_X -Fy $script:REALM_ILIEN_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 20
    $regents = & $Ctx.Shot 'ilien-regents'
    $filled = Compare-BirpFrameRegion -PathA $charsel -PathB $regents -Region $script:LEFT_PANEL_REGION
    & $Ctx.Assert ($filled -gt 0.10) ("Ilien filled the left window with its regents ({0:P1} change)." -f $filled)
    if ($filled -le 0.10) { return }

    & $Ctx.Note "Begin Rule, then leave the court ..."
    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:BEGIN_RULE_X -Fy $script:BEGIN_RULE_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 120 -RequiredStableFrames 4
    $court = & $Ctx.Shot 'court'
    if (-not (Test-BirpAlive -Ctx $Ctx -What "Beginning rule")) { return }
    $inCourt = ((Compare-BirpFrame -PathA $regents -PathB $court) -gt 0.30)
    & $Ctx.Assert $inCourt "Begin Rule opened the court."
    if (-not $inCourt) { return }

    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:COURT_DONE_X -Fy $script:COURT_DONE_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 60 -RequiredStableFrames 3
    $map = & $Ctx.Shot 'domain-turn'
    $onMap = ((Compare-BirpFrame -PathA $court -PathB $map) -gt 0.30)
    & $Ctx.Assert $onMap "Done left the court for the domain turn."
    if (-not $onMap) { return }

    # 3. The measurement.
    $mark = Get-Date
    Start-Sleep -Seconds 1      # log timestamps are whole seconds; do not race them

    $dbg = Open-BirpDebugWindow -Hwnd $Ctx.Hwnd -TimeoutSec 20
    & $Ctx.Assert ($null -ne $dbg) "The F11 debug test window opened."
    if ($null -eq $dbg) { return }

    $pressed = Invoke-BirpDebugAction -DebugHwnd $dbg -ControlId $script:DBG_ALLY_TRIGGERS_BTN
    & $Ctx.Assert $pressed "Pressed the Check ally triggers button."
    if (-not $pressed) { return }

    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 30
    $null = & $Ctx.Shot 'ally-triggers'
    if (-not (Test-BirpAlive -Ctx $Ctx -What "Checking the ally triggers")) { return }

    $reported = Get-BirpLogLines -InstallDir $Ctx.InstallDir -SinceTime $mark -Pattern 'issue-96'
    foreach ($line in $reported) { & $Ctx.Note $line }

    $checked = -1; $wrong = -1
    foreach ($line in $reported) {
        if ($line -match 'summary: (\d+) realms checked, (\d+) trigger targets wrong') {
            $checked = [int]$Matches[1]; $wrong = [int]$Matches[2]
        }
    }
    & $Ctx.Assert ($checked -gt 20) ("The check ran over every realm ({0} realms)." -f $checked)
    & $Ctx.Assert ($wrong -eq 0) ("No trigger aimed at a full ally ({0} wrong)." -f $wrong)

    & $Ctx.Note "Dismissing the result box ..."
    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:DEBUG_OK_X -Fy $script:DEBUG_OK_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 20
    $null = & $Ctx.Shot 'result-dismissed'
    if (-not (Test-BirpAlive -Ctx $Ctx -What "Dismissing the result box")) { return }

    Exit-BirpAllyTriggersGame -Ctx $Ctx
    & $Ctx.Note "realm-ally-triggers scenario steps complete."
}
