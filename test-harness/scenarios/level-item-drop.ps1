<#
    Scenario: level-item-drop  (issue #67)

    A level item raises a character's level while carried. Dropping it by hand
    mid-adventure must take the levels, THAC0 and hit points back, and forget
    memorised spells beyond the slots left and clear them from the hot bar.

    Route:
      title/attract -> main menu
        -> Begin New Game -> Adventures Only -> site screen
        -> pick a party -> Done -> adventure scene
        -> F11 -> "Set up a level item drop"   (Ioun Fist to the priest, every
                                                 spell memorised, the extra one
                                                 on hot box 1)
        -> right-click the priest's portrait -> Magic Items -> the Ioun Fist
        -> Drop -> Done                          <-- dropped by hand
        -> F11 -> "Check the level item drop"   <-- the measurement

    The party is the first three on the site screen; the priest, Temias
    Coumain, is the third portrait. Coordinates are fractions of the client
    area, measured on 1600x1200 captures.

    Run against a DEBUG WIN build - the debug test window is a debug-build
    feature.
#>

. (Join-Path $PSScriptRoot 'adventure-route.ps1')

# DBGWIND_CTL_SETUP_DROP_BTN and DBGWIND_CTL_CHECK_DROP_BTN in DBGWIND.CPP.
$script:DBG_SETUP_DROP_BTN = 4115
$script:DBG_CHECK_DROP_BTN = 4116

# The Ok button on the in-game box a debug action reports its result in.
$script:DEBUG_OK_X = 0.447
$script:DEBUG_OK_Y = 0.394

# The portrait of the third party member, bottom left.
$script:PORTRAIT3_X = 0.035
$script:PORTRAIT3_Y = 0.900

# Inventory screen: Magic Items, list rows (first at 0.348, every 0.0417),
# the Drop button (the second action button on the Magic Items list), Done.
$script:INV_MAGIC_X    = 0.252
$script:INV_MAGIC_Y    = 0.4025
$script:INV_ROW_X      = 0.494
$script:INV_ROW0_Y     = 0.3483
$script:INV_ROW_STEP   = 0.0417
$script:INV_DROP_X     = 0.252
$script:INV_DROP_Y     = 0.669
$script:INV_DONE_X     = 0.691
$script:INV_DONE_Y     = 0.783
$script:INV_LIST_REGION = @(0.344, 0.325, 0.375, 0.250)
$script:INV_NAME_REGION = @(0.345, 0.26, 0.37, 0.04)
# Hot box 1, bottom left of the inventory screen, where the setup put the extra spell.
$script:INV_HOTBOX1_REGION = @(0.178, 0.7625, 0.041, 0.033)

function Invoke-BirpScenario {
    param([Parameter(Mandatory)][hashtable]$Ctx)

    $null = Enter-BirpMainMenu -Ctx $Ctx

    $panel = Open-BirpGameTypePanel -Ctx $Ctx -Label 'game-type'
    if ($null -eq $panel) { & $Ctx.Note "Cannot continue: the game-type panel did not open."; return }

    $site = Enter-BirpAdventuresOnly -Ctx $Ctx
    if (-not (Test-BirpAlive -Ctx $Ctx -What "Starting the Adventures Only game")) { return }
    $onSite = ((Compare-BirpFrame -PathA $panel -PathB $site) -gt 0.30)
    & $Ctx.Assert $onSite "Adventures Only opened the adventure site screen."
    if (-not $onSite) { return }

    $scene = Start-BirpAdventure -Ctx $Ctx -SceneTimeoutSec 40 -SceneStableFrames 2
    if (-not (Test-BirpAlive -Ctx $Ctx -What "Launching the adventure")) { return }
    if ($null -eq $scene) { & $Ctx.Note "Cannot continue: the adventure scene did not load."; return }

    # --- Set up: the priest gets an Ioun Fist and memorises the extra spell ---
    $mark = Get-Date
    Start-Sleep -Seconds 1
    $dbg = Open-BirpDebugWindow -Hwnd $Ctx.Hwnd -TimeoutSec 20
    & $Ctx.Assert ($null -ne $dbg) "The F11 debug test window opened inside the adventure."
    if ($null -eq $dbg) { return }
    $pressed = Invoke-BirpDebugAction -DebugHwnd $dbg -ControlId $script:DBG_SETUP_DROP_BTN
    & $Ctx.Assert $pressed "Pressed Set up a level item drop."
    if (-not $pressed) { return }
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 20

    $row = -1
    foreach ($line in (Get-BirpLogLines -InstallDir $Ctx.InstallDir -SinceTime $mark -Pattern 'drop-setup')) {
        & $Ctx.Note $line
        if ($line -match 'Ioun Fist row (\d+), extra spell memorised') { $row = [int]$Matches[1] }
    }
    & $Ctx.Assert (($row -ge 0) -and ($row -lt 5)) ("The priest got an Ioun Fist and memorised a spell only it allows (Fist on row {0})." -f $row)
    if (($row -lt 0) -or ($row -ge 5)) { return }

    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:DEBUG_OK_X -Fy $script:DEBUG_OK_Y
    $beforeInv = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 20
    $beforeInv = & $Ctx.Shot 'scene-with-fist'

    # --- Drop it by hand, as a player would ---
    & $Ctx.Note "Opening the priest's inventory (right-click the third portrait) ..."
    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:PORTRAIT3_X -Fy $script:PORTRAIT3_Y -Right
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 20
    $inv = & $Ctx.Shot 'priest-inventory'
    $opened = Compare-BirpFrame -PathA $beforeInv -PathB $inv
    & $Ctx.Assert ($opened -gt 0.20) ("The priest's inventory opened ({0:P1} frame change)." -f $opened)
    if ($opened -le 0.20) { return }

    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:INV_MAGIC_X -Fy $script:INV_MAGIC_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 20
    $magic = & $Ctx.Shot 'magic-items'
    $listed = Compare-BirpFrameRegion -PathA $inv -PathB $magic -Region $script:INV_LIST_REGION
    & $Ctx.Assert ($listed -gt 0.02) ("Magic Items listed the priest's magic items ({0:P1} list change)." -f $listed)

    # Pick the Fist's row. A click can land without registering (seen once at 1024x768);
    # Drop then drops whatever is selected instead, so confirm the row lit up first.
    $rowY = $script:INV_ROW0_Y + $row * $script:INV_ROW_STEP
    $rowRegion = @(0.35, ($rowY - 0.02), 0.37, 0.04)
    $lit = 0.0
    for ($try = 1; ($try -le 3) -and ($lit -le 0.02); $try++) {
        Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:INV_ROW_X -Fy $rowY
        $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 20
        $picked = & $Ctx.Shot 'fist-highlighted'
        $lit = Compare-BirpFrameRegion -PathA $magic -PathB $picked -Region $rowRegion
        if ($lit -le 0.02) { & $Ctx.Note ("The Ioun Fist row did not light up (click {0}), clicking again ..." -f $try) }
    }
    & $Ctx.Assert ($lit -gt 0.02) ("The Ioun Fist row is selected ({0:P1} row change)." -f $lit)
    if ($lit -le 0.02) { return }

    & $Ctx.Note "Dropping the Ioun Fist ..."
    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:INV_DROP_X -Fy $script:INV_DROP_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 20
    $dropped = & $Ctx.Shot 'fist-dropped'
    if (-not (Test-BirpAlive -Ctx $Ctx -What "Dropping the Ioun Fist")) { return }
    $gone = Compare-BirpFrameRegion -PathA $picked -PathB $dropped -Region $script:INV_LIST_REGION
    & $Ctx.Assert ($gone -gt 0.01) ("The Ioun Fist left the list ({0:P1} list change)." -f $gone)
    $cleared = Compare-BirpFrameRegion -PathA $picked -PathB $dropped -Region $script:INV_HOTBOX1_REGION
    & $Ctx.Assert ($cleared -gt 0.05) ("The forgotten spell left hot box 1 ({0:P1} change)." -f $cleared)

    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:INV_DONE_X -Fy $script:INV_DONE_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 20
    $null = & $Ctx.Shot 'back-to-scene'

    # --- Check what dropping it did ---
    $mark = Get-Date
    Start-Sleep -Seconds 1
    $dbg = Open-BirpDebugWindow -Hwnd $Ctx.Hwnd -TimeoutSec 20
    & $Ctx.Assert ($null -ne $dbg) "The F11 debug test window opened again after the drop."
    if ($null -eq $dbg) { return }
    $pressed = Invoke-BirpDebugAction -DebugHwnd $dbg -ControlId $script:DBG_CHECK_DROP_BTN
    & $Ctx.Assert $pressed "Pressed Check the level item drop."
    if (-not $pressed) { return }
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 20
    $null = & $Ctx.Shot 'drop-check-result'

    $passed = $false
    foreach ($line in (Get-BirpLogLines -InstallDir $Ctx.InstallDir -SinceTime $mark -Pattern 'issue-67')) {
        & $Ctx.Note $line
        if ($line -match 'drop-check: .+ PASS') { $passed = $true }
    }
    & $Ctx.Assert $passed "After the hand drop: levels, THAC0 and hit points are back, the extra spell is forgotten and its hot box casts nothing."

    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:DEBUG_OK_X -Fy $script:DEBUG_OK_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 20
    & $Ctx.Note "level-item-drop scenario steps complete."
}
