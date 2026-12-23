/* ========================================================================
	File		- DBGWIND.CPP
	Description - Debug test window and associated debug action helpers.
				  Compiled only when _DEBUG is defined.  On Windows builds
				  a modal pop-up window lets developers trigger in-game test
				  scenarios (grant items, trigger assassinations, show
				  end-of-adventure screens) without modifying saved state or
				  recompiling.  On non-Windows builds the public entry point
				  is a no-op stub.
	======================================================================== */

#ifdef _WINDOWS
#include <windows.h>
#endif

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "adventur.hxx"
#include "avatar.hxx"
#include "battleui.hxx"
#include "combatui.hxx"
#include "dbgwind.hxx"
#include "game.h"
#include "gamemap.hxx"
#include "explevel.hxx"
#include "experien.hxx"
#include "gametype.hxx"
#include "invntory.hxx"
#include "light.h"
#include "itemutil.hxx"
#include "logger.h"
#include "mapai.hxx"
#include "memmanag.h"
#include "places.hxx"
#include "playstat.hxx"
#include "regents.hxx"
#include "scene.hxx"
#include "scnmgr.hxx"
#include "strmgr.h"
#include "things.h"
#include "thingtyp.h"
#include "tmsgbox.hxx"
#include "units.hxx"

#ifdef _WINDOWS
/* Main application window handle; defined in the platform layer. */
extern HWND hwndApp;
#endif

/* Displays the victory screen shown when the player picks up the quest item
   in an adventure.  Defined in ADVENTUR.CPP / COMBATUI area. */
extern void ShowQuestItemVictoryScreen(void);

#if defined(_DEBUG)
/* Logs the opposing army's realm for every Battles Only scenario.  Defined in
   PRACTICE.CPP, next to the code that decides it. */
extern LONG DebugDumpBtlScenarioRealms(void);
#endif

#if defined(_DEBUG)

/* The debug test window and every helper it uses (below, through the Win32
   window implementation) are a Windows-only facility.  DOS _DEBUG builds get
   only the DebugShowTestWindow stub defined further down, so the whole
   implementation is compiled for _WINDOWS only.  Without this guard the
   helpers compile for DOS as unreferenced statics and draw W014 warnings. */
#ifdef _WINDOWS

/* ========================================================================
	Enum		- DEBUG_TEST_ACTION
	Description - Identifies which test action was selected by the developer
				  in the debug test window.  The window stores the result in
				  a file-static variable and the modal message loop reads it
				  after the window is destroyed.
	======================================================================== */
enum DEBUG_TEST_ACTION
{
	/* No action was chosen (window was closed without a selection). */
	DEBUG_TEST_ACTION_NONE = 0,

	/* Force an NPC assassination event against one of the player's realm units. */
	DEBUG_TEST_ACTION_ASSASSINATE_REALM_UNIT,

	/* Grant a named inventory item to every adventurer in the current party. */
	DEBUG_TEST_ACTION_GRANT_ITEM,

	/* Trigger the end-of-adventure quest-item victory screen. */
	DEBUG_TEST_ACTION_SHOW_ADVENTURE_END,

	/* Mark every non-party avatar in the scene as aware (refresh awareness)
	   so the party will auto-target them without needing prior LOS. */
	DEBUG_TEST_ACTION_SPOT_ALL_ENEMIES,

	/* Clear awareness on every non-party avatar so the party stops
	   auto-targeting enemies it has not seen since the clear. */
	DEBUG_TEST_ACTION_CLEAR_SPOTTED,

	/* Write a per-avatar AI/pathfinding state dump to the log. */
	DEBUG_TEST_ACTION_DUMP_AI_STATE,

	/* Mark all loaded FLC animation art purgable and force a memory purge,
	   simulating the long-session memory pressure behind issue #4. */
	DEBUG_TEST_ACTION_PURGE_ANIM_ART,

	/* Dump every occupied unit slot and live regent-table entry to the log,
	   flagging "zombie" regent units (issue 90 investigation aid). */
	DEBUG_TEST_ACTION_DUMP_REALM_UNITS,

	/* Stage the issue 38 scenario: a player stack, an allied NPC stack, and an
	   enemy stack (all at war as needed) in one province, so the end-of-turn
	   battle resolution can be exercised. */
	DEBUG_TEST_ACTION_SETUP_BATTLE_TEST,

	/* Append a stray byte to advscn.dat so it is the wrong length, the way an
	   older text-mode build could leave it, to check the Adventures Only
	   scenario file is refused rather than read back shifted (issue 133). */
	DEBUG_TEST_ACTION_CORRUPT_ADV_SCENARIO,

	/* Log which realm each Battles Only scenario fields as the opposing
	   army, so the battle report naming can be checked across all thirty
	   without fighting them (issue 55). */
	DEBUG_TEST_ACTION_DUMP_BTL_REALMS,

	/* Hand the pick-up adventurer one of every ordinary item kind until the
	   game refuses the next one, reporting the carry limit in force
	   (issue 60). */
	DEBUG_TEST_ACTION_FILL_CARRY_LIMIT,

	/* Put a level item on each adventurer and take it off again, checking
	   THAC0, hit points and spells (issue 67). */
	DEBUG_TEST_ACTION_CHECK_LEVEL_ITEMS,

	/* Give the first priest an Ioun Fist so a test can drop it by hand, then
	   check what dropping it did (issue 67). */
	DEBUG_TEST_ACTION_SETUP_LEVEL_DROP,
	DEBUG_TEST_ACTION_CHECK_LEVEL_DROP,

	/* Check that no province holds more law, temple, guild or source levels
	   than the province allows (issue 68). */
	DEBUG_TEST_ACTION_CHECK_HOLDING_LIMITS,

	/* Check that no computer realm's border trigger is aimed at a full ally
	   (issue 96). */
	DEBUG_TEST_ACTION_CHECK_ALLY_TRIGGERS
};

/* ========================================================================
	Function	- DebugNormalizeToken
	Description - Converts a raw string into a canonical comparison token by
				  upper-casing every character and stripping whitespace,
				  underscores, and hyphens.  Used so that item name lookups
				  are insensitive to spacing and punctuation differences
				  between user input and stored identifiers.
	Parameters	- cpSource  : null-terminated source string to normalise.
				  cpDest    : caller-supplied buffer that receives the result.
				  maxLen    : capacity of cpDest in bytes, including the null
				              terminator.  If <= 0 the function returns
				              immediately without writing anything.
	Returns		- (void)
	======================================================================== */
static void DebugNormalizeToken(const char *cpSource, char *cpDest, LONG maxLen)
{
	LONG inIndex = 0;
	LONG outIndex = 0;

	if (maxLen <= 0)
		return;

	while (cpSource[inIndex] != '\0' && outIndex < maxLen - 1)
	{
		char c = cpSource[inIndex++];
		if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '_' || c == '-')
			continue;
		cpDest[outIndex++] = (char)toupper((unsigned char)c);
	}

	cpDest[outIndex] = '\0';
}

/* ========================================================================
	Function	- DebugParseThingTypeId
	Description - Attempts to interpret cpSource as a decimal integer and
				  map it to a valid THINGTYPE value in the range
				  [FIRST_GAME_THING, LAST_GAME_THING].  Any trailing
				  non-whitespace characters after the integer cause the
				  parse to fail so that partial matches (e.g. "10abc") are
				  rejected.
	Parameters	- cpSource   : null-terminated string containing the
				               candidate decimal number.  May be NULL.
				  pThingType : receives the parsed THINGTYPE on success.
				               Must not be NULL.
	Returns		- TRUE  : cpSource was a valid integer in range; *pThingType
				          has been set.
				  FALSE : parse failed or value is out of range; *pThingType
				          is unchanged.
	======================================================================== */
static BOOL DebugParseThingTypeId(const char *cpSource, THINGTYPE *pThingType)
{
	char *cpEnd = NULL;
	long value;

	if (cpSource == NULL || cpSource[0] == '\0' || pThingType == NULL)
		return FALSE;

	value = strtol(cpSource, &cpEnd, 10);
	if (cpEnd == cpSource)
		return FALSE;
	if (cpEnd != NULL)
	{
		while (*cpEnd != '\0')
		{
			if (!isspace((unsigned char)*cpEnd))
				return FALSE;
			cpEnd++;
		}
	}
	if (value < FIRST_GAME_THING || value > LAST_GAME_THING)
		return FALSE;

	*pThingType = (THINGTYPE)value;
	return TRUE;
}

/* ========================================================================
	Function	- DebugResolveThingTypeFromItemName
	Description - Resolves a developer-supplied item identifier to a
				  THINGTYPE using a multi-pass strategy:
				    1. Try to parse cpInputName as a raw decimal THINGTYPE id.
				    2. Check hard-coded aliases for items whose names clash
				       with normalised display strings (KEY_WHITE,
				       KEY_SKELETON).
				    3. Query GAME_TTYPE::mfGetThingType() with the normalised
				       token (matches the 6-char art-file token).
				    4. Iterate every pickable THINGTYPE and compare its
				       localised display name (via STRMGR) against the
				       normalised input.  If exactly one match is found it is
				       returned; multiple matches cause an error.
				  Leading whitespace in cpInputName is ignored.
	Parameters	- cpInputName    : developer-entered item identifier; may be
				                   a display name, 6-char token, or decimal id.
				                   NULL or empty is treated as "no input".
				  cpResultReason : optional caller-supplied buffer that
				                   receives a human-readable error description
				                   when NO_THING is returned.  Pass NULL to
				                   suppress.
				  reasonLen      : capacity of cpResultReason in bytes.
	Returns		- The resolved THINGTYPE, or NO_THING on failure.
	======================================================================== */
static THINGTYPE DebugResolveThingTypeFromItemName(const char *cpInputName, char *cpResultReason, LONG reasonLen)
{
	THINGTYPE thingType = NO_THING;
	char normalizedInput[128];
	LONG t;
	LONG matchCount = 0;
	THINGTYPE matchedThingType = NO_THING;

	if (cpResultReason != NULL && reasonLen > 0)
		cpResultReason[0] = '\0';

	if (cpInputName == NULL)
	{
		if (cpResultReason != NULL && reasonLen > 0)
			strncpy(cpResultReason, "No item name entered.", reasonLen - 1);
		return NO_THING;
	}

	while (*cpInputName != '\0' && isspace((unsigned char)*cpInputName))
		cpInputName++;

	if (*cpInputName == '\0')
	{
		if (cpResultReason != NULL && reasonLen > 0)
			strncpy(cpResultReason, "No item name entered.", reasonLen - 1);
		return NO_THING;
	}

	if (DebugParseThingTypeId(cpInputName, &thingType))
		return thingType;

	DebugNormalizeToken(cpInputName, normalizedInput, sizeof(normalizedInput));

	if (strcmp(normalizedInput, "KEYWHITE") == 0 || strcmp(normalizedInput, "ITEMKEYWHITE") == 0)
		return KEY_WHITE;
	if (strcmp(normalizedInput, "KEYSKELETON") == 0 || strcmp(normalizedInput, "ITEMKEYSKELETON") == 0)
		return KEY_SKELETON;

	thingType = GAME_TTYPE::mfGetThingType(normalizedInput);
	if (thingType != NO_THING)
		return thingType;

	for (t = FIRST_GAME_THING; t <= LAST_GAME_THING; ++t)
	{
		char normalizedItemName[128];
		GAME_STRING strId;
		char const *cpItemName;

		if (!GAME_TTYPE::mfCanBePickedUp((THINGTYPE)t))
			continue;

		strId = GAME_TTYPE::mfGetSTRMgrId((THINGTYPE)t);
		if (strId == STR_NULL)
			continue;

		cpItemName = STRMGR_GetStr(strId);
		if (cpItemName == NULL)
			continue;

		DebugNormalizeToken(cpItemName, normalizedItemName, sizeof(normalizedItemName));
		if (strcmp(normalizedInput, normalizedItemName) == 0)
		{
			matchedThingType = (THINGTYPE)t;
			matchCount++;
		}
	}

	if (matchCount == 1)
		return matchedThingType;

	if (cpResultReason != NULL && reasonLen > 0)
	{
		if (matchCount > 1)
		{
			snprintf(cpResultReason, reasonLen,
				"Item name '%s' matched multiple item types. Use a specific THINGTYPE id.",
				cpInputName);
		}
		else
		{
			snprintf(cpResultReason, reasonLen,
				"Could not resolve item name '%s'. Use item display name, 6-char token, or THINGTYPE id.",
				cpInputName);
		}
	}

	return NO_THING;
}

/* ========================================================================
	Function	- DebugShowResult
	Description - Logs a debug result message via logInfo and displays it to
				  the developer in a modal TitledMessageBox.  Centralises
				  all debug feedback so the presentation can be changed in
				  one place.
	Parameters	- cpTitle   : title string for the message box.  If NULL,
				              defaults to "Debug Test".
				  cpMessage : body text for the message box.  If NULL,
				              defaults to "Done.".
	Returns		- (void)
	======================================================================== */
static void DebugShowResult(char const *cpTitle, char const *cpMessage)
{
	if (cpTitle == NULL)
		cpTitle = "Debug Test";
	if (cpMessage == NULL)
		cpMessage = "Done.";

	logInfo("[DEBUG] %s: %s", cpTitle, cpMessage);
	TitledMessageBox::Display(cpTitle, cpMessage);
}

/* ========================================================================
	Function	- DebugHasActiveAdventureContext
	Description - Returns TRUE when the current game state has an active
				  adventure context. This includes standalone
				  GAME_ADVENTURE sessions and realm games that currently
				  have an adventure party in progress.
	Parameters	- (none)
	Returns		- TRUE  : adventure actions can operate on the current state.
				  FALSE : no active adventure context exists.
	======================================================================== */
static BOOL DebugHasActiveAdventureContext(void)
{
	return (master_game_type == GAME_ADVENTURE || ADVENTURER::mfNumberOfAdventurers() > 0);
}

/* ========================================================================
	Function	- DebugIsAdventureTeamMember
	Description - Returns TRUE when hAvatar is a member of the current
				  adventure team (a player character), FALSE for NPCs,
				  monsters, and invalid handles.
	Parameters	- hAvatar : avatar handle to test.
	Returns		- TRUE if the handle belongs to the adventure team.
	======================================================================== */
