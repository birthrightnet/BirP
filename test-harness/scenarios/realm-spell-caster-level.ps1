<#
    Scenario: realm-spell-caster-level  (issue #91)

    A realm spell could be cast by a ruler below the caster level the manual gives
    it. Most spells then worked anyway, and Legion of the Dead did nothing after
    its gold and regency were spent. The spell list now greys a spell the ruler is
    below level for, shows "CASTER LEVEL n NEEDED", and ignores a click on it.

    Route:
      title/attract -> main menu
        -> Begin New Game -> Full Game -> Expert -> realm selection
        -> Ilien -> Begin Rule for Rogr Aglondier (Wizard 3) -> court -> Done
        -> Collect Taxes -> Domain Actions -> Realm Spell
        -> realm Ilien -> province Ilien (source 3) -> the spell list
        -> click Legion of the Dead (needs 7): nothing happens   <-- the report
        -> click Death Plague (needs 5): nothing happens
        -> click Alchemy (needs 1): its options open             (the control)
        -> Cancel -> game menu -> Quit -> Yes

    Rogr knows Alchemy, Death Plague, Demagogue, Legion of the Dead and Mass
    Destruction, listed in that order. Alchemy is the control: it proves the
    clicks land on the list, so a quiet Legion row cannot be a missed click.

    Coordinates are fractions of the client area, worked out from the 640x480
    logical screen (logical x / 640, logical y / 480).
#>

. (Join-Path $PSScriptRoot 'adventure-route.ps1')

# --- Begin New Game: Full Game, then Expert (as new-game-expert-from-adventure) --
$script:TYPE_FULLGAME_Y = 0.4979
$script:CMPLX_EXPERT_X  = 0.5031
$script:CMPLX_EXPERT_Y  = 0.6146

# --- Realm selection ------------------------------------------------------------
# Ilien, the small realm on the south coast, at logical (414,430).
$script:REALM_ILIEN_X   = 0.6469
$script:REALM_ILIEN_Y   = 0.8958
# The first regent's Begin Rule button: ShowRegentInfo(5,196) puts it at
# (92,308) size 84x28, centre (134,322).
$script:BEGIN_RULE_X    = 0.2094
$script:BEGIN_RULE_Y    = 0.6708
$script:LEFT_PANEL_REGION = @(0.0, 0.12, 0.20, 0.76)

# --- Court screen: Done at logical (318,450) ------------------------------------
$script:COURT_DONE_X    = 0.4969
$script:COURT_DONE_Y    = 0.9375

# --- Domain turn ----------------------------------------------------------------
# Collect Taxes and then Domain Actions share one button, (105,426) size 48x46.
$script:TAXES_X         = 0.2016
$script:TAXES_Y         = 0.9354
# Realm Spell in action mode, (57,386) size 48x46, centre (81,409).
$script:REALMSPELL_X    = 0.1266
$script:REALMSPELL_Y    = 0.8521

# --- Realm Spell dialog ---------------------------------------------------------
# Rows are 145 wide from logical x 40; first realm row y 148, first province row
# y 181, spells from y 214 every 16.
$script:ROW_X           = 0.175
$script:REALM_ROW0_Y    = 0.3083
$script:PROV_ROW0_Y     = 0.3771
$script:SPELL_ALCHEMY_Y = 0.4458
$script:SPELL_DEATH_Y   = 0.4792
$script:SPELL_LEGION_Y  = 0.5458
# Cancel, logical (93,443).
$script:SPELL_CANCEL_X  = 0.1453
$script:SPELL_CANCEL_Y  = 0.9229
# The dialog's interior: the lists and the options area beside them.
$script:SPELL_REGION    = @(0.04, 0.22, 0.52, 0.64)

# --- In-game menu: Quit and its Yes (as boot-and-menus) -------------------------
$script:MENU_QUIT_X     = 0.46
$script:MENU_QUIT_Y     = 0.90
$script:QUIT_YES_X      = 0.345
$script:QUIT_YES_Y      = 0.44

function Invoke-BirpRealmSpellStep {
    <#
      Click a spot, wait, and return the change in the Realm Spell dialog since
      $Before, with the new frame in $Ctx.LastShot.
    #>
    param(
        [Parameter(Mandatory)][hashtable]$Ctx,
        [Parameter(Mandatory)][string]$Before,
        [Parameter(Mandatory)][double]$Fx,
        [Parameter(Mandatory)][double]$Fy,
        [Parameter(Mandatory)][string]$Label
    )
    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $Fx -Fy $Fy
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 15 -RequiredStableFrames 3
    $Ctx.LastShot = & $Ctx.Shot $Label
    return (Compare-BirpFrameRegion -PathA $Before -PathB $Ctx.LastShot -Region $script:SPELL_REGION)
}

function Exit-BirpRealmSpellGame {
    <# Cancel the Realm Spell dialog, then quit from the game menu. #>
    param([Parameter(Mandatory)][hashtable]$Ctx)

    & $Ctx.Note "Cancelling the Realm Spell dialog ..."
    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:SPELL_CANCEL_X -Fy $script:SPELL_CANCEL_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 15
    $null = & $Ctx.Shot 'spell-cancelled'
    if (-not (Test-BirpAlive -Ctx $Ctx -What "Cancelling the Realm Spell dialog")) { return }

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

    # 2. Ilien, ruled by Rogr Aglondier.
    & $Ctx.Note "Choosing Ilien ..."
    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:REALM_ILIEN_X -Fy $script:REALM_ILIEN_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 20
    $regents = & $Ctx.Shot 'ilien-regents'
    $filled = Compare-BirpFrameRegion -PathA $charsel -PathB $regents -Region $script:LEFT_PANEL_REGION
    & $Ctx.Assert ($filled -gt 0.10) ("Ilien filled the left window with its regents ({0:P1} change)." -f $filled)
    if ($filled -le 0.10) { return }

    & $Ctx.Note "Begin Rule as Rogr Aglondier, then leave the court ..."
    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:BEGIN_RULE_X -Fy $script:BEGIN_RULE_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 120 -RequiredStableFrames 4
    $court = & $Ctx.Shot 'court'
    if (-not (Test-BirpAlive -Ctx $Ctx -What "Beginning rule as Rogr")) { return }
    $inCourt = ((Compare-BirpFrame -PathA $regents -PathB $court) -gt 0.30)
    & $Ctx.Assert $inCourt "Begin Rule opened the court."
    if (-not $inCourt) { return }

    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:COURT_DONE_X -Fy $script:COURT_DONE_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 60 -RequiredStableFrames 3
    $map = & $Ctx.Shot 'domain-turn'
    $onMap = ((Compare-BirpFrame -PathA $court -PathB $map) -gt 0.30)
    & $Ctx.Assert $onMap "Done left the court for the domain turn."
    if (-not $onMap) { return }

    # 3. Collect Taxes, then Domain Actions, from the same button.
    & $Ctx.Note "Collecting taxes, then opening Domain Actions ..."
    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:TAXES_X -Fy $script:TAXES_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 30 -RequiredStableFrames 3
    $null = & $Ctx.Shot 'taxes-collected'
    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:TAXES_X -Fy $script:TAXES_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 30 -RequiredStableFrames 3
    $actions = & $Ctx.Shot 'domain-actions'
    if (-not (Test-BirpAlive -Ctx $Ctx -What "Collecting taxes")) { return }
    $actOk = ((Compare-BirpFrameRegion -PathA $map -PathB $actions -Region $script:LEFT_PANEL_REGION) -gt 0.20)
    & $Ctx.Assert $actOk "The left window switched to the domain action icons."
    if (-not $actOk) { return }

    # 4. Realm Spell -> Ilien -> Ilien province.
    & $Ctx.Note "Opening Realm Spell on Ilien's own province ..."
    Invoke-BirpClick -Hwnd $Ctx.Hwnd -Fx $script:REALMSPELL_X -Fy $script:REALMSPELL_Y
    $null = Wait-BirpStable -Hwnd $Ctx.Hwnd -TimeoutSec 20 -RequiredStableFrames 3
    $dialog = & $Ctx.Shot 'realm-spell-dialog'
    $opened = Compare-BirpFrameRegion -PathA $actions -PathB $dialog -Region $script:SPELL_REGION
    & $Ctx.Assert ($opened -gt 0.30) ("Realm Spell opened its dialog ({0:P1} change)." -f $opened)
    if ($opened -le 0.30) { return }

    $realm = Invoke-BirpRealmSpellStep -Ctx $Ctx -Before $dialog -Fx $script:ROW_X -Fy $script:REALM_ROW0_Y -Label 'realm-chosen'
    $realmShot = $Ctx.LastShot
    & $Ctx.Assert ($realm -gt 0.005) ("Choosing Ilien listed its provinces ({0:P2} change)." -f $realm)
    $list = Invoke-BirpRealmSpellStep -Ctx $Ctx -Before $realmShot -Fx $script:ROW_X -Fy $script:PROV_ROW0_Y -Label 'spell-list'
    $listShot = $Ctx.LastShot
    & $Ctx.Assert ($list -gt 0.005) ("Choosing Ilien's province listed Rogr's realm spells ({0:P2} change)." -f $list)
    if (($realm -le 0.005) -or ($list -le 0.005)) { Exit-BirpRealmSpellGame -Ctx $Ctx; return }

    # 5. The report: spells above Rogr's level must not respond.
    & $Ctx.Note "Clicking Legion of the Dead (needs caster level 7) ..."
    $legion = Invoke-BirpRealmSpellStep -Ctx $Ctx -Before $listShot -Fx $script:ROW_X -Fy $script:SPELL_LEGION_Y -Label 'legion-clicked'
    & $Ctx.Assert ($legion -le 0.001) ("Legion of the Dead ignored the click ({0:P2} change)." -f $legion)
    if ($legion -gt 0.001) { Exit-BirpRealmSpellGame -Ctx $Ctx; return }

    & $Ctx.Note "Clicking Death Plague (needs caster level 5) ..."
    $plague = Invoke-BirpRealmSpellStep -Ctx $Ctx -Before $listShot -Fx $script:ROW_X -Fy $script:SPELL_DEATH_Y -Label 'death-plague-clicked'
    & $Ctx.Assert ($plague -le 0.001) ("Death Plague ignored the click ({0:P2} change)." -f $plague)
    if ($plague -gt 0.001) { Exit-BirpRealmSpellGame -Ctx $Ctx; return }

    # 6. The control: a spell Rogr can cast still opens.
    & $Ctx.Note "Clicking Alchemy (needs caster level 1) ..."
    $alchemy = Invoke-BirpRealmSpellStep -Ctx $Ctx -Before $listShot -Fx $script:ROW_X -Fy $script:SPELL_ALCHEMY_Y -Label 'alchemy-clicked'
    & $Ctx.Assert ($alchemy -gt 0.02) ("Alchemy opened its options ({0:P1} change)." -f $alchemy)
    if (-not (Test-BirpAlive -Ctx $Ctx -What "Choosing Alchemy")) { return }

    Exit-BirpRealmSpellGame -Ctx $Ctx
    & $Ctx.Note "realm-spell-caster-level scenario steps complete."
}
