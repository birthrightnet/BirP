<#
    Scenario: level-items-battle  (issue #67)

    The Candle of Invocation only works on a battlefield: lit by a priest it
    adds two levels, and putting it out takes them back. This runs the F11
    "Check level items" action in the middle of a real Battles Only battle, so
    the candle is tested on the field rather than with the battle flag set by
    hand, and every other level item is tried on characters from the roster.

    Route:
      title/attract -> main menu
        -> Begin New Game -> Battles Only -> battle setup screen
        -> scenario 1, then scenario 30 -> Fight -> the battlefield
        -> F11 -> "Check level items"                 <-- the measurement
        -> Retreat -> OK

    Reuses the route and coordinates of battles-only-gorgon-report.

    Run against a DEBUG WIN build - the debug test window is a debug-build
    feature.
#>

. (Join-Path $PSScriptRoot 'battles-only-gorgon-report.ps1')

# DBGWIND_CTL_LEVEL_ITEMS_BTN in DBGWIND.CPP.
$script:DBG_LEVEL_ITEMS_BTN = 4114

# The Ok button on the in-game box a debug action reports its result in.
$script:DEBUG_OK_X = 0.447
$script:DEBUG_OK_Y = 0.394

function Invoke-BirpScenario {
    param([Parameter(Mandatory)][hashtable]$Ctx)

    $null = Enter-BirpMainMenu -Ctx $Ctx

    $panel = Open-BirpGameTypePanel -Ctx $Ctx -Label 'game-type'
    if ($null -eq $panel) { & $Ctx.Note "Cannot continue: the game-type panel did not open."; return }

    & $Ctx.Note "Choosing Battles Only ..."
    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:TYPE_X -Fy $script:TYPE_BATTLE_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 30

    $before = & $Ctx.Shot 'describe-0'
    for ($i = 1; $i -le 8; $i++) {
        Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:DESCRIBE_BTN_X -Fy $script:DESCRIBE_BTN_Y
        $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 15
        $after = & $Ctx.Shot "describe-$i"
        $moved = Compare-BirpFrame -PathA $before -PathB $after
        $before = $after
        if ($moved -lt 0.01) { break }
    }
    $setup = & $Ctx.Shot 'battle-setup'
    if (-not (Test-BirpAlive -Ctx $Ctx -What "Starting the Battles Only game")) { return }

    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:SCENARIO1_X -Fy $script:SCENARIO1_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 20
    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:SCENARIO30_X -Fy $script:SCENARIO30_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 20
    $picked = & $Ctx.Shot 'gorgon-scenario-selected'

    & $Ctx.Note "Clicking Fight ..."
    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:FIGHT_X -Fy $script:FIGHT_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 120 -RequiredStableFrames 3
    $field = & $Ctx.Shot 'battlefield'
    if (-not (Test-BirpAlive -Ctx $Ctx -What "Starting the Gorgon battle")) { return }
    $onField = ((Compare-BirpFrame -PathA $picked -PathB $field) -gt 0.30)
    & $Ctx.Assert $onField "The battle loaded."
    if (-not $onField) { return }

    $mark = Get-Date
    Start-Sleep -Seconds 1
    $dbg = Open-BirpDebugWindow -Hwnd $Ctx.Hwnd -TimeoutSec 20
    & $Ctx.Assert ($null -ne $dbg) "The F11 debug test window opened on the battlefield."
    if ($null -eq $dbg) { return }
    $pressed = Invoke-BirpDebugAction -DebugHwnd $dbg -ControlId $script:DBG_LEVEL_ITEMS_BTN
    & $Ctx.Assert $pressed "Pressed the Check level items button."
    if (-not $pressed) { return }
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 60
    $null = & $Ctx.Shot 'level-items-battle'
    if (-not (Test-BirpAlive -Ctx $Ctx -What "Checking level items on the battlefield")) { return }

    $state = ''; $candle = $false; $raised = -1; $items = -1; $failed = -1
    foreach ($line in (Get-BirpLogLines -InstallDir $Ctx.InstallDir -SinceTime $mark -Pattern 'issue-67')) {
        & $Ctx.Note $line
        if ($line -match 'state: (.+)$') { $state = $Matches[1] }
        if ($line -match 'Candle of Invocation \(on a battlefield\): PASS') { $candle = $true }
        if ($line -match 'summary: \d+ checks, (\d+) of (\d+) items raised a level, .+, (\d+) failed checks') {
            $raised = [int]$Matches[1]; $items = [int]$Matches[2]; $failed = [int]$Matches[3]
        }
    }
    & $Ctx.Assert ($state -match 'battlefield yes') "The check ran on the battlefield ($state)."
    & $Ctx.Assert $candle "The Candle of Invocation passed, lit and put out on the battlefield."
    & $Ctx.Assert (($items -gt 0) -and ($raised -eq $items)) ("Every level item raised a roster character's level ({0} of {1})." -f $raised, $items)
    & $Ctx.Assert ($failed -eq 0) ("Every check passed ({0} failed)." -f $failed)

    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:DEBUG_OK_X -Fy $script:DEBUG_OK_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 20

    & $Ctx.Note "Retreating to end the battle ..."
    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:RETREAT_X -Fy $script:RETREAT_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 20
    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:CONFIRM_X -Fy $script:CONFIRM_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 60
    $null = & $Ctx.Shot 'after-retreat'
    $null = Test-BirpAlive -Ctx $Ctx -What "Retreating from the battle"
    & $Ctx.Note "level-items-battle scenario steps complete."
}