static BOOL DebugIsAdventureTeamMember(SHORT hAvatar)
{
	if (hAvatar == fERROR)
		return FALSE;

	for (ADVENTURER_TEAM_ITOR advItor = ADVENTURER::begin(); advItor != ADVENTURER::end(); advItor++)
	{
		if (*advItor == hAvatar)
			return TRUE;
	}

	return FALSE;
}

/* ========================================================================
	Function	- DebugAIStatusName
	Description - Maps a CAvatar::AISTATUS value to a short human-readable
				  name for log output.  States not relevant to combat
				  debugging fall through to a numeric fallback handled by
				  the caller (returns NULL).
	Parameters	- status : the avatar's Status field.
	Returns		- Static string name, or NULL if the value is not mapped.
	======================================================================== */
static char const *DebugAIStatusName(LONG status)
{
	switch (status)
	{
	case CAvatar::AI_INIT:      return "INIT";
	case CAvatar::AI_PAUSED:    return "PAUSED";
	case CAvatar::AI_MOVING:    return "MOVING";
	case CAvatar::AI_RUNNING:   return "RUNNING";
	case CAvatar::AI_SEARCH:    return "SEARCH";
	case CAvatar::AI_ATTACK:    return "ATTACK";
	case CAvatar::AI_DEFEND:    return "DEFEND";
	case CAvatar::AI_FALLBACK:  return "FALLBACK";
	case CAvatar::AI_CASTSPELL: return "CASTSPELL";
	case CAvatar::AI_DEAD:      return "DEAD";
	case CAvatar::AI_STONE:     return "STONE";
	default:                    return NULL;
	}
}

/* ========================================================================
	Function	- DebugSetAllEnemiesSpotted
	Description - Sets or clears `awareness` on every non-party avatar
				  in the current scene.  Awareness gates hero auto-targeting:
				  heroes only chase enemies the party is aware of (issue 36).
				  Setting it lets testers exercise pathfinding to enemies
				  around corners without first walking a hero into LOS;
				  clearing it verifies heroes ignore enemies they are unaware of.
	Parameters	- spotted : TRUE refreshes awareness, FALSE clears it.
	Returns		- (void).  Reports the number of avatars changed via
				  DebugShowResult().
	======================================================================== */
static void DebugSetAllEnemiesSpotted(BOOL spotted)
{
	LONG changed = 0;
	char message[256];

	if (SCENE_MGR::hCurrentScene == fERROR)
	{
		DebugShowResult("Debug Test", "No active scene. Enter an adventure first.");
		return;
	}

	PTR_SCENE const pCurrentScene = (PTR_SCENE) BLKPTR(SCENE_MGR::hCurrentScene);
	if (pCurrentScene == NULL)
	{
		DebugShowResult("Debug Test", "Current scene handle is invalid.");
		return;
	}

	for (LONG i = 0; i < MAX_AVATARS; ++i)
	{
		SHORT const hAvatar = pCurrentScene->Avatars[i];
		if (hAvatar == fERROR || DebugIsAdventureTeamMember(hAvatar))
			continue;

		CAvatar * const pAvatar = (CAvatar * const) BLKPTR(hAvatar);
		if (pAvatar == NULL)
			continue;

		if (spotted)
			pAvatar->mfMarkAware();
		else
			pAvatar->mfClearAwareness();
		changed++;
	}

	snprintf(message, sizeof(message),
		"%s awareness on %ld non-party avatar(s).",
		spotted ? "Set" : "Cleared",
		changed);
	DebugShowResult("Debug Test", message);
}

/* ========================================================================
	Function	- DebugDumpAIState
	Description - Writes one logInfo line per avatar in the current scene
				  describing its AI and pathfinding state: thing index, type
				  description, party membership, AI function index, AI
				  status, current enemy handle, sector, position, awareness
				  (aware / seenEnemy), the shared sector-graph path state
				  (waypoint count/index/cached target sector), and the
				  wall-steering angle.
				  Read the output in winbr.log (or DOS.LOG) to diagnose
				  stuck or idle characters.
	Parameters	- (none)
	Returns		- (void).  Reports the number of avatars dumped via
				  DebugShowResult().
	======================================================================== */
static void DebugDumpAIState(void)
{
	LONG dumped = 0;
	char message[128];

	if (SCENE_MGR::hCurrentScene == fERROR)
	{
		DebugShowResult("Debug Test", "No active scene. Enter an adventure first.");
		return;
	}

	PTR_SCENE const pCurrentScene = (PTR_SCENE) BLKPTR(SCENE_MGR::hCurrentScene);
	if (pCurrentScene == NULL)
	{
		DebugShowResult("Debug Test", "Current scene handle is invalid.");
		return;
	}

	logInfo("[DEBUG] ---- AI state dump begin ----");
	for (LONG i = 0; i < MAX_AVATARS; ++i)
	{
		SHORT const hAvatar = pCurrentScene->Avatars[i];
		if (hAvatar == fERROR)
			continue;

		CAvatar * const pAvatar = (CAvatar * const) BLKPTR(hAvatar);
		if (pAvatar == NULL)
			continue;

		char const *cpStatusName = DebugAIStatusName(pAvatar->Status);
		char statusBuffer[16];
		if (cpStatusName == NULL)
		{
			snprintf(statusBuffer, sizeof(statusBuffer), "%d", (int)pAvatar->Status);
			cpStatusName = statusBuffer;
		}

		logInfo("[DEBUG] thing=%ld type=%s party=%d aiFunc=%d status=%s enemy=%d "
			"sector=%ld x=%ld y=%ld aware=%d seenEnemy=%d path(count=%d index=%d targetSector=%ld) dAngle=%ld",
			pAvatar->ThingIndex,
			GAME_TTYPE::mfGetDescription(pAvatar->mfType()),
			(int)DebugIsAdventureTeamMember(hAvatar),
			(int)pAvatar->GetAIFuncIndex(),
			cpStatusName,
			(int)pAvatar->hEnemy,
			pAvatar->mfGetSector(),
			pAvatar->mfX(),
			pAvatar->mfY(),
			(int)pAvatar->mfIsAware(),
			(int)pAvatar->mfHasSeenEnemyRecently(),
			pAvatar->fAiPath.fPathWaypointCount,
			pAvatar->fAiPath.fPathWaypointIndex,
			pAvatar->fAiPath.fPathTargetSector,
			pAvatar->dAngle);
		dumped++;
	}
	logInfo("[DEBUG] ---- AI state dump end (%ld avatars) ----", dumped);

	snprintf(message, sizeof(message),
		"Dumped AI state for %ld avatar(s) to the log.",
		dumped);
	DebugShowResult("Debug Test", message);
}

/* ========================================================================
	Function	- DebugPurgeAnimationArt
	Description - Marks every loaded FLC animation sequence in the current
				  scene purgable (the same MarkOldAnimPurgable path used
				  between fights), then forces the memory manager to flush
				  the purgable blocks by allocating and releasing one block
				  spanning nearly all free-plus-purgable memory.  This
				  reproduces on demand the long-session memory-pressure
				  state behind the issue #4 crash-to-desktop: the next
				  frame render and combat start must then survive flushed
				  animation handles (degrading visuals and logging errors)
				  instead of faulting in decode_frame.
				  PCX-art things are skipped because NextPCXFrame raises
				  fatal_error on flushed art in debug builds, which would
				  mask the behaviour under test.
	Parameters	- (none)
	Returns		- (void)
	======================================================================== */
static void DebugPurgeAnimationArt(void)
{
	LONG marked = 0;
	SHORT iTemp = fERROR;
	ULONG freeMem = 0;
	char message[256];

	if (SCENE_MGR::hCurrentScene == fERROR || mythings == NULL || TTypePtr == NULL)
	{
		DebugShowResult("Debug Test", "No active scene. Enter an adventure first.");
		return;
	}

	for (LONG t = 0; t < MAX_THINGS; ++t)
	{
		if (!mythings[t].valid || mythings[t].iAnim == fERROR)
			continue;

		if ((((TTYPE *)(TTypePtr + (G_TTypeSize * mythings[t].type)))->attrib & ART_TYPE_MASK) != FLC_ART)
			continue;

		for (ULONG seq = ANIMATION0SEQ; seq < MAX_ANIMATIONSEQ; ++seq)
			MarkOldAnimPurgable(mythings[t].iAnim, seq);
		marked++;
	}

	/* Allocating nearly all remaining memory makes PurgeMem_ dispose the
	   blocks just marked purgable, the same way it would mid-session. */
	freeMem = ReportFreeMem(TRUE);
	if (freeMem > 8192)
	{
		iTemp = NewBlock(freeMem - 8192);
		if (iTemp > 0)
			DisposBlock(iTemp);
	}

	logInfo("[DEBUG] Purged FLC animation art for %ld thing(s), freeMem=%lu purgeBlock=%d",
		marked, freeMem, (int)iTemp);

	snprintf(message, sizeof(message),
		"Marked FLC art purgable on %ld thing(s) and %s a memory purge. "
		"Start a fight to exercise stale-animation handling.",
		marked,
		(iTemp > 0) ? "forced" : "FAILED to force");
	DebugShowResult("Debug Test", message);
}

/* ========================================================================
	Function	- DebugGrantAdventureItemByName
	Description - Grants one copy of the named item to every member of the
				  current adventure party.  The function:
				    1. Verifies the game is in adventure mode: either
				       master_game_type == GAME_ADVENTURE (standalone
				       adventure-only game) or an active adventure team
				       exists inside a full realm game (GAME_NORMAL).
				    2. Resolves cpItemName to a THINGTYPE via
				       DebugResolveThingTypeFromItemName().
				    3. Confirms the type is pickable and has an inventory
				       mapping.
				    4. Adds the item to the pickup-priority avatar first
				       (ADVENTURER::mfWhoGetsObjectsPickedUp()), then to
				       every remaining adventurer.
				    5. Reports the number of successful and failed additions
				       via DebugShowResult().
				  If the party does not end up owning the item after the
				  grant attempt (verified via mfDoesAdventureTeamHave()) the
				  result message notes the verification failure.
	Parameters	- cpItemName : developer-entered item identifier forwarded
				               directly to DebugResolveThingTypeFromItemName().
				               May be NULL (treated as empty input).
	Returns		- (void)
	======================================================================== */
static void DebugGrantAdventureItemByName(char const *cpItemName)
{
	THINGTYPE thingType;
	ITEMTYPE itemType;
	SHORT hPickupAvatar;
	LONG granted = 0;
	LONG failed = 0;
	char reason[256];
	char message[512];
	char const *cpDisplayName = NULL;

	if (!DebugHasActiveAdventureContext())
	{
		DebugShowResult("Debug Test", "Grant item only works in adventures.");
		return;
	}

	thingType = DebugResolveThingTypeFromItemName(cpItemName, reason, sizeof(reason));
	if (thingType == NO_THING)
	{
		DebugShowResult("Debug Test", reason);
		return;
	}

	if (!GAME_TTYPE::mfCanBePickedUp(thingType))
	{
		snprintf(message, sizeof(message),
			"THINGTYPE %d cannot be picked up and cannot be added to inventory.",
			thingType);
		DebugShowResult("Debug Test", message);
		return;
	}

	itemType = ObjectList::mfGameTypetoItemType(thingType);
	if (itemType >= MAX_ITEM_TYPES)
	{
		snprintf(message, sizeof(message),
			"THINGTYPE %d has no inventory item mapping.",
			thingType);
		DebugShowResult("Debug Test", message);
		return;
	}

	if (GAME_TTYPE::mfGetSTRMgrId(thingType) != STR_NULL)
		cpDisplayName = STRMGR_GetStr(GAME_TTYPE::mfGetSTRMgrId(thingType));
	if (cpDisplayName == NULL)
		cpDisplayName = GAME_TTYPE::mfGetArtFileName(thingType);

	hPickupAvatar = ADVENTURER::mfWhoGetsObjectsPickedUp();
	if (hPickupAvatar != fERROR)
	{
		CAvatar * const pPickupAvatar = (CAvatar * const)BLKPTR(hPickupAvatar);
		if (pPickupAvatar != NULL && pPickupAvatar->hPlayerStats != fERROR)
		{
			PLAYER_STATS * const pPS = (PLAYER_STATS * const)BLKPTR(pPickupAvatar->hPlayerStats);
			if (pPS != NULL)
			{
				if (pPS->mfGetInventory().mfAddItem(itemType) & ADD_OK)
					granted++;
				else
					failed++;
			}
			else
			{
				failed++;
			}
		}
		else
		{
			failed++;
		}
	}

	for (ADVENTURER_TEAM_ITOR advItor = ADVENTURER::begin(); advItor != ADVENTURER::end(); advItor++)
	{
		SHORT const hAvatar = *advItor;
		CAvatar *pAvatar;
		PLAYER_STATS *pPS;

		if (hAvatar == fERROR || hAvatar == hPickupAvatar)
			continue;

		pAvatar = (CAvatar * const)BLKPTR(hAvatar);
		if (pAvatar == NULL || pAvatar->hPlayerStats == fERROR)
		{
			failed++;
			continue;
		}

		pPS = (PLAYER_STATS * const)BLKPTR(pAvatar->hPlayerStats);
		if (pPS == NULL)
		{
			failed++;
			continue;
		}

		if (pPS->mfGetInventory().mfAddItem(itemType) & ADD_OK)
			granted++;
		else
			failed++;
	}

	if (ADVENTURER::mfDoesAdventureTeamHave(thingType))
	{
		snprintf(message, sizeof(message),
			"Granted '%s' (THINGTYPE %d) to %ld adventurer(s). Failed adds: %ld.",
			cpDisplayName,
			thingType,
			granted,
			failed);
	}
	else
	{
		snprintf(message, sizeof(message),
			"Grant attempted for '%s' (THINGTYPE %d), but party verification failed.",
			cpDisplayName,
			thingType);
	}

	DebugShowResult("Debug Test", message);
}

/* ========================================================================
	Function	- DebugFillCarryLimit
	Description - Hands the character who picks things up one of every
				  ordinary item kind in turn, until the game refuses the
				  next one, and reports how many kinds were accepted.
				  This is the direct measurement of the carry limit raised
				  for issue 60: what it reports IS the limit in force.

				  Spells, realm spells, blood abilities and anything with
				  charges are skipped, because those do not count against
				  the limit and would make the total meaningless.  Item
				  pick-up effects are silenced while this runs so a long
				  run of grants cannot bury the screen in message boxes.
	Parameters	- cpMessage : buffer that receives the result text.
				  maxLen    : capacity of cpMessage in bytes.
	Returns		- (void)
	======================================================================== */
