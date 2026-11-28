/* =================================================================
    Birthright Preservation Patch
   =================================================================*/

#include "typedefs.h"
#include "advcont.h"
#include "multimap.hxx"
#include "vector.hxx"
#include "advprep.hxx"

extern DECL_VECTOR_CLASS_S(ADV_SITE, advsite, MAX_SITES);

/**
 * Returns the key for a custom adventure or NULL
 *
 * This is an extern "C" so
 * plain C translation units (e.g. TEXTURES.C) can call it
 */
extern "C" CSTRPTR GetContainerAdvKey(void)
{
	if (iAdventureSiteIndex < MAX_SITES)
		return NULL;
	return advsite[iAdventureSiteIndex].name;
}

/**
 * Verifies that a path to an adventure is valid and does not attempt to access
 * non-game files
 *
 * A valid path should not be empty and should not contain path separators,
 * drive markers, or relative pathing. This means a call to load adventure files
 * won't escape the `ADVENTUR\<name>\` directory.
 *
 * @return whether or not the path is valid
 */
extern "C" BOOL IsSafeAdvPathComponent(CSTRPTR sz)
{
	LONG i;

	if (sz == NULL || sz[0] == 0)
		return FALSE;

	for (i = 0; sz[i] != 0; i++)
	{
		if (sz[i] == '\\' || sz[i] == '/' || sz[i] == ':')
			return FALSE;
		if (sz[i] == '.' && sz[i + 1] == '.')
			return FALSE;
	}

	return TRUE;
}
