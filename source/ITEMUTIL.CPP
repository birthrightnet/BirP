/* ========================================================================
   Copyright (c) 1990,1997	Synergistic Software
   All Rights Reserved
   ========================================================================
   Filename: itemutil.cpp  - Utility fns for Item types.
   Author:   Gary Powell
   
   ========================================================================
   
   Contains the following general functions:

   
   ======================================================================== */

/* ------------------------------------------------------------------------
   Includes
   ------------------------------------------------------------------------ */
#include "itemutil.hxx"
#include "playstat.hxx"

/* ------------------------------------------------------------------------
   Notes
   ------------------------------------------------------------------------ */

/* ------------------------------------------------------------------------
   Defines and Compile Flags
   ------------------------------------------------------------------------ */
   
/* ------------------------------------------------------------------------
   Macros
   ------------------------------------------------------------------------ */
   
/* ------------------------------------------------------------------------
   Prototypes
   ------------------------------------------------------------------------ */

/* ------------------------------------------------------------------------
   Global Variables
   ------------------------------------------------------------------------ */

/* ------------------------------------------------------------------------
   Local Variables
   ------------------------------------------------------------------------ */

/* ========================================================================
   Function    - SpellTypeToItemTypeIdx
   Description - Convert a spell to an Item.
   Returns     - 
   ======================================================================== */

ITEMTYPE SpellTypeToItemTypeIdx(SPELL_INFO::TYPE t)
{
	LONG i=0;

	for (i=0;i<MAX_ITEM_TYPES;++i)
		if (ItemTypes[i].mfCategory()==IC_SPELL)
			if(ItemTypes[i].mfGetExtendedData()==(LONG)t)
				break;
	return (ITEMTYPE)i;
}


/* ========================================================================
   Function    - ItemTypeToSpellType
   Description - Convert a Itemtype to a spell
   Returns     - 
   ======================================================================== */

SPELL_INFO::TYPE ItemTypeToSpellType(ITEMTYPE iType)
{
	if (ItemTypes[iType].mfCategory() == IC_SPELL)
	    return (SPELL_INFO::TYPE) ItemTypes[iType].mfGetExtendedData();
	    
    return SPELL_INFO::NO_SPELL;

}

/* ========================================================================
   Function    - SpellLevel
   Description - Get the level of a spell given the item type.
   Returns     - The Spell level.
   ======================================================================== */

SPELL_INFO::LEVEL SpellLevel(ITEMTYPE iType)
{
	SPELL_INFO::TYPE const spType = ItemTypeToSpellType(iType);
	
	if (spType != SPELL_INFO::NO_SPELL)
		return SPELL_INFO::mfGetSpell(spType).mfGetLevel();
		
	return SPELL_INFO::LEVEL_0;
}

/* ========================================================================
   Function    - ItemTypeToRlmSpellType
   Description - Convert a Itemtype to a spell
   Returns     - 
   ======================================================================== */

REALM_SPELL_INFO::TYPE ItemTypeToRlmSpellType(ITEMTYPE iType)
{
	if (ItemTypes[iType].mfCategory() == IC_REALM_SPELL)
	    return (REALM_SPELL_INFO::TYPE) ItemTypes[iType].mfGetExtendedData();
	    
    return REALM_SPELL_INFO::NO_SPELL;

}

LONG RlmSpellLevel(ITEMTYPE iType)
{
	REALM_SPELL_INFO::TYPE const spType = ItemTypeToRlmSpellType(iType);
	
	if (spType != REALM_SPELL_INFO::NO_SPELL)
		return (LONG) REALM_SPELL_INFO::mfGetRealmSpell(spType).mfGetLevel();
		
	return 0;
}

/* ========================================================================
   Function    - RlmSpellCasterLevel
   Description - The caster's level for a realm spell, items included.
                 Wizard spells use a wizard, magician or bard class,
                 priest spells a priest class.
   Returns     - The highest such level, or 0 if no class can cast it.
   ======================================================================== */

LONG RlmSpellCasterLevel(PLAYER_STATS const *pPS, ITEMTYPE iType)
{
	REALM_SPELL_INFO::TYPE const spType = ItemTypeToRlmSpellType(iType);
	LONG best = 0;

	if (pPS == 0 || spType == REALM_SPELL_INFO::NO_SPELL)
		return 0;

	BOOL const fPriestSpell = (spType >= REALM_SPELL_INFO::BLESS_LAND);

	for (SHORT i = 0; i < MAX_PLAYER_CLASSTYPES; ++i)
	{
		PLAYER_CLASS_INFO::TYPE const ClassType = pPS->mfGetClassType(i);
		BOOL fCanCast;

		if (fPriestSpell)
			fCanCast = (ClassType == PLAYER_CLASS_INFO::PRIEST);
		else
			fCanCast = (ClassType == PLAYER_CLASS_INFO::WIZARD ||
			            ClassType == PLAYER_CLASS_INFO::MAGICIAN ||
			            ClassType == PLAYER_CLASS_INFO::BARD);

		if (fCanCast && pPS->mfGetLevel(i) > best)
			best = pPS->mfGetLevel(i);
	}

	return best;
}

/* ========================================================================
   Function    - RlmSpellLevelMet
   Description - Whether the caster's level meets the realm spell's level.
                 Investiture has no caster level.
   Returns     - TRUE if the caster may cast the spell.
   ======================================================================== */

BOOL RlmSpellLevelMet(PLAYER_STATS const *pPS, ITEMTYPE iType)
{
	if (ItemTypeToRlmSpellType(iType) == REALM_SPELL_INFO::INVESTITURE)
		return TRUE;

	return RlmSpellCasterLevel(pPS, iType) >= RlmSpellLevel(iType);
}

/* ========================================================================
   Function    - RlmSpellReachLevel
   Description - The level that sets how many provinces or units a realm
                 spell can reach, items that raise level included (#67).
                 A ruler whose character file sets no class (The Spider)
                 keeps the level from the regent table, as does a caster
                 with no class able to cast it.
   Parameters  - pPS        : the caster's character, or 0.
                 iType      : the realm spell.
                 tableLevel : the caster's level in the regent table.
   Returns     - The level to scale the spell by.
   ======================================================================== */

LONG RlmSpellReachLevel(PLAYER_STATS const *pPS, ITEMTYPE iType, LONG tableLevel)
{
	if (pPS == 0 || pPS->mfGetClassType(0) == PLAYER_CLASS_INFO::NOT_SET)
		return tableLevel;

	LONG const level = RlmSpellCasterLevel(pPS, iType);
	return (level > 0) ? level : tableLevel;
}

/* ========================================================================
   Function    - AssassinTargetLevel
   Description - The target's level for the odds of assassinating them,
                 items that raise level included (#67). A character file
                 with no class set keeps the level from the regent table.
   Parameters  - pPS        : the target's character, or 0.
                 tableLevel : the target's best level in the regent table.
   Returns     - The level the odds are worked out from.
   ======================================================================== */

LONG AssassinTargetLevel(PLAYER_STATS const *pPS, LONG tableLevel)
{
	if (pPS == 0 || pPS->mfGetClassType(0) == PLAYER_CLASS_INFO::NOT_SET)
		return tableLevel;

	return pPS->mfGetBestLevel();
}