static void DebugFillCarryLimit(char *cpMessage, LONG maxLen)
{
	extern BOOL fQuietItems;

	SHORT const	hPickupAvatar = ADVENTURER::mfWhoGetsObjectsPickedUp();
	CAvatar		*pAvatar;
	PLAYER_STATS	*pPS;
	BOOL		savedQuiet;
	LONG		before, added, refused;
	LONG		type;

	if (hPickupAvatar == fERROR)
	{
		snprintf(cpMessage, maxLen, "No adventurer is picking things up. Run this inside an adventure.");
		return;
	}

	pAvatar = (CAvatar * const)BLKPTR(hPickupAvatar);
	if (pAvatar == NULL || pAvatar->hPlayerStats == fERROR)
	{
		snprintf(cpMessage, maxLen, "The pick-up adventurer has no character stats.");
		return;
	}

	pPS = (PLAYER_STATS * const)BLKPTR(pAvatar->hPlayerStats);
	if (pPS == NULL)
	{
		snprintf(cpMessage, maxLen, "The pick-up adventurer's character stats are not in memory.");
		return;
	}

	ObjectList &Inventory = pPS->mfGetInventory();

	before = Inventory.mfCountItems();
	added = 0;
	refused = 0;

	savedQuiet = fQuietItems;
	fQuietItems = TRUE;

	logInfo("DebugFillCarryLimit: %s starts with %ld kind(s) counted against the limit",
			pPS->mfGetName(), before);

	for (type = 1; type < (LONG)MAX_ITEM_TYPES; ++type)
	{
		ItemCategory const cat = ItemTypes[(ITEMTYPE)type].mfCategory();
		AddItemStatus	status;

		if (cat == IC_SPELL || cat == IC_REALM_SPELL || cat == IC_BLOODAB)
			continue;

		if (ItemTypes[(ITEMTYPE)type].mfRequires(CHARGES))
			continue;

		if (Inventory.mfDoesContain((ITEMTYPE)type))
			continue;

		status = Inventory.mfAddItem((ITEMTYPE)type, 1, 0, FALSE);

		if (status & LIST_OVERFLOW)
		{
			refused = type;
			break;
		}

		if ((status & ADD_OK) && !(status & ADD_DUP) && !(status & EFFECT_ONLY))
			added++;
	}

	fQuietItems = savedQuiet;

	logInfo("DebugFillCarryLimit: added %ld kind(s), now carrying %ld, next add %s",
			added, Inventory.mfCountItems(),
			refused ? "was refused" : "was not reached");

	snprintf(cpMessage, maxLen,
		"%s went from %ld to %ld item kinds (%ld added). The next kind %s.",
		pPS->mfGetName(),
		before,
		Inventory.mfCountItems(),
		added,
		refused ? "was refused, so this is the limit" : "was never reached - ran out of item kinds");
}

/* ========================================================================
	Function	- DebugLevelSum
	Description - The character's class levels added up, items included.
	Parameters	- pPS : the character.
	Returns		- The sum.
	======================================================================== */
static LONG DebugLevelSum(PLAYER_STATS *pPS)
{
	LONG sum = 0;

	for (SHORT i = 0; i < MAX_PLAYER_CLASSTYPES; ++i)
		sum += pPS->mfGetLevel(i);
	return sum;
}

/* ========================================================================
	Function	- DebugDropItem
	Description - Drops one of the item, running its drop effect.
	Parameters	- Inv  : the inventory.
				  item : the item type.
	Returns		- (void)
	======================================================================== */
static void DebugDropItem(ObjectList &Inv, ITEMTYPE const item)
{
	InventoryItor itor(Inv);

	if (itor.mfFind(item))
		itor.mfDropItem(FALSE);
}

/* How often a level item raised each other use of level: the strength a
   magic user adds when the game settles armies' battles off-screen, the reach
   of a realm spell, and a target's level for assassination odds (issue 67). */
static LONG gRaisedMagic = 0;
static LONG gRaisedReach = 0;
static LONG gRaisedTarget = 0;

/* ========================================================================
	Function	- DebugLevelUses
	Description - Reads every other use of a character's level, and works out
				  from the per-class levels what each should be (issue 67).
	Parameters	- pPS    : the character.
				  pGot   : the four values the game uses: battle magic power,
				           wizard and priest realm spell reach, assassination level.
				  pWant  : the same four, worked out from the class levels.
	Returns		- Nothing.
	======================================================================== */
static void DebugLevelUses(PLAYER_STATS *pPS, LONG *pGot, LONG *pWant)
{
	PLAYER_CLASS_INFO::TYPE type;
	LONG magic = 0;
	LONG wantMagic = 0, wantWiz = 0, wantPriest = 0, wantBest = 0;
	BOOL fMagicFound = FALSE;

	pPS->mfIsMagicUser(&type, &magic);
	for (SHORT i = 0; i < MAX_PLAYER_CLASSTYPES; ++i)
	{
		PLAYER_CLASS_INFO::TYPE const t = pPS->mfGetClassType(i);
		LONG const lvl = pPS->mfGetLevel(i);

		if (t == PLAYER_CLASS_INFO::NOT_SET)
			continue;
		if (lvl > wantBest)
			wantBest = lvl;
		if ((t == PLAYER_CLASS_INFO::WIZARD || t == PLAYER_CLASS_INFO::MAGICIAN || t == PLAYER_CLASS_INFO::BARD) && lvl > wantWiz)
			wantWiz = lvl;
		if (t == PLAYER_CLASS_INFO::PRIEST && lvl > wantPriest)
			wantPriest = lvl;
		if (!fMagicFound && (t == PLAYER_CLASS_INFO::PRIEST || t == PLAYER_CLASS_INFO::WIZARD ||
		                     (t == PLAYER_CLASS_INFO::BARD && pPS->mfGetLevel(i) > 1)))
		{
			wantMagic = lvl;
			fMagicFound = TRUE;
		}
	}

	pGot[0] = magic;
	pGot[1] = RlmSpellReachLevel(pPS, ITEM_SPELL_MASS_DESTRUCTION, 0);
	pGot[2] = RlmSpellReachLevel(pPS, ITEM_SPELL_BLESS_LAND, 0);
	pGot[3] = AssassinTargetLevel(pPS, 0);
	pWant[0] = wantMagic;
	pWant[1] = wantWiz;
	pWant[2] = wantPriest;
	pWant[3] = wantBest;
}

/* ========================================================================
	Function	- DebugCheckOneLevelItem
	Description - Puts one level item on a character and takes it off,
				  checking THAC0, hit points and spells (issue 67).
	Parameters	- pPS      : the character.
				  hPS      : its stats handle.
				  item     : the level item.
				  what     : its name, for the log.
				  fRebuild : also check a load-style rebuild (Ioun stones only).
				  pFails   : incremented once per failed check.
				  pPriest  : set TRUE when the item unlocked priest spells.
	Returns		- TRUE when the item raised a level for this character.
	======================================================================== */
static BOOL DebugCheckOneLevelItem(PLAYER_STATS *pPS, SHORT const hPS, ITEMTYPE const item,
	char const *what, BOOL const fRebuild, LONG *pFails, BOOL *pPriest)
{
	ObjectList &Inv = pPS->mfGetInventory();
	char const * const name = pPS->mfGetName();
	LONG fails = 0;

	#define CHECK67(cond, text) \
		if (!(cond)) { ++fails; logInfo("[TEST] issue-67 %s, %s: FAIL %s", name, what, text); }

	if (Inv.mfDoesContain(item))
	{
		logInfo("[TEST] issue-67 %s, %s: skipped, already carried", name, what);
		return FALSE;
	}

	LONG const sum0 = DebugLevelSum(pPS);
	SHORT const thac0 = pPS->mfGetTHAC0();
	SHORT const max0 = pPS->mfGetMaxHitPoints();
	SHORT const cur0 = pPS->mfGetCurHitPoints();
	SHORT const reach0 = pPS->mfPriestSpellReach();
	LONG uses0[4], want0[4];
	DebugLevelUses(pPS, uses0, want0);

	/* 1. Pick it up. */
	CHECK67(Inv.mfAddItem(item, 1, 0, FALSE) & ADD_OK, "the item was not added");
	pPS->mfRefreshPriestSpells();

	LONG const sum1 = DebugLevelSum(pPS);
	SHORT const thac1 = pPS->mfGetTHAC0();
	SHORT const max1 = pPS->mfGetMaxHitPoints();
	SHORT const reach1 = pPS->mfPriestSpellReach();
	BOOL const fRaised = (sum1 > sum0);

	CHECK67(sum1 >= sum0, "the level fell");
	CHECK67(thac1 <= thac0, "THAC0 got worse");
	CHECK67(fRaised || (thac1 == thac0 && max1 == max0), "THAC0 or hit points moved with no level gained");
	CHECK67(!fRaised || max1 > max0, "maximum hit points did not rise");
	CHECK67(pPS->mfGetCurHitPoints() == cur0, "current hit points changed on pick-up");
	CHECK67(reach1 >= reach0, "priest spell reach fell");
	for (LONG s = SPELL_INFO::FIRST_PRIEST_SPELL; s <= SPELL_INFO::LAST_PRIEST_SPELL; ++s)
	{
		if (SPELL_INFO::mfGetSpell((SPELL_INFO::TYPE) s).Level <= reach1)
			CHECK67(Inv.mfDoesContain(SpellTypeToItemTypeIdx((SPELL_INFO::TYPE) s)),
				"a priest spell in reach is missing from the list");
	}
	if (reach1 > reach0)
		*pPriest = TRUE;
	{
		/* Battle magic power, realm spell reach and assassination odds count it too. */
		static char const * const useName[4] = {
			"battle magic power", "wizard realm spell reach", "priest realm spell reach", "assassination level" };
		LONG uses1[4], want1[4];
		DebugLevelUses(pPS, uses1, want1);
		for (LONG u = 0; u < 4; ++u)
		{
			if (uses1[u] != want1[u])
			{
				++fails;
				logInfo("[TEST] issue-67 %s, %s: FAIL %s is %ld, the levels say %ld",
					name, what, useName[u], uses1[u], want1[u]);
			}
		}
		if (uses1[0] > uses0[0]) ++gRaisedMagic;
		if (uses1[1] > uses0[1] || uses1[2] > uses0[2]) ++gRaisedReach;
		if (uses1[3] > uses0[3]) ++gRaisedTarget;
	}

	/* 2. Memorise everything, then drop it. */
	pPS->mfMemorizeAllInvSpells();
	DebugDropItem(Inv, item);
	pPS->mfRefreshPriestSpells();

	CHECK67(!Inv.mfDoesContain(item), "the item was not dropped");
	CHECK67(DebugLevelSum(pPS) == sum0, "the level did not come back");
	CHECK67(pPS->mfGetTHAC0() == thac0, "THAC0 did not come back");
	CHECK67(pPS->mfGetMaxHitPoints() == max0, "maximum hit points did not come back");
	{
		LONG usesD[4], wantD[4];
		DebugLevelUses(pPS, usesD, wantD);
		CHECK67(usesD[0] == uses0[0] && usesD[1] == uses0[1] && usesD[2] == uses0[2] && usesD[3] == uses0[3],
			"battle magic power, realm spell reach or assassination level did not come back");
	}
	CHECK67(pPS->mfGetCurHitPoints() > 0, "dropping the item killed the character");
	CHECK67(pPS->mfGetCurHitPoints() <= pPS->mfGetMaxHitPoints(), "current hit points are over the maximum");
	for (LONG lvl = 1; lvl <= 9; ++lvl)
	{
		if (lvl <= 7)
			CHECK67(pPS->mfMemorized(SPELL_INFO::PRIEST, (SPELL_INFO::LEVEL) lvl) <=
			        pPS->mfCanMemorize(SPELL_INFO::PRIEST, (SPELL_INFO::LEVEL) lvl),
				"priest spells memorised beyond the slots left");
		CHECK67(pPS->mfMemorized(SPELL_INFO::WIZARD, (SPELL_INFO::LEVEL) lvl) <=
		        pPS->mfCanMemorize(SPELL_INFO::WIZARD, (SPELL_INFO::LEVEL) lvl),
			"wizard spells memorised beyond the slots left");
	}
	{
		InventoryItor itor(Inv);
		for (itor.mfAdvance(IC_SPELL); itor != Inv.end(); itor.mfAdvanceToNext(IC_SPELL))
		{
			SPELL_INFO::SPELL_ITEM const & const spell =
				SPELL_INFO::mfGetSpell((SPELL_INFO::TYPE) ItemTypes[(*itor)->mfType()].mfGetExtendedData());
			if (spell.Type == SPELL_INFO::PRIEST && (*itor)->mfHowMany() == 0)
				CHECK67(spell.Level <= reach0, "an out-of-reach priest spell is still listed");
		}
	}

	/* 3. Hurt, then put it on and take it off three times: no healing. */
	if (cur0 > 1)
	{
		pPS->mfTakeDamage(cur0 - 1);
		for (LONG k = 0; k < 3; ++k)
		{
			Inv.mfAddItem(item, 1, 0, FALSE);
			DebugDropItem(Inv, item);
		}
		CHECK67(pPS->mfGetCurHitPoints() == 1, "putting the item on and off healed the character");
		CHECK67(pPS->mfGetMaxHitPoints() == max0, "putting the item on and off moved the maximum");
		pPS->mfHeal(cur0 - 1);
	}

	/* 4. Rebuild the item's levels the way loading a save does. The Books and
	      Librams also start a timer on pick-up, so only Ioun stones are replayed. */
	if (fRebuild && fRaised)
	{
		STATSMOD const before = pPS->StatsMod;

		Inv.mfAddItem(item, 1, 0, FALSE);
		SHORT const maxWith = pPS->mfGetMaxHitPoints();
		SHORT const removed = pPS->mfRemoveLevelItemHitPts();

		pPS->StatsMod = before;		// as clearing the mods and rebuilding up to this item does
		ItemTypes[item].mfEffect(BUILD_LONG(item, hPS), PICKUP);
		pPS->mfEndLevelItemRebuild(removed);
		CHECK67(pPS->mfGetMaxHitPoints() == maxWith, "reloading changed the maximum hit points");
		DebugDropItem(Inv, item);
		CHECK67(pPS->mfGetMaxHitPoints() == max0, "maximum hit points did not come back after reloading");
	}
	pPS->mfRefreshPriestSpells();
	CHECK67(pPS->mfGetCurHitPoints() == cur0, "current hit points did not come back");

	#undef CHECK67

	logInfo("[TEST] issue-67 %s, %s: %s (with the item: levels %ld->%ld, THAC0 %d->%d, max hp %d->%d, priest spells to level %d->%d)",
		name, what, fails ? "FAIL" : "PASS", sum0, sum1, thac0, thac1, max0, max1, reach0, reach1);
	*pFails += fails;
	return fRaised;
}

