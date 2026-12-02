<#
    Scenario: level-items  (issue #67)

    Items that raise a character's level (Ioun stones, Librams, the Books)
    raised the number of spells but not THAC0, hit points, or the priest spell
    levels a character could choose. Taking the item off now also forgets
    memorised spells beyond the slots left.

    Route:
      title/attract -> main menu
        -> Begin New Game -> Adventures Only -> site screen
        -> pick a party -> Done -> adventure scene
        -> F11 -> "Check level items"                    <-- the measurement

    The debug action puts each level item (the Ioun Fist and Heart, both Books
    and the three Librams) on each adventurer and takes it off again, checking
    THAC0, hit points and spells at each step, plus the other uses of level:
    a magic user's strength in off-screen army battles, realm spell reach and
    assassination odds. An item no adventurer can use is
    tried on another character it suits. It logs each failed check and a
    summary, which this scenario reads.

    Run against a DEBUG WIN build - the debug test window is a debug-build
    feature.
#>

. (Join-Path $PSScriptRoot 'adventure-route.ps1')

# DBGWIND_CTL_LEVEL_ITEMS_BTN in DBGWIND.CPP.
$script:DBG_LEVEL_ITEMS_BTN = 4114

# The Ok button on the in-game box a debug action reports its result in.
$script:DEBUG_OK_X = 0.447
$script:DEBUG_OK_Y = 0.394

# DBGWIND_CTL_SPOT_ALL_BTN in DBGWIND.CPP: makes the party aware of every enemy,
# so it moves in to fight.
$script:DBG_SPOT_ALL_BTN = 4105

function Invoke-BirpLevelItemCheck {
    <#
      Press F11 -> "Check level items", read the summary from the log, assert
      it, and dismiss the result box. Returns the "state:" line it logged.
    #>
    param([Parameter(Mandatory)][hashtable]$Ctx, [Parameter(Mandatory)][string]$Label)

    $mark = Get-Date
    Start-Sleep -Seconds 1      # log timestamps are whole seconds; do not race them

    $dbg = Open-BirpDebugWindow -Hwnd $Ctx.Hwnd -TimeoutSec 20
    & $Ctx.Assert ($null -ne $dbg) "The F11 debug test window opened ($Label)."
    if ($null -eq $dbg) { return $null }

    $pressed = Invoke-BirpDebugAction -DebugHwnd $dbg -ControlId $script:DBG_LEVEL_ITEMS_BTN
    & $Ctx.Assert $pressed "Pressed the Check level items button ($Label)."
    if (-not $pressed) { return $null }

    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 30
    $null = & $Ctx.Shot "level-items-$Label"
    if (-not (Test-BirpAlive -Ctx $Ctx -What "Putting level items on and off ($Label)")) { return $null }

    $reported = Get-BirpLogLines -InstallDir $Ctx.InstallDir -SinceTime $mark -Pattern 'issue-67'
    foreach ($line in $reported) { & $Ctx.Note $line }

    $magic = -1; $reach = -1; $target = -1
    $state = $null; $checks = -1; $raised = -1; $items = -1; $priest = ''; $levelUp = ''; $candle = ''; $failed = -1
    foreach ($line in $reported) {
        if ($line -match 'state: (.+)$') { $state = $Matches[1] }
        if ($line -match 'other uses: battle magic power raised (\d+) times, realm spell reach (\d+), assassination level (\d+)') {
            $magic = [int]$Matches[1]; $reach = [int]$Matches[2]; $target = [int]$Matches[3]
        }
        if ($line -match 'summary: (\d+) checks, (\d+) of (\d+) items raised a level, priest spells (\w+ ?\w*), level-up (\w+ ?\w*), candle (\w+ ?\w*), (\d+) failed checks') {
            $checks = [int]$Matches[1]; $raised = [int]$Matches[2]; $items = [int]$Matches[3]
            $priest = $Matches[4]; $levelUp = $Matches[5]; $candle = $Matches[6]; $failed = [int]$Matches[7]
        }
    }

    & $Ctx.Assert ($checks -gt 0) ("The check ran ({0} character and item pairs, {1})." -f $checks, $Label)
    & $Ctx.Assert (($items -gt 0) -and ($raised -eq $items)) ("Every level item raised someone's level ({0} of {1}, {2})." -f $raised, $items, $Label)
    & $Ctx.Assert ($priest -eq 'unlocked') "A level item unlocked higher priest spells ($Label)."
    & $Ctx.Assert ($levelUp -eq 'checked') "A level-up while carrying a level item was checked ($Label)."
    & $Ctx.Assert ($magic -gt 0) ("A level item raised a magic user's strength in off-screen army battles ({0} times, {1})." -f $magic, $Label)
    & $Ctx.Assert ($reach -gt 0) ("A level item raised a realm spell's reach ({0} times, {1})." -f $reach, $Label)
    & $Ctx.Assert ($target -gt 0) ("A level item raised a target's level for assassination odds ({0} times, {1})." -f $target, $Label)
    & $Ctx.Assert ($candle -eq 'checked') "The Candle of Invocation was checked ($Label)."
    & $Ctx.Assert ($failed -eq 0) ("Every check passed ({0} failed, {1})." -f $failed, $Label)

    & $Ctx.Note "Dismissing the result box ..."
    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:DEBUG_OK_X -Fy $script:DEBUG_OK_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 20
    return $state
}

function Invoke-BirpScenario {
    param([Parameter(Mandatory)][hashtable]$Ctx)

    $null = Enter-BirpMainMenu -Ctx $Ctx

    $panel = Open-BirpGameTypePanel -Ctx $Ctx -Label 'game-type'
    if ($null -eq $panel) { & $Ctx.Note "Cannot continue: the game-type panel did not open."; return }

    $site = Enter-BirpAdventuresOnly -Ctx $Ctx
    if (-not (Test-BirpAlive -Ctx $Ctx -What "Starting the Adventures Only game")) { return }

    $onSite = ((Compare-BirpFrame -PathA $panel -PathB $site) -gt 0.30)
    & $Ctx.Assert $onSite "Adventures Only opened the adventure site screen."
    if (-not $onSite) { & $Ctx.Note "Cannot continue: not on the adventure site screen."; return }

    $scene = Start-BirpAdventure -Ctx $Ctx -SceneTimeoutSec 40 -SceneStableFrames 2
    if (-not (Test-BirpAlive -Ctx $Ctx -What "Launching the adventure")) { return }
    if ($null -eq $scene) { & $Ctx.Note "Cannot continue: the adventure scene did not load."; return }

    # 1. Exploring: no fight going on.
    $state = Invoke-BirpLevelItemCheck -Ctx $Ctx -Label 'exploring'
    if ($null -eq $state) { return }
    & $Ctx.Assert ($state -match 'adventure combat no') "The first check ran while exploring ($state)."

    # 2. In combat: make the party aware of every enemy so it moves in to fight.
    & $Ctx.Note "Starting a fight (F11 -> Spot all enemies) ..."
    $dbg = Open-BirpDebugWindow -Hwnd $Ctx.Hwnd -TimeoutSec 20
    if ($null -eq $dbg) { & $Ctx.Assert $false "The F11 debug test window opened to spot enemies."; return }
    $null = Invoke-BirpDebugAction -DebugHwnd $dbg -ControlId $script:DBG_SPOT_ALL_BTN
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 20
    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:DEBUG_OK_X -Fy $script:DEBUG_OK_Y
    Start-Sleep -Seconds 8      # let the party close in and the fight begin

    $state = Invoke-BirpLevelItemCheck -Ctx $Ctx -Label 'combat'
    if ($null -eq $state) { return }
    & $Ctx.Assert ($state -match 'adventure combat yes') "The second check ran during adventure combat ($state)."

    & $Ctx.Note "level-items scenario steps complete."
}