/* ========================================================================
	Function	- DebugCheckLevelUpWithItem
	Description - Levels a character up while it carries an Ioun Fist, then
				  checks hit points with the item on and off (issue 67).
	Parameters	- pPS    : the character; it keeps the new level.
				  fist   : the Ioun Fist item type.
				  pFails : incremented once per failed check.
	Returns		- TRUE when the level-up happened and was checked.
	======================================================================== */
static BOOL DebugCheckLevelUpWithItem(PLAYER_STATS *pPS, ITEMTYPE const fist, LONG *pFails)
{
	ObjectList &Inv = pPS->mfGetInventory();
	char const * const name = pPS->mfGetName();
	LONG fails = 0;
	LONG classes = 0;

	#define CHECK67(cond, text) \
		if (!(cond)) { ++fails; logInfo("[TEST] issue-67 %s, level-up: FAIL %s", name, text); }

	for (SHORT i = 0; i < MAX_PLAYER_CLASSTYPES; ++i)
	{
		if (pPS->mfGetClassType(i) == PLAYER_CLASS_INFO::NOT_SET)
			break;
		if (pPS->mfGetLevel(i) >= 18)
			return FALSE;		// too close to the level cap to level up with the item on
		++classes;
	}
	if (classes == 0 || Inv.mfDoesContain(fist) || pPS->mfGetCurHitPoints() <= 0)
		return FALSE;

	PLAYER_CLASS_INFO::TYPE const type = pPS->mfGetClassType(0);
	LONG const need = ALL_CLASS_EXPERIENCE_TABLE::mfGetMinimumExperience(type,
		(SBYTE) (pPS->mfGetLevel(0) - pPS->mfGetLevelMod(0) + 1)) - pPS->mfGetExp(0);
	SHORT const max0 = pPS->mfGetMaxHitPoints();

	Inv.mfAddItem(fist, 1, 0, FALSE);
	LONG const sumA = DebugLevelSum(pPS);
	SHORT const maxA = pPS->mfGetMaxHitPoints();
	SHORT const curA = pPS->mfGetCurHitPoints();
	SHORT const bonusA = pPS->mfLevelItemHitPts();

	GainExp(pPS, (need + 1) * classes, TRUE);

	SHORT const gained = pPS->mfGetCurHitPoints() - curA;	// a level-up adds its roll to both
	SHORT const maxB = pPS->mfGetMaxHitPoints();
	SHORT const bonusB = pPS->mfLevelItemHitPts();
	LONG const sumB = DebugLevelSum(pPS);

	CHECK67(sumB > sumA, "the character did not level up");
	CHECK67(gained >= 1, "the level-up added no hit points");
	CHECK67(maxB == maxA + gained + (bonusB - bonusA), "the maximum is off after the level-up");

	DebugDropItem(Inv, fist);
	CHECK67(pPS->mfGetMaxHitPoints() == max0 + gained, "without the item, the maximum is not the old one plus the level-up");
	CHECK67(pPS->mfGetCurHitPoints() <= pPS->mfGetMaxHitPoints(), "current hit points are over the maximum");

	Inv.mfAddItem(fist, 1, 0, FALSE);
	CHECK67(pPS->mfGetMaxHitPoints() == maxB, "picking the item up again gave a different maximum");
	DebugDropItem(Inv, fist);

	#undef CHECK67

	logInfo("[TEST] issue-67 %s, level-up with the Ioun Fist: %s (levels %ld->%ld, rolled %d, max hp with item %d->%d, item worth %d->%d)",
		name, fails ? "FAIL" : "PASS", sumA, sumB, gained, maxA, maxB, bonusA, bonusB);
	*pFails += fails;
	return TRUE;
}

/* ========================================================================
	Function	- DebugCheckCandle
	Description - Lights and puts out the Candle of Invocation on a priest,
				  checking levels, hit points and spells (issue 67).  The
				  candle only works on a battlefield; elsewhere the battle
				  flag is set for the call and put back after.
	Parameters	- pPS     : a priest.
				  hPS     : its stats handle.
				  pFails  : incremented once per failed check.
	Returns		- (void)
	======================================================================== */
static void DebugCheckCandle(PLAYER_STATS *pPS, SHORT const hPS, LONG *pFails)
{
	ITEMTYPE const candle = ObjectList::mfGameTypetoItemType(CANDLE_OF_INVOCATION);
	LONG const arg = BUILD_LONG(candle, hPS);
	char const * const name = pPS->mfGetName();
	BOOL const realBattle = fBattleCombat;
	BOOL const savedLight = gfTestMagicLightSwitch;
	LONG fails = 0;

	#define CHECK67(cond, text) \
		if (!(cond)) { ++fails; logInfo("[TEST] issue-67 %s, Candle of Invocation: FAIL %s", name, text); }

	LONG const sum0 = DebugLevelSum(pPS);
	SHORT const thac0 = pPS->mfGetTHAC0();
	SHORT const max0 = pPS->mfGetMaxHitPoints();
	SHORT const cur0 = pPS->mfGetCurHitPoints();

	fBattleCombat = TRUE;
	ItemTypes[candle].mfEffect(arg, ACTIVATE);
	LONG const sum1 = DebugLevelSum(pPS);
	SHORT const max1 = pPS->mfGetMaxHitPoints();
	CHECK67(sum1 > sum0, "lighting it did not raise the level");
	CHECK67(max1 > max0, "lighting it did not raise the maximum hit points");
	CHECK67(pPS->mfGetTHAC0() <= thac0, "THAC0 got worse");
	CHECK67(pPS->mfGetCurHitPoints() == cur0, "lighting it healed");

	pPS->mfMemorizeAllInvSpells();
	ItemTypes[candle].mfEffect(arg, DEACTIVATE);
	fBattleCombat = realBattle;
	gfTestMagicLightSwitch = savedLight;

	CHECK67(DebugLevelSum(pPS) == sum0, "the level did not come back");
	CHECK67(pPS->mfGetTHAC0() == thac0, "THAC0 did not come back");
	CHECK67(pPS->mfGetMaxHitPoints() == max0, "maximum hit points did not come back");
	CHECK67(pPS->mfGetCurHitPoints() > 0 && pPS->mfGetCurHitPoints() <= max0, "current hit points out of range");
	for (LONG lvl = 1; lvl <= 7; ++lvl)
		CHECK67(pPS->mfMemorized(SPELL_INFO::PRIEST, (SPELL_INFO::LEVEL) lvl) <=
		        pPS->mfCanMemorize(SPELL_INFO::PRIEST, (SPELL_INFO::LEVEL) lvl),
			"priest spells memorised beyond the slots left");

	#undef CHECK67

	logInfo("[TEST] issue-67 %s, Candle of Invocation (%s): %s (levels %ld->%ld, max hp %d->%d)",
		name, realBattle ? "on a battlefield" : "battle flag set for the test",
		fails ? "FAIL" : "PASS", sum0, sum1, max0, max1);
	*pFails += fails;
}

/* ========================================================================
	Function	- DebugCheckLevelItems
	Description - Runs every level item on and off each adventurer, and on one
				  other character it raises when no adventurer gains (issue 67).
	Parameters	- cpMessage : buffer that receives the result text.
				  maxLen    : capacity of cpMessage in bytes.
	Returns		- (void)
	======================================================================== */
static void DebugCheckLevelItems(char *cpMessage, LONG maxLen)
{
	extern BOOL fQuietItems;

	static THINGTYPE const items[] = {
		IOUN_FIST, IOUN_HEART, BOOK_OF_EXALTED_DEEDS, BOOK_OF_VILE_DARKNESS,
		LIBRIUM_OF_GAINFUL_CONJURATION, LIBRIUM_OF_INEFFABLE_DAMNATION, LIBRIUM_OF_SILVER_MAGIC
	};
	LONG const	itemCount = sizeof(items) / sizeof(items[0]);
	BOOL const	savedQuiet = fQuietItems;
	LONG		checks = 0;
	LONG		raisedItems = 0;
	LONG		failed = 0;
	BOOL		fPriest = FALSE;

	fQuietItems = TRUE;
	gRaisedMagic = gRaisedReach = gRaisedTarget = 0;

	{
		logInfo("[TEST] issue-67 state: adventure combat %s, battlefield %s",
			gfInCombat ? "yes" : "no", fBattleCombat ? "yes" : "no");
	}

	for (LONG n = 0; n < itemCount; ++n)
	{
		ITEMTYPE const item = ObjectList::mfGameTypetoItemType(items[n]);
		char what[64];

		// Copied: the string manager may move the text on its next call.
		strncpy(what, STRMGR_GetStr(GAME_TTYPE::mfGetSTRMgrId(items[n])), sizeof(what) - 1);
		what[sizeof(what) - 1] = '\0';
		BOOL const fRebuild = (items[n] == IOUN_FIST || items[n] == IOUN_HEART);
		BOOL fRaised = FALSE;

		for (ADVENTURER_TEAM_ITOR advItor = ADVENTURER::begin(); advItor != ADVENTURER::end(); advItor++)
		{
			SHORT const hAvatar = *advItor;
			CAvatar *pAvatar;
			PLAYER_STATS *pPS;

			if (hAvatar == fERROR)
				continue;
			pAvatar = (CAvatar * const)BLKPTR(hAvatar);
			if (pAvatar == NULL || pAvatar->hPlayerStats == fERROR)
				continue;
			pPS = (PLAYER_STATS * const)BLKPTR(pAvatar->hPlayerStats);
			if (pPS == NULL || pPS->mfGetCurHitPoints() <= 0)
				continue;

			if (DebugCheckOneLevelItem(pPS, pAvatar->hPlayerStats, item, what, fRebuild, &failed, &fPriest))
				fRaised = TRUE;
			++checks;
		}

		/* No adventurer qualifies (wrong class or alignment): find a character who does. */
		for (LONG r = 1; !fRaised && r < CHARACTER_COUNT; ++r)
		{
			LONG const id = regents[r].mfGetid();
			SHORT hPS;
			PLAYER_STATS *pPS;

			if (id < 1000 || id >= 3000)
				continue;
			hPS = LoadStats(id, fERROR);
			if (hPS == fERROR)
				continue;
			pPS = (PLAYER_STATS * const)BLKPTR(hPS);
			if (pPS == NULL || pPS->mfGetCurHitPoints() <= 0 || pPS->mfGetInventory().mfDoesContain(item))
				continue;

			/* Probe quietly first, so only a character the item affects is checked. */
			LONG const sum0 = DebugLevelSum(pPS);
			pPS->mfGetInventory().mfAddItem(item, 1, 0, FALSE);
			BOOL const fAffects = (DebugLevelSum(pPS) > sum0);
			DebugDropItem(pPS->mfGetInventory(), item);
			if (!fAffects)
				continue;

			if (DebugCheckOneLevelItem(pPS, hPS, item, what, fRebuild, &failed, &fPriest))
				fRaised = TRUE;
			++checks;
		}

		if (fRaised)
			++raisedItems;
		else
			logInfo("[TEST] issue-67 %s: no character found that it raises", what);
	}

	/* A level-up while carrying, and the Candle, on the first adventurers they suit. */
	BOOL fLevelUp = FALSE;
	BOOL fCandle = FALSE;
	for (ADVENTURER_TEAM_ITOR advItor = ADVENTURER::begin(); advItor != ADVENTURER::end(); advItor++)
	{
		SHORT const hAvatar = *advItor;
		CAvatar *pAvatar;
		PLAYER_STATS *pPS;

		if (hAvatar == fERROR)
			continue;
		pAvatar = (CAvatar * const)BLKPTR(hAvatar);
		if (pAvatar == NULL || pAvatar->hPlayerStats == fERROR)
			continue;
		pPS = (PLAYER_STATS * const)BLKPTR(pAvatar->hPlayerStats);
		if (pPS == NULL || pPS->mfGetCurHitPoints() <= 0)
			continue;

		if (!fCandle && pPS->mfIsType(PLAYER_CLASS_INFO::PRIEST))
		{
			DebugCheckCandle(pPS, pAvatar->hPlayerStats, &failed);
			fCandle = TRUE;
		}
		if (!fLevelUp)
			fLevelUp = DebugCheckLevelUpWithItem(pPS, ObjectList::mfGameTypetoItemType(IOUN_FIST), &failed);
	}

	/* No priest adventurer (a battle has none): use a priest from the roster. */
	for (LONG r = 1; !fCandle && r < CHARACTER_COUNT; ++r)
	{
		LONG const id = regents[r].mfGetid();
		SHORT hPS;
		PLAYER_STATS *pPS;

		if (id < 1000 || id >= 3000)
			continue;
		hPS = LoadStats(id, fERROR);
		if (hPS == fERROR)
			continue;
		pPS = (PLAYER_STATS * const)BLKPTR(hPS);
		if (pPS == NULL || pPS->mfGetCurHitPoints() <= 0 || !pPS->mfIsType(PLAYER_CLASS_INFO::PRIEST))
			continue;

		DebugCheckCandle(pPS, hPS, &failed);
		fCandle = TRUE;
	}

	fQuietItems = savedQuiet;

	/* With no character to read, the regent table level is kept. */
	if (RlmSpellReachLevel(0, ITEM_SPELL_MASS_DESTRUCTION, 7) != 7 || AssassinTargetLevel(0, 9) != 9)
	{
		++failed;
		logInfo("[TEST] issue-67 FAIL with no character the regent table level is not kept");
	}
	logInfo("[TEST] issue-67 other uses: battle magic power raised %ld times, realm spell reach %ld, assassination level %ld",
		gRaisedMagic, gRaisedReach, gRaisedTarget);
	logInfo("[TEST] issue-67 summary: %ld checks, %ld of %ld items raised a level, priest spells %s, level-up %s, candle %s, %ld failed checks",
		checks, raisedItems, itemCount, fPriest ? "unlocked" : "not unlocked",
		fLevelUp ? "checked" : "not checked", fCandle ? "checked" : "not checked", failed);
	snprintf(cpMessage, maxLen,
		"Level items: %ld checks, %ld of %ld items raised a level, %ld failed checks. See winbr.log.",
		checks, raisedItems, itemCount, failed);
}

/* The character and starting values "Set up a level item drop" left for
   "Check the level item drop" (issue 67). */
static SHORT	gDropStats = fERROR;
static ITEMTYPE	gDropSpell = ITEM_NO_THING;
static LONG		gDropSum = 0;
static SHORT	gDropMax = 0;
static SHORT	gDropThac0 = 0;
static SHORT	gDropReach = 0;

/* ========================================================================
	Function	- DebugSetupLevelItemDrop
	Description - Gives the first priest adventurer an Ioun Fist, memorises
				  every spell, and puts a spell only the Fist allows on the
				  first hot box, so a test can drop the Fist by hand (issue 67).
	Parameters	- cpMessage : buffer that receives the result text.
				  maxLen    : capacity of cpMessage in bytes.
	Returns		- (void)
	======================================================================== */
static void DebugSetupLevelItemDrop(char *cpMessage, LONG maxLen)
{
	extern BOOL fQuietItems;

	ITEMTYPE const fist = ObjectList::mfGameTypetoItemType(IOUN_FIST);
	LONG slot = 0;

	gDropStats = fERROR;
	for (ADVENTURER_TEAM_ITOR advItor = ADVENTURER::begin(); advItor != ADVENTURER::end(); advItor++, ++slot)
	{
		SHORT const hAvatar = *advItor;
		CAvatar *pAvatar;
		PLAYER_STATS *pPS;

		if (hAvatar == fERROR)
			continue;
		pAvatar = (CAvatar * const)BLKPTR(hAvatar);
		if (pAvatar == NULL || pAvatar->hPlayerStats == fERROR)
			continue;
		pPS = (PLAYER_STATS * const)BLKPTR(pAvatar->hPlayerStats);
		if (pPS == NULL || !pPS->mfIsType(PLAYER_CLASS_INFO::PRIEST) || pPS->mfGetInventory().mfDoesContain(fist))
			continue;

		ObjectList &Inv = pPS->mfGetInventory();
		BOOL const savedQuiet = fQuietItems;

		gDropSum = DebugLevelSum(pPS);
		gDropMax = pPS->mfGetMaxHitPoints();
		gDropThac0 = pPS->mfGetTHAC0();
		gDropReach = pPS->mfPriestSpellReach();

		fQuietItems = TRUE;
		Inv.mfAddItem(fist, 1, 0, FALSE);
		fQuietItems = savedQuiet;
		pPS->mfRefreshPriestSpells();
		pPS->mfMemorizeAllInvSpells();

		/* A memorised spell above the old reach goes on the first hot box. */
		gDropSpell = ITEM_NO_THING;
		{
			InventoryItor itor(Inv);
			for (itor.mfAdvance(IC_SPELL); itor != Inv.end(); itor.mfAdvanceToNext(IC_SPELL))
			{
				SPELL_INFO::SPELL_ITEM const & const spell =
					SPELL_INFO::mfGetSpell((SPELL_INFO::TYPE) ItemTypes[(*itor)->mfType()].mfGetExtendedData());
				if (spell.Type == SPELL_INFO::PRIEST && spell.Level > gDropReach && (*itor)->mfHowMany() > 0)
				{
					gDropSpell = (*itor)->mfType();
					Inv.mfChangeSpellBox(0, itor.mfGetCurrentInvIndex());
					break;
				}
			}
		}

		/* Which row of the Magic list the Fist is on. */
		LONG row = 0;
		{
			InventoryItor itor(Inv);
			for (itor.mfAdvance(IC_MAGITEM); itor != Inv.end() && (*itor)->mfType() != fist; itor.mfAdvanceToNext(IC_MAGITEM))
				++row;
		}

		gDropStats = pAvatar->hPlayerStats;
		logInfo("[TEST] issue-67 drop-setup: %s, party slot %ld, Ioun Fist row %ld, extra spell %s, max hp %d->%d, THAC0 %d->%d, priest spells to level %d->%d",
			pPS->mfGetName(), slot, row, gDropSpell != ITEM_NO_THING ? "memorised" : "none",
			gDropMax, pPS->mfGetMaxHitPoints(), gDropThac0, pPS->mfGetTHAC0(), gDropReach, pPS->mfPriestSpellReach());
		snprintf(cpMessage, maxLen, "%s now carries an Ioun Fist. Drop it from the Magic list.", pPS->mfGetName());
		return;
	}

	logInfo("[TEST] issue-67 drop-setup: no priest adventurer without an Ioun Fist");
	snprintf(cpMessage, maxLen, "No priest in the party to give an Ioun Fist to.");
}

/* ========================================================================
	Function	- DebugCheckLevelItemDrop
	Description - After the Ioun Fist was dropped by hand: checks the priest is
				  back to normal and the extra spell forgotten and off the hot bar (issue 67).
	Parameters	- cpMessage : buffer that receives the result text.
				  maxLen    : capacity of cpMessage in bytes.
	Returns		- (void)
	======================================================================== */
static void DebugCheckLevelItemDrop(char *cpMessage, LONG maxLen)
{
	ITEMTYPE const fist = ObjectList::mfGameTypetoItemType(IOUN_FIST);
	LONG fails = 0;

	if (gDropStats == fERROR)
	{
		snprintf(cpMessage, maxLen, "Run \"Set up a level item drop\" first.");
		return;
	}

	PLAYER_STATS * const pPS = (PLAYER_STATS * const)BLKPTR(gDropStats);
	ObjectList &Inv = pPS->mfGetInventory();
	char const * const name = pPS->mfGetName();

	#define CHECK67(cond, text) \
		if (!(cond)) { ++fails; logInfo("[TEST] issue-67 drop-check %s: FAIL %s", name, text); }

	CHECK67(!Inv.mfDoesContain(fist), "the Ioun Fist is still carried");
	CHECK67(DebugLevelSum(pPS) == gDropSum, "the level did not come back");
	CHECK67(pPS->mfGetTHAC0() == gDropThac0, "THAC0 did not come back");
	CHECK67(pPS->mfGetMaxHitPoints() == gDropMax, "maximum hit points did not come back");
	CHECK67(pPS->mfGetCurHitPoints() > 0 && pPS->mfGetCurHitPoints() <= gDropMax, "current hit points out of range");
	CHECK67(gDropSpell != ITEM_NO_THING, "the setup found no extra spell to memorise");
	for (LONG lvl = 1; lvl <= 7; ++lvl)
		CHECK67(pPS->mfMemorized(SPELL_INFO::PRIEST, (SPELL_INFO::LEVEL) lvl) <=
		        pPS->mfCanMemorize(SPELL_INFO::PRIEST, (SPELL_INFO::LEVEL) lvl),
			"priest spells memorised beyond the slots left");
	if (gDropSpell != ITEM_NO_THING)
	{
		CHECK67(!Inv.mfCanICastSpell(gDropSpell), "the extra spell can still be cast");

		CHECK67(Inv.mfGetSpellBox(0) == fERROR, "the forgotten spell is still on the hot bar");

		/* Press its hot box the way the hot bar does: it must cast nothing. */
		SHORT const before = pPS->mfMemorized(SPELL_INFO::PRIEST,
			SPELL_INFO::mfGetSpell((SPELL_INFO::TYPE) ItemTypes[gDropSpell].mfGetExtendedData()).Level);
		Inv.mfActivateSpellBox(0);
		CHECK67(pPS->mfMemorized(SPELL_INFO::PRIEST,
			SPELL_INFO::mfGetSpell((SPELL_INFO::TYPE) ItemTypes[gDropSpell].mfGetExtendedData()).Level) == before,
			"pressing the hot box changed the memorised spells");
	}

	#undef CHECK67

	logInfo("[TEST] issue-67 drop-check: %s %s (max hp %d, THAC0 %d)", name, fails ? "FAIL" : "PASS",
		pPS->mfGetMaxHitPoints(), pPS->mfGetTHAC0());
	snprintf(cpMessage, maxLen, "Level item drop: %s, %ld failed checks. See winbr.log.", fails ? "FAIL" : "PASS", fails);
	gDropStats = fERROR;
}

/* ========================================================================
	Function	- DebugUnitHasRegentIcon
	Description - Returns TRUE when the unit slot's map icon is in one of the
				  regent icon ranges (ordinary regents plus the Gorgon,
				  Spider King, and Rhuobhe special-regent icons).  Unlike
				  IsRegent(), this inspects only the icon and does not depend
				  on the realm->regent->unit back-link, so it still recognises
				  a unit whose regent-table link has been severed (the exact
				  "zombie regent" condition issue 90 is chasing).
	Parameters	- iUnit : unit-array index to inspect.
	Returns		- TRUE if the unit carries a regent-class icon, else FALSE.
	======================================================================== */
static BOOL DebugUnitHasRegentIcon(LONG iUnit)
{
	LONG const icon = (LONG)units[iUnit].Icon;

	return (icon >= (LONG)REG_LORDM1_UNIT_ICON && icon <= (LONG)REG_GLADY1_UNIT_ICON)
		|| icon == (LONG)GORGON_UNIT_ICON
		|| icon == (LONG)SPIDERKING_UNIT_ICON
		|| icon == (LONG)RHUOBHE_UNIT_ICON;
}

/* ========================================================================
	Function	- DebugFindRegentForUnit
	Description - Reverse-looks-up the regents[] table for the entry whose
				  mfGetunit() currently points at iUnit.
	Parameters	- iUnit : unit-array index to search for.
	Returns		- The regents[] index that owns this unit, or fERROR when no
				  regent entry references it (an orphaned / zombie unit).
	======================================================================== */
static SHORT DebugFindRegentForUnit(LONG iUnit)
{
	SHORT r;

	for (r = 1; r < CHARACTER_COUNT; ++r)
	{
		if (regents[r].mfGetunit() == (SHORT)iUnit)
			return r;
	}

	return fERROR;
}

/* ========================================================================
	Function	- DebugRealmName
	Description - Safe realm-name lookup that bounds-checks the realm index
				  before dereferencing realm[] so a corrupt unit slot cannot
				  fault the dump.
	Parameters	- realmIndex : realm index to name.
	Returns		- The realm's display name, or "?" when out of range.
	======================================================================== */
static char const *DebugRealmName(LONG realmIndex)
{
	if (realmIndex < 0 || realmIndex >= REALM::REALM_COUNT)
		return "?";

	return realm[realmIndex].mfGetName();
}

/* ========================================================================
	Function	- DebugProvinceName
	Description - Safe province-name lookup that bounds-checks the province
				  index before dereferencing province[].
	Parameters	- provIndex : province index to name.
	Returns		- The province's display name, "(none)" for NO_PROVINCE, or
				  "?" when out of range / unnamed.
	======================================================================== */
static char const *DebugProvinceName(LONG provIndex)
{
	if (provIndex == NO_PROVINCE)
		return "(none)";
	if (provIndex < 0 || provIndex >= PROVINCE_COUNT)
		return "?";
	if (province[provIndex].name == NULL)
		return "?";

	return province[provIndex].name;
}

/* ========================================================================
	Function	- DebugDumpRealmUnitsAndRegents
	Description - Investigation aid for issue 90 ("killed regent does not
				  leave the realm map").  Writes, via LOGGER.H, a full census
				  of the realm-map state:
				    1. Every occupied unit slot (one whose province, icon, or
				       avatar handle is set), with the fields that matter for
				       post-battle cleanup: realm, province, icon, Joined,
				       NextUnit, DestProvince, MovePart, id, iHandle, and the
				       IsRegent / IsLieutenant classification.
				    2. Every live regents[] entry (mfGetunit() != 0), with its
				       realm, owned unit index, id, icon, and whether the realm
				       still points back at it as its regent.
				    3. An anomaly pass that flags "zombie regent" units: a unit
				       that still occupies a province and carries a regent-class
				       icon but is no longer referenced by any regents[] entry
				       (regent reported dead yet the unit lingers and keeps the
				       province engaged).
				  All detail goes to winbr.log; the caller shows a short
				  summary (counts + anomaly total) in a message box.
	Parameters	- pUnitCount    : receives the number of occupied unit slots.
				  pRegentCount  : receives the number of live regent entries.
				  pAnomalyCount : receives the number of zombie-regent flags.
				  Any pointer may be NULL.
	Returns		- (void)
	======================================================================== */
static void DebugDumpRealmUnitsAndRegents(LONG *pUnitCount, LONG *pRegentCount, LONG *pAnomalyCount)
{
	LONG i;
	LONG unitCount = 0;
	LONG regentCount = 0;
	LONG anomalyCount = 0;

	logInfo("[DEBUG] ===== Realm units & regents dump (issue 90) - HomeRealm:%s =====",
		DebugRealmName(HomeRealm));

	logInfo("[DEBUG] -- Occupied unit slots --");
	for (i = 1; i < MAX_UNITS; ++i)
	{
		// A real map unit always carries a map icon; empty slots have
		// Icon == NO_MAP_ICON.  (Do not test iHandle here: on the realm map it
		// is the shared icon-bitmap handle, which is set for every slot.)
		BOOL const fOccupied = (units[i].Icon != NO_MAP_ICON)
			|| (units[i].province != NO_PROVINCE);

		if (!fOccupied)
			continue;

		++unitCount;

		logInfo("[DEBUG] unit[%ld] realm:%s prov:%s icon:%ld joined:%ld next:%ld dest:%s movePart:%ld id:%ld handle:%ld %s%s",
			i,
			DebugRealmName((LONG)units[i].Realm),
			DebugProvinceName((LONG)units[i].province),
			(LONG)units[i].Icon,
			(LONG)units[i].Joined,
			(LONG)units[i].NextUnit,
			DebugProvinceName((LONG)units[i].DestProvince),
			(LONG)units[i].MovePart,
			(LONG)units[i].id,
			(LONG)units[i].iHandle,
			IsRegent(i) ? "[REGENT]" : "",
			IsLieutenant(i) ? "[LIEUTENANT]" : "");
	}

	logInfo("[DEBUG] -- Live regent table entries --");
	for (i = 1; i < CHARACTER_COUNT; ++i)
	{
		SHORT const regentUnit = regents[i].mfGetunit();
		LONG const regentRealm = (LONG)regents[i].mfGetRealm();
		BOOL fRealmPointsBack;

		// unit == 0 means an unused slot; unit == -1 means a dead regent.
		if (regentUnit == 0)
			continue;

		++regentCount;

		fRealmPointsBack = (regentRealm >= 0 && regentRealm < REALM::REALM_COUNT
			&& realm[regentRealm].mfGetRegent() == i);

		logInfo("[DEBUG] regent[%ld] realm:%s unit:%ld id:%ld icon:%ld %s%s",
			i,
			DebugRealmName(regentRealm),
			(LONG)regentUnit,
			(LONG)regents[i].mfGetid(),
			(LONG)regents[i].mfGeticon(),
			(regentUnit == -1) ? "[DEAD]" : "",
			fRealmPointsBack ? "[REALM-REGENT]" : "");
	}

	logInfo("[DEBUG] -- Anomaly pass: zombie regent units --");
	for (i = 1; i < MAX_UNITS; ++i)
	{
		// A real map unit always carries a map icon; empty slots have
		// Icon == NO_MAP_ICON.  (Do not test iHandle here: on the realm map it
		// is the shared icon-bitmap handle, which is set for every slot.)
		BOOL const fOccupied = (units[i].Icon != NO_MAP_ICON)
			|| (units[i].province != NO_PROVINCE);

		if (!fOccupied || !DebugUnitHasRegentIcon(i))
			continue;

		// A regent-class unit that no regents[] entry owns is orphaned: the
		// regent was reported dead but the unit slot was never cleared.
		if (DebugFindRegentForUnit(i) == fERROR)
		{
			++anomalyCount;
			logInfo("[DEBUG] ANOMALY zombie regent unit[%ld] realm:%s prov:%s icon:%ld dest:%s movePart:%ld - regent-class icon with no regents[] owner",
				i,
				DebugRealmName((LONG)units[i].Realm),
				DebugProvinceName((LONG)units[i].province),
				(LONG)units[i].Icon,
				DebugProvinceName((LONG)units[i].DestProvince),
				(LONG)units[i].MovePart);
		}
	}

	logInfo("[DEBUG] ===== End dump: %ld unit(s), %ld regent(s), %ld anomaly(ies) =====",
		unitCount, regentCount, anomalyCount);

	if (pUnitCount != NULL)
		*pUnitCount = unitCount;
	if (pRegentCount != NULL)
		*pRegentCount = regentCount;
	if (pAnomalyCount != NULL)
		*pAnomalyCount = anomalyCount;
}

/* ========================================================================
	Function	- DebugSetupIssue38BattleTest
	Description - Stages the issue 38 repro scenario so the fix (player battles
				  resolve before NPC-vs-NPC battles) can be exercised in-game.
				  In one province it places three stationary stacks:
				    1. a player (HomeRealm) stack,
				    2. an allied NPC stack, and
				    3. an enemy NPC stack.
				  and sets the diplomacy so the player and ally are full allies
				  and both are at war with the enemy.  With the fix the player is
				  offered the battle against the enemy on the next end-of-turn
				  resolution instead of it being starved by the ally's NPC-vs-NPC
				  auto-battle.  The ally stack is created first so it tends to
				  take a lower unit-array index than the player (the ordering that
				  starved the player pre-fix).  Ordinary military units are used
				  (regular unit ids), so creation and battle go through the
				  standard, well-exercised code paths.
				  All state changes are local (fSend == FALSE); this is a
				  single-player realm-mode test aid.
	Parameters	- cpResult  : caller buffer that receives a human-readable
				              summary shown in the result message box.
				  resultLen : capacity of cpResult in bytes.
	Returns		- (void)
	======================================================================== */
static void DebugSetupIssue38BattleTest(char *cpResult, LONG resultLen)
{
	LONG stagingProv = NO_PROVINCE;
	REALM::REALM_TYPE allyRealm = REALM::NO_COUNTRY;
	REALM::REALM_TYPE enemyRealm = REALM::NO_COUNTRY;
	LONG r;
	LONG iPlayerUnit, iAllyUnit, iEnemyUnit;
	SHORT regentIdx;

	if (cpResult == NULL || resultLen <= 0)
		return;

	// --- pick a staging province: the player's regent province, else the
	//     first province the player owns.
	regentIdx = realm[HomeRealm].mfGetRegent();
	if (regentIdx > 0)
	{
		SHORT const regentUnit = regents[regentIdx].mfGetunit();
		if (regentUnit > 0 && regentUnit < MAX_UNITS
			&& units[regentUnit].province != NO_PROVINCE)
			stagingProv = (LONG)units[regentUnit].province;
	}
	if (stagingProv == NO_PROVINCE)
	{
		LONG p;
		for (p = 1; p < PROVINCE_COUNT; ++p)
		{
			if (province[p].Realm == HomeRealm)
			{
				stagingProv = p;
				break;
			}
		}
	}
	if (stagingProv == NO_PROVINCE)
	{
		snprintf(cpResult, resultLen,
			"Could not find a province owned by your realm to stage the test.");
		return;
	}

	// --- pick an ally realm: an existing NPC land realm that is not the player.
	for (r = REALM::FIRST_REALM; r < LAND_REALM_COUNT; ++r)
	{
		if (r == (LONG)HomeRealm || !realm[r].mfExists() || realm[r].mfIsPlayerCtrl())
			continue;
		allyRealm = (REALM::REALM_TYPE)r;
		break;
	}
	// --- pick an enemy realm: a different existing NPC land realm.
	for (r = REALM::FIRST_REALM; r < LAND_REALM_COUNT; ++r)
	{
		if (r == (LONG)HomeRealm || r == (LONG)allyRealm
			|| !realm[r].mfExists() || realm[r].mfIsPlayerCtrl())
			continue;
		enemyRealm = (REALM::REALM_TYPE)r;
		break;
	}
	if (allyRealm == REALM::NO_COUNTRY || enemyRealm == REALM::NO_COUNTRY)
	{
		snprintf(cpResult, resultLen,
			"Need at least two other NPC realms in play to set up the test.");
		return;
	}

	// --- diplomacy: player <-> ally full alliance; player/ally <-> enemy at war.
	RealmStatus[HomeRealm][allyRealm]  = STATUS_FULL_ALLIANCE;
	RealmStatus[allyRealm][HomeRealm]  = STATUS_FULL_ALLIANCE;
	RealmStatus[HomeRealm][enemyRealm] = STATUS_AT_WAR;
	RealmStatus[enemyRealm][HomeRealm] = STATUS_AT_WAR;
	RealmStatus[allyRealm][enemyRealm] = STATUS_AT_WAR;
	RealmStatus[enemyRealm][allyRealm] = STATUS_AT_WAR;

	// --- create the three stacks (ally first, then player, then enemy).
	//     Ordinary military icons are used so CreateUnit's default id lookup
	//     (UnitTypeID[icon]) is valid; special/regent icons are out of that
	//     table's range and must not be used here.
	iAllyUnit   = CreateUnit((PROVINCE)stagingProv, A_INF_UNIT_ICON, 0, allyRealm, FALSE);
	iPlayerUnit = CreateUnit((PROVINCE)stagingProv, A_KNT_UNIT_ICON, 0, HomeRealm, FALSE);
	iEnemyUnit  = CreateUnit((PROVINCE)stagingProv, A_CAV_UNIT_ICON, 0, enemyRealm, FALSE);

	if (iAllyUnit == fERROR || iPlayerUnit == fERROR || iEnemyUnit == fERROR)
	{
		snprintf(cpResult, resultLen,
			"Ran out of unit slots while staging the test (player:%ld ally:%ld enemy:%ld).",
			iPlayerUnit, iAllyUnit, iEnemyUnit);
		return;
	}

	fRedrawAll = TRUE;

	logInfo("[DEBUG] issue-38 battle test staged in prov:%s - player:%s unit:%ld ally:%s unit:%ld enemy:%s unit:%ld",
		DebugProvinceName(stagingProv),
		DebugRealmName((LONG)HomeRealm),  iPlayerUnit,
		DebugRealmName((LONG)allyRealm),  iAllyUnit,
		DebugRealmName((LONG)enemyRealm), iEnemyUnit);

	snprintf(cpResult, resultLen,
		"Staged in %s: your unit + allied %s + enemy %s, at war as needed. "
		"Finish your turn: with the fix you should be offered the battle against "
		"%s instead of it being starved by the ally. See winbr.log.",
		DebugProvinceName(stagingProv),
		DebugRealmName((LONG)allyRealm),
		DebugRealmName((LONG)enemyRealm),
		DebugRealmName((LONG)enemyRealm));
}

/* ========================================================================
	Function	- DebugCorruptAdvScenarioFile
	Description - Appends one byte of value 10 to advscn.dat, the Adventures
				  Only scenario file, leaving it one byte longer than the
				  fixed-size record the game writes.

				  This reproduces what an older build could leave behind.
				  The file used to be opened in text mode, so a byte of
				  value 10 anywhere in it went to disk as two bytes and
				  shifted every value after it, including the selected site
				  that indexes the eight-entry site list.

				  After clicking this, start an Adventures Only game.  The
				  scenario file should be refused and rebuilt, with a warning
				  in winbr.log, and the site screen should come up with the
				  first site selected rather than a garbage one. (issue 133)
	Parameters	- cpResult  : buffer for the message shown to the developer.
				  resultLen : size of that buffer in bytes.
	Returns		- (void)
	======================================================================== */
static void DebugCorruptAdvScenarioFile(char *cpResult, LONG resultLen)
{
	FILE			*fp;
	long			 sizeBefore;
	unsigned char	 stray = 10;

	fp = fopen("advscn.dat", "rb");
	if (fp == NULL)
	{
		snprintf(cpResult, resultLen,
			"advscn.dat does not exist yet. Start an Adventures Only game and "
			"launch an adventure first, then try again.");
		return;
	}

	fseek(fp, 0, SEEK_END);
	sizeBefore = ftell(fp);
	fclose(fp);

	fp = fopen("advscn.dat", "ab");
	if (fp == NULL)
	{
		snprintf(cpResult, resultLen, "Could not open advscn.dat for appending.");
		logWarn("DebugCorruptAdvScenarioFile: could not open advscn.dat for appending");
		return;
	}

	fwrite(&stray, sizeof(stray), 1, fp);
	fclose(fp);

	logInfo("DebugCorruptAdvScenarioFile: advscn.dat grown from %ld to %ld bytes",
			sizeBefore, sizeBefore + 1);

	snprintf(cpResult, resultLen,
		"advscn.dat grown from %ld to %ld bytes. Start an Adventures Only game: "
		"the file should be ignored and rebuilt, with a warning in winbr.log, and "
		"the first site should be selected.",
		sizeBefore, sizeBefore + 1);
}

/* ========================================================================
	Function	- DebugCheckHoldingLimits
	Description - Adds up each province's law, temple, guild and source
				  levels and logs every type over the province's limit: its
				  level for law, temples and guilds, its magic level for
				  sources (issue 68).
	Parameters	- cpMessage : buffer that receives the result text.
				  maxLen    : capacity of cpMessage in bytes.
	Returns		- (void)
	======================================================================== */
static void DebugCheckHoldingLimits(char *cpMessage, LONG maxLen)
{
	LONG	checked = 0;
	LONG	over = 0;
	LONG	p;

	for (p = 1; p < PROVINCE_COUNT; ++p)
	{
		LONG	law = 0, temple = 0, guild = 0, source = 0;
		LONG	first = province[p].FirstPlace;
		LONG	i = first;
		LONG	next = first;
		LONG	steps = 0;

		if (first <= 0 || first >= MAX_PLACES)
			continue;

		/* Walk the province's holdings; the last one links to 0. */
		while (next != 0 && i > 0 && i < MAX_PLACES && steps++ < MAX_PLACES)
		{
			switch (places[i].Icon)
			{
				case LAW1_ICON:		law += places[i].Level;		break;
				case TEMPLE1_ICON:	temple += places[i].Level;	break;
				case GUILD1_ICON:	guild += places[i].Level;	break;
				case SOURCE1_ICON:	source += places[i].Level;	break;
				default:			break;
			}
			next = places[i].NextPlace;
			i = first + next;
		}
		++checked;

		if (law > province[p].CivLevel)
		{
			++over;
			logInfo("[TEST] issue-68 FAIL %s: law %ld over province level %d",
				DebugProvinceName(p), law, province[p].CivLevel);
		}
		if (temple > province[p].CivLevel)
		{
			++over;
			logInfo("[TEST] issue-68 FAIL %s: temples %ld over province level %d",
				DebugProvinceName(p), temple, province[p].CivLevel);
		}
		if (guild > province[p].CivLevel)
		{
			++over;
			logInfo("[TEST] issue-68 FAIL %s: guilds %ld over province level %d",
				DebugProvinceName(p), guild, province[p].CivLevel);
		}
		if (source > province[p].MagLevel)
		{
			++over;
			logInfo("[TEST] issue-68 FAIL %s: sources %ld over magic level %d",
				DebugProvinceName(p), source, province[p].MagLevel);
		}
	}

	logInfo("[TEST] issue-68 summary: %ld provinces checked, %ld holding totals over a limit",
		checked, over);
	snprintf(cpMessage, maxLen,
		"Holding limits: %ld provinces checked, %ld totals over a limit. See winbr.log.",
		checked, over);
}

/* From mapai.cpp: the realm a trigger's tests pick out, or NO_COUNTRY. */
REALM::REALM_TYPE TestTriggers(USHORT Triggers);

/* ========================================================================
	Function	- DebugCheckAllyTriggers
	Description - For each realm, asks the trigger test "a hated neighbour"
				  for a target, with the realm hating every other realm but
				  itself. With every other realm made its full ally no realm
				  may be picked; with every other realm neutral, a realm with
				  neighbours must pick one of them. Logs each failure and a
				  summary (issue 96), then puts every status and opinion back.
	Parameters	- cpMessage : buffer that receives the result text.
				  maxLen    : capacity of cpMessage in bytes.
	Returns		- (void)
	======================================================================== */
static void DebugCheckAllyTriggers(char *cpMessage, LONG maxLen)
{
	REALM::REALM_TYPE const savedCurrent = CurrentRealm;
	USHORT const tests = TEST_ADJACENT + TEST_HATED;
	UBYTE	savedStatus[LAND_REALM_COUNT];
	UBYTE	savedReaction[LAND_REALM_COUNT];
	LONG	checked = 0;
	LONG	failed = 0;
	LONG	r, a;

	for (r = REALM::FIRST_REALM; r < LAND_REALM_COUNT; ++r)
	{
		REALM::REALM_TYPE target;
		BOOL hasNeighbour = FALSE;

		if (!realm[r].mfExists())
			continue;

		for (a = REALM::FIRST_REALM; a < LAND_REALM_COUNT && !hasNeighbour; ++a)
			if (a != r && TestAdjacent((REALM::REALM_TYPE)r, (REALM::REALM_TYPE)a))
				hasNeighbour = TRUE;

		for (a = 0; a < LAND_REALM_COUNT; ++a)
		{
			savedStatus[a] = RealmStatus[r][a];
			savedReaction[a] = RealmReaction[r][a];
			RealmReaction[r][a] = (a == r) ? 100 : 0;	/* hate everyone else */
		}
		CurrentRealm = (REALM::REALM_TYPE)r;

		/* Every other realm a full ally: none may be picked. */
		for (a = 0; a < LAND_REALM_COUNT; ++a)
			RealmStatus[r][a] = STATUS_FULL_ALLIANCE;
		target = TestTriggers(tests);
		if (target != REALM::NO_COUNTRY)
		{
			++failed;
			logInfo("[TEST] issue-96 FAIL %s: trigger aimed at its full ally %s",
				realm[r].mfGetName(), realm[target].mfGetName());
		}

		/* Every other realm neutral: a realm with neighbours picks one. */
		for (a = 0; a < LAND_REALM_COUNT; ++a)
			RealmStatus[r][a] = (a == r) ? STATUS_FULL_ALLIANCE : STATUS_NEUTRAL;
		target = TestTriggers(tests);
		if (hasNeighbour && (target == REALM::NO_COUNTRY || target == (REALM::REALM_TYPE)r))
		{
			++failed;
			logInfo("[TEST] issue-96 FAIL %s: trigger with no allies picked no neighbour",
				realm[r].mfGetName());
		}

		for (a = 0; a < LAND_REALM_COUNT; ++a)
		{
			RealmStatus[r][a] = savedStatus[a];
			RealmReaction[r][a] = savedReaction[a];
		}
		++checked;
	}
	CurrentRealm = savedCurrent;

	logInfo("[TEST] issue-96 summary: %ld realms checked, %ld trigger targets wrong",
		checked, failed);
	snprintf(cpMessage, maxLen,
		"Ally triggers: %ld realms checked, %ld targets wrong. See winbr.log.",
		checked, failed);
}

/* -----------------------------------------------------------------------
   Win32 child-window control IDs used by the debug test window.
   Values are in the 4100 range to avoid collisions with any standard
   dialog resource IDs used elsewhere in the project.
   ----------------------------------------------------------------------- */
enum
{
	/* Static label at the top of the window. */
	DBGWIND_CTL_LABEL = 4100,

	/* Edit control for entering the item name / id to grant. */
	DBGWIND_CTL_ITEM_EDIT = 4101,

	/* "Grant item" push-button. */
	DBGWIND_CTL_GRANT_BTN = 4102,

	/* "Assassinate random unit" push-button. */
	DBGWIND_CTL_ASSASSINATE_BTN = 4103,

	/* "Show end-of-adventure event" push-button. */
	DBGWIND_CTL_ADVENTURE_END_BTN = 4104,

	/* "Spot all enemies" push-button. */
	DBGWIND_CTL_SPOT_ALL_BTN = 4105,

	/* "Clear spotted flags" push-button. */
	DBGWIND_CTL_CLEAR_SPOTTED_BTN = 4106,

	/* "Dump AI state to log" push-button. */
	DBGWIND_CTL_DUMP_AI_BTN = 4107,

	/* "Purge animation art" push-button. */
	DBGWIND_CTL_PURGE_ANIM_BTN = 4108,

	/* "Dump realm units & regents to log" push-button. */
	DBGWIND_CTL_DUMP_UNITS_BTN = 4109,

	/* "Set up issue 38 battle test" push-button. */
	DBGWIND_CTL_SETUP_BATTLE_BTN = 4110,

	/* "Corrupt advscn.dat" push-button. */
	DBGWIND_CTL_CORRUPT_ADVSCN_BTN = 4111,

	/* "Dump Battles Only enemy realms" push-button. */
	DBGWIND_CTL_DUMP_BTL_REALMS_BTN = 4112,

	/* "Fill the carry limit" push-button. */
	DBGWIND_CTL_FILL_CARRY_BTN = 4113,

	/* "Check level items" push-button. */
	DBGWIND_CTL_LEVEL_ITEMS_BTN = 4114,

	/* "Set up a level item drop" and "Check the level item drop" push-buttons. */
	DBGWIND_CTL_SETUP_DROP_BTN = 4115,
	DBGWIND_CTL_CHECK_DROP_BTN = 4116,

	/* "Check holding limits" push-button. */
	DBGWIND_CTL_HOLDING_LIMITS_BTN = 4117,

	/* "Check ally triggers" push-button. */
	DBGWIND_CTL_ALLY_TRIGGERS_BTN = 4118
};

/* TRUE once "BirpDebugTestWindow" has been successfully registered with
   the Win32 class atom table.  Prevents redundant RegisterClass() calls
   across multiple debug window invocations. */
static BOOL gDebugWindowClassRegistered = FALSE;

/* Holds the action selected by the developer before DestroyWindow() is
   called.  Read by DebugShowWindowAndGetSelection() after the message
   loop exits. */
static DEBUG_TEST_ACTION gSelectedAction = DEBUG_TEST_ACTION_NONE;

/* Holds the item name text captured from DBGWIND_CTL_ITEM_EDIT before
   DestroyWindow() is called. */
static char gSelectedItemName[128];

/* ========================================================================
	Function	- DebugWindowProc
	Description - Win32 window procedure for the "BirpDebugTestWindow"
				  class.  Handles three messages:
				    WM_CREATE  : creates all child controls (static label,
				                 edit box, and three push-buttons).
				    WM_COMMAND : handles button clicks; captures the item
				                 name from the edit control when needed,
				                 writes the selection to gSelectedAction /
				                 gSelectedItemName, then destroys the window
				                 to unblock the message loop in
				                 DebugShowWindowAndGetSelection().
				    WM_CLOSE   : destroys the window (leaves gSelectedAction
				                 as DEBUG_TEST_ACTION_NONE).
				  All other messages are forwarded to DefWindowProc().
	Parameters	- hwnd   : handle to the debug test window.
				  msg    : Win32 message identifier.
				  wParam : message-specific data (word parameter).
				  lParam : message-specific data (long parameter); unused
				           here but accepted to match the WNDPROC signature.
	Returns		- 0 for messages handled internally; result of DefWindowProc
				  for all others.
	======================================================================== */
static LRESULT CALLBACK DebugWindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	(void)lParam;

	switch (msg)
	{
		case WM_CREATE:
			CreateWindowEx(0, "STATIC",
				"Please select one of the following test options:",
				WS_CHILD | WS_VISIBLE,
				12, 14, 430, 20,
				hwnd, (HMENU)DBGWIND_CTL_LABEL, GetModuleHandle(NULL), NULL);

			CreateWindowEx(0, "BUTTON",
				"Grant item (adventure only)",
				WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
				12, 46, 220, 24,
				hwnd, (HMENU)DBGWIND_CTL_GRANT_BTN, GetModuleHandle(NULL), NULL);

			CreateWindowEx(WS_EX_CLIENTEDGE, "EDIT",
				"KEY_WHITE",
				WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
				238, 46, 192, 24,
				hwnd, (HMENU)DBGWIND_CTL_ITEM_EDIT, GetModuleHandle(NULL), NULL);

			CreateWindowEx(0, "BUTTON",
				"Assassinate one of your random units (realm only)",
				WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
				12, 84, 418, 24,
				hwnd, (HMENU)DBGWIND_CTL_ASSASSINATE_BTN, GetModuleHandle(NULL), NULL);

			CreateWindowEx(0, "BUTTON",
				"Show end-of-adventure event (adventure only)",
				WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
				12, 122, 418, 24,
				hwnd, (HMENU)DBGWIND_CTL_ADVENTURE_END_BTN, GetModuleHandle(NULL), NULL);

			CreateWindowEx(0, "BUTTON",
				"Spot all enemies - party will auto-target them (adventure only)",
				WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
				12, 160, 418, 24,
				hwnd, (HMENU)DBGWIND_CTL_SPOT_ALL_BTN, GetModuleHandle(NULL), NULL);

			CreateWindowEx(0, "BUTTON",
				"Clear spotted flags - party ignores unseen enemies (adventure only)",
				WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
				12, 198, 418, 24,
				hwnd, (HMENU)DBGWIND_CTL_CLEAR_SPOTTED_BTN, GetModuleHandle(NULL), NULL);

			CreateWindowEx(0, "BUTTON",
				"Dump AI / pathfinding state to log (adventure only)",
				WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
				12, 236, 418, 24,
				hwnd, (HMENU)DBGWIND_CTL_DUMP_AI_BTN, GetModuleHandle(NULL), NULL);

			CreateWindowEx(0, "BUTTON",
				"Purge animation art - simulate low-memory purge (adventure only)",
				WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
				12, 274, 418, 24,
				hwnd, (HMENU)DBGWIND_CTL_PURGE_ANIM_BTN, GetModuleHandle(NULL), NULL);

			CreateWindowEx(0, "BUTTON",
				"Dump realm units & regents to log (realm only)",
				WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
				12, 312, 418, 24,
				hwnd, (HMENU)DBGWIND_CTL_DUMP_UNITS_BTN, GetModuleHandle(NULL), NULL);

			CreateWindowEx(0, "BUTTON",
				"Set up issue 38 battle test (realm only)",
				WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
				12, 350, 418, 24,
				hwnd, (HMENU)DBGWIND_CTL_SETUP_BATTLE_BTN, GetModuleHandle(NULL), NULL);

			CreateWindowEx(0, "BUTTON",
				"Corrupt advscn.dat - check it is refused (adventures only)",
				WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
				12, 388, 418, 24,
				hwnd, (HMENU)DBGWIND_CTL_CORRUPT_ADVSCN_BTN, GetModuleHandle(NULL), NULL);

			CreateWindowEx(0, "BUTTON",
				"Dump Battles Only enemy realms to log",
				WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
				12, 426, 418, 24,
				hwnd, (HMENU)DBGWIND_CTL_DUMP_BTL_REALMS_BTN, GetModuleHandle(NULL), NULL);

			CreateWindowEx(0, "BUTTON",
				"Fill the carry limit - add item kinds until refused (adventure)",
				WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
				12, 464, 418, 24,
				hwnd, (HMENU)DBGWIND_CTL_FILL_CARRY_BTN, GetModuleHandle(NULL), NULL);

			CreateWindowEx(0, "BUTTON",
				"Check level items - each level item on and off (adventure)",
				WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
				12, 494, 418, 24,
				hwnd, (HMENU)DBGWIND_CTL_LEVEL_ITEMS_BTN, GetModuleHandle(NULL), NULL);

			CreateWindowEx(0, "BUTTON",
				"Set up a level item drop - Ioun Fist to the priest (adventure)",
				WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
				12, 524, 418, 24,
				hwnd, (HMENU)DBGWIND_CTL_SETUP_DROP_BTN, GetModuleHandle(NULL), NULL);

			CreateWindowEx(0, "BUTTON",
				"Check the level item drop (adventure)",
				WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
				12, 554, 418, 24,
				hwnd, (HMENU)DBGWIND_CTL_CHECK_DROP_BTN, GetModuleHandle(NULL), NULL);

			CreateWindowEx(0, "BUTTON",
				"Check holding limits - no province over its level (realm)",
				WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
				12, 584, 418, 24,
				hwnd, (HMENU)DBGWIND_CTL_HOLDING_LIMITS_BTN, GetModuleHandle(NULL), NULL);

			CreateWindowEx(0, "BUTTON",
				"Check ally triggers - no realm targets its full allies (realm)",
				WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
				12, 614, 418, 24,
				hwnd, (HMENU)DBGWIND_CTL_ALLY_TRIGGERS_BTN, GetModuleHandle(NULL), NULL);
			return 0;

		case WM_COMMAND:
		{
			WORD const id = LOWORD(wParam);
			if (id == DBGWIND_CTL_GRANT_BTN)
			{
				HWND hEdit = GetDlgItem(hwnd, DBGWIND_CTL_ITEM_EDIT);
				gSelectedAction = DEBUG_TEST_ACTION_GRANT_ITEM;
				if (hEdit != NULL)
					GetWindowText(hEdit, gSelectedItemName, sizeof(gSelectedItemName));
				DestroyWindow(hwnd);
				return 0;
			}
			if (id == DBGWIND_CTL_ASSASSINATE_BTN)
			{
				gSelectedAction = DEBUG_TEST_ACTION_ASSASSINATE_REALM_UNIT;
				DestroyWindow(hwnd);
				return 0;
			}
			if (id == DBGWIND_CTL_ADVENTURE_END_BTN)
			{
				gSelectedAction = DEBUG_TEST_ACTION_SHOW_ADVENTURE_END;
				DestroyWindow(hwnd);
				return 0;
			}
			if (id == DBGWIND_CTL_SPOT_ALL_BTN)
			{
				gSelectedAction = DEBUG_TEST_ACTION_SPOT_ALL_ENEMIES;
				DestroyWindow(hwnd);
				return 0;
			}
			if (id == DBGWIND_CTL_CLEAR_SPOTTED_BTN)
			{
				gSelectedAction = DEBUG_TEST_ACTION_CLEAR_SPOTTED;
				DestroyWindow(hwnd);
				return 0;
			}
			if (id == DBGWIND_CTL_DUMP_AI_BTN)
			{
				gSelectedAction = DEBUG_TEST_ACTION_DUMP_AI_STATE;
				DestroyWindow(hwnd);
				return 0;
			}
			if (id == DBGWIND_CTL_PURGE_ANIM_BTN)
			{
				gSelectedAction = DEBUG_TEST_ACTION_PURGE_ANIM_ART;
				DestroyWindow(hwnd);
				return 0;
			}
			if (id == DBGWIND_CTL_DUMP_UNITS_BTN)
			{
				gSelectedAction = DEBUG_TEST_ACTION_DUMP_REALM_UNITS;
				DestroyWindow(hwnd);
				return 0;
			}
			if (id == DBGWIND_CTL_SETUP_BATTLE_BTN)
			{
				gSelectedAction = DEBUG_TEST_ACTION_SETUP_BATTLE_TEST;
				DestroyWindow(hwnd);
				return 0;
			}
			if (id == DBGWIND_CTL_CORRUPT_ADVSCN_BTN)
			{
				gSelectedAction = DEBUG_TEST_ACTION_CORRUPT_ADV_SCENARIO;
				DestroyWindow(hwnd);
				return 0;
			}
			if (id == DBGWIND_CTL_DUMP_BTL_REALMS_BTN)
			{
				gSelectedAction = DEBUG_TEST_ACTION_DUMP_BTL_REALMS;
				DestroyWindow(hwnd);
				return 0;
			}
			if (id == DBGWIND_CTL_FILL_CARRY_BTN)
			{
				gSelectedAction = DEBUG_TEST_ACTION_FILL_CARRY_LIMIT;
				DestroyWindow(hwnd);
				return 0;
			}
			if (id == DBGWIND_CTL_LEVEL_ITEMS_BTN)
			{
				gSelectedAction = DEBUG_TEST_ACTION_CHECK_LEVEL_ITEMS;
				DestroyWindow(hwnd);
				return 0;
			}
			if (id == DBGWIND_CTL_SETUP_DROP_BTN)
			{
				gSelectedAction = DEBUG_TEST_ACTION_SETUP_LEVEL_DROP;
				DestroyWindow(hwnd);
				return 0;
			}
			if (id == DBGWIND_CTL_HOLDING_LIMITS_BTN)
			{
				gSelectedAction = DEBUG_TEST_ACTION_CHECK_HOLDING_LIMITS;
				DestroyWindow(hwnd);
				return 0;
			}
			if (id == DBGWIND_CTL_ALLY_TRIGGERS_BTN)
			{
				gSelectedAction = DEBUG_TEST_ACTION_CHECK_ALLY_TRIGGERS;
				DestroyWindow(hwnd);
				return 0;
			}
			if (id == DBGWIND_CTL_CHECK_DROP_BTN)
			{
				gSelectedAction = DEBUG_TEST_ACTION_CHECK_LEVEL_DROP;
				DestroyWindow(hwnd);
				return 0;
			}
			break;
		}

		case WM_CLOSE:
			DestroyWindow(hwnd);
			return 0;
	}

	return DefWindowProc(hwnd, msg, wParam, lParam);
}

/* ========================================================================
	Function	- DebugEnsureWindowClass
	Description - Registers the "BirpDebugTestWindow" Win32 window class on
				  first call.  Subsequent calls return immediately using the
				  gDebugWindowClassRegistered flag to skip redundant
				  RegisterClass() calls (which would otherwise fail with
				  ERROR_CLASS_ALREADY_EXISTS).
	Parameters	- (none)
	Returns		- TRUE  : class is registered and ready for use.
				  FALSE : RegisterClass() failed; error is logged via
				          logError().
	======================================================================== */
static BOOL DebugEnsureWindowClass(void)
{
	WNDCLASS wc;

	if (gDebugWindowClassRegistered)
		return TRUE;

	memset(&wc, 0, sizeof(wc));
	wc.lpfnWndProc = DebugWindowProc;
	wc.hInstance = GetModuleHandle(NULL);
	wc.lpszClassName = "BirpDebugTestWindow";
	wc.hCursor = LoadCursor(NULL, IDC_ARROW);
	wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
	wc.style = CS_DBLCLKS;

	if (!RegisterClass(&wc))
	{
		logError("DebugShowTestWindow failed to register window class");
		return FALSE;
	}

	gDebugWindowClassRegistered = TRUE;
	return TRUE;
}

/* ========================================================================
	Function	- DebugShowWindowAndGetSelection
	Description - Creates the debug test window as a modal-style overlay
				  (parent disabled while the window is open), centres it over
				  the main game window when hwndApp is available, and runs a
				  dedicated Win32 message loop until the window is destroyed.
				  The parent window (hwndApp) is disabled for the duration to
				  prevent re-entrant input, then re-enabled and focused on
				  return. If hwndApp is unavailable, CreateWindowEx() falls
				  back to default Win32 placement.
				  Uses IsDialogMessage() inside the loop to handle keyboard
				  navigation between controls (Tab, Enter, Escape).
	Parameters	- cpItemName  : caller-supplied buffer that receives the
				                 text entered in DBGWIND_CTL_ITEM_EDIT when
				                 DEBUG_TEST_ACTION_GRANT_ITEM is chosen.
				                 The string is always null-terminated.
				                 Pass NULL to discard the item name.
				  maxItemLen  : capacity of cpItemName in bytes, including
				                the null terminator.  Ignored when
				                cpItemName is NULL.
	Returns		- The DEBUG_TEST_ACTION selected by the developer, or
				  DEBUG_TEST_ACTION_NONE if the window could not be created
				  or was dismissed without a selection.
	======================================================================== */
static DEBUG_TEST_ACTION DebugShowWindowAndGetSelection(char *cpItemName, LONG maxItemLen)
{
	HWND hwndDialog;
	MSG msg;
	DEBUG_TEST_ACTION selectedAction = DEBUG_TEST_ACTION_NONE;
	BOOL fParentEnabled = FALSE;
	LONG x = CW_USEDEFAULT;
	LONG y = CW_USEDEFAULT;
	LONG width = 460;
	LONG height = 700;
	RECT parentRect;

	if (!DebugEnsureWindowClass())
		return DEBUG_TEST_ACTION_NONE;

	gSelectedAction = DEBUG_TEST_ACTION_NONE;
	gSelectedItemName[0] = '\0';

	if (hwndApp != NULL && IsWindow(hwndApp) && GetWindowRect(hwndApp, &parentRect))
	{
		x = parentRect.left + ((parentRect.right - parentRect.left) - width) / 2;
		y = parentRect.top + ((parentRect.bottom - parentRect.top) - height) / 2;
	}

	hwndDialog = CreateWindowEx(
		WS_EX_DLGMODALFRAME,
		"BirpDebugTestWindow",
		"Birthright Preservation Patch Test Window",
		WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
		x,
		y,
		width,
		height,
		hwndApp,
		NULL,
		GetModuleHandle(NULL),
		NULL);

	if (hwndDialog == NULL)
	{
		logError("DebugShowTestWindow failed to create test window");
		return DEBUG_TEST_ACTION_NONE;
	}

	if (hwndApp != NULL && IsWindow(hwndApp) && IsWindowEnabled(hwndApp))
	{
		EnableWindow(hwndApp, FALSE);
		fParentEnabled = TRUE;
	}

	ShowWindow(hwndDialog, SW_SHOW);
	UpdateWindow(hwndDialog);

	while (IsWindow(hwndDialog) && GetMessage(&msg, NULL, 0, 0) > 0)
	{
		if (!IsDialogMessage(hwndDialog, &msg))
		{
			TranslateMessage(&msg);
			DispatchMessage(&msg);
		}
	}

	if (fParentEnabled)
	{
		EnableWindow(hwndApp, TRUE);
		SetFocus(hwndApp);
	}

	selectedAction = gSelectedAction;
	if (cpItemName != NULL && maxItemLen > 0)
	{
		strncpy(cpItemName, gSelectedItemName, maxItemLen - 1);
		cpItemName[maxItemLen - 1] = '\0';
	}

	return selectedAction;
}

#endif	/* _WINDOWS: debug test window and its helpers */

/* ========================================================================
	Function	- DebugShowTestWindow
	Description - Public entry point for the debug test facility.  On
				  Windows _DEBUG builds this displays the modal debug test
				  window via DebugShowWindowAndGetSelection() and dispatches
				  the selected action:
				    GRANT_ITEM             - calls DebugGrantAdventureItemByName()
				                            with the name captured from the edit
				                            control.
				    ASSASSINATE_REALM_UNIT - validates that the game is in realm
				                            mode (no active adventure, battle, or
				                            combat) then calls
				                            DebugTriggerRealmAssassination().
				    SHOW_ADVENTURE_END     - validates that the game is in
				                            an active adventure context
				                            (standalone adventure or realm game
				                            with an adventure party) then calls
				                            ShowQuestItemVictoryScreen().
				  On non-Windows builds, or in non-debug builds, the function
				  is a no-op stub (the non-debug stub is defined below the
				  #endif).
	Parameters	- Two LONG parameters are accepted to match the standard
				  debug-key-handler signature (key code and modifier flags).
				  Both are unused in this function.
	Returns		- (void)
	======================================================================== */
void DebugShowTestWindow(LONG, LONG)
{
#ifdef _WINDOWS
	DEBUG_TEST_ACTION selectedAction;
	char itemName[128];

	logInfo("[DEBUG] F11 pressed - opening the test window");

	itemName[0] = '\0';
	selectedAction = DebugShowWindowAndGetSelection(itemName, sizeof(itemName));

	if (selectedAction == DEBUG_TEST_ACTION_GRANT_ITEM)
	{
		DebugGrantAdventureItemByName(itemName);
	}
	else if (selectedAction == DEBUG_TEST_ACTION_ASSASSINATE_REALM_UNIT)
	{
		if (DebugHasActiveAdventureContext() || master_game_type == GAME_BATTLE || gfInCombat)
		{
			DebugShowResult("Debug Test", "Assassinate option only works in realm.");
		}
		else
		{
			DebugTriggerRealmAssassination(0, 0);
			DebugShowResult("Debug Test", "Triggered random-unit assassination test.");
		}
	}
	else if (selectedAction == DEBUG_TEST_ACTION_SHOW_ADVENTURE_END)
	{
		if (!DebugHasActiveAdventureContext())
		{
			DebugShowResult("Debug Test", "End-of-adventure event only works in adventure.");
		}
		else
		{
			ShowQuestItemVictoryScreen();
			DebugShowResult("Debug Test", "Triggered end-of-adventure event test.");
		}
	}
	else if (selectedAction == DEBUG_TEST_ACTION_SPOT_ALL_ENEMIES)
	{
		DebugSetAllEnemiesSpotted(TRUE);
	}
	else if (selectedAction == DEBUG_TEST_ACTION_CLEAR_SPOTTED)
	{
		DebugSetAllEnemiesSpotted(FALSE);
	}
	else if (selectedAction == DEBUG_TEST_ACTION_DUMP_AI_STATE)
	{
		DebugDumpAIState();
	}
	else if (selectedAction == DEBUG_TEST_ACTION_PURGE_ANIM_ART)
	{
		if (!DebugHasActiveAdventureContext())
		{
			DebugShowResult("Debug Test", "Purge animation art only works in adventures.");
		}
		else
		{
			DebugPurgeAnimationArt();
		}
	}
	else if (selectedAction == DEBUG_TEST_ACTION_DUMP_REALM_UNITS)
	{
		if (DebugHasActiveAdventureContext() || master_game_type == GAME_BATTLE || gfInCombat)
		{
			DebugShowResult("Debug Test", "Dump units & regents only works in realm.");
		}
		else
		{
			LONG unitCount = 0;
			LONG regentCount = 0;
			LONG anomalyCount = 0;
			char message[256];

			DebugDumpRealmUnitsAndRegents(&unitCount, &regentCount, &anomalyCount);
			snprintf(message, sizeof(message),
				"Dumped %ld unit(s) and %ld regent(s) to winbr.log. Zombie-regent anomalies: %ld.",
				unitCount, regentCount, anomalyCount);
			DebugShowResult("Debug Test", message);
		}
	}
	else if (selectedAction == DEBUG_TEST_ACTION_SETUP_BATTLE_TEST)
	{
		if (DebugHasActiveAdventureContext() || master_game_type == GAME_BATTLE || gfInCombat)
		{
			DebugShowResult("Debug Test", "Battle test setup only works in realm.");
		}
		else
		{
			char message[512];

			DebugSetupIssue38BattleTest(message, sizeof(message));
			DebugShowResult("Debug Test", message);
		}
	}
	else if (selectedAction == DEBUG_TEST_ACTION_CORRUPT_ADV_SCENARIO)
	{
		char message[512];

		DebugCorruptAdvScenarioFile(message, sizeof(message));
		DebugShowResult("Debug Test", message);
	}
	else if (selectedAction == DEBUG_TEST_ACTION_DUMP_BTL_REALMS)
	{
		char message[256];
		LONG scenarios = DebugDumpBtlScenarioRealms();

		snprintf(message, sizeof(message),
			"Logged the opposing army's realm for %ld Battles Only scenario(s) to winbr.log.",
			scenarios);
		DebugShowResult("Debug Test", message);
	}
	else if (selectedAction == DEBUG_TEST_ACTION_FILL_CARRY_LIMIT)
	{
		char message[512];

		DebugFillCarryLimit(message, sizeof(message));
		DebugShowResult("Debug Test", message);
	}
	else if (selectedAction == DEBUG_TEST_ACTION_CHECK_LEVEL_ITEMS)
	{
		char message[256];

		DebugCheckLevelItems(message, sizeof(message));
		DebugShowResult("Debug Test", message);
	}
	else if (selectedAction == DEBUG_TEST_ACTION_SETUP_LEVEL_DROP)
	{
		char message[256];

		DebugSetupLevelItemDrop(message, sizeof(message));
		DebugShowResult("Debug Test", message);
	}
	else if (selectedAction == DEBUG_TEST_ACTION_CHECK_LEVEL_DROP)
	{
		char message[256];

		DebugCheckLevelItemDrop(message, sizeof(message));
		DebugShowResult("Debug Test", message);
	}
	else if (selectedAction == DEBUG_TEST_ACTION_CHECK_HOLDING_LIMITS)
	{
		char message[256];

		DebugCheckHoldingLimits(message, sizeof(message));
		DebugShowResult("Debug Test", message);
	}
	else if (selectedAction == DEBUG_TEST_ACTION_CHECK_ALLY_TRIGGERS)
	{
		char message[256];

		DebugCheckAllyTriggers(message, sizeof(message));
		DebugShowResult("Debug Test", message);
	}
#else
	logWarn("DebugShowTestWindow is only available on WIN DEBUG builds");
#endif
}

#else

/* ========================================================================
	Function	- DebugShowTestWindow  (non-debug stub)
	Description - No-op stub compiled when _DEBUG is not defined.  Keeps
				  all non-debug translation units from needing conditional
				  compilation around call sites.
	Parameters	- Two LONG parameters to match the debug-key-handler
				  signature.  Both are unused.
	Returns		- (void)
	======================================================================== */
void DebugShowTestWindow(LONG, LONG)
{
}

#endif
