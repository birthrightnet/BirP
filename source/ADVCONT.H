/* =================================================================
    Birthright Preservation Patch
   =================================================================*/

#ifndef _ADVCONT_H
#define _ADVCONT_H

#if !defined(_TYPEDEFS_H)
#include "typedefs.h"
#endif

#if defined(__cplusplus)
extern "C"
{
#endif

	CSTRPTR GetContainerAdvKey(void);
	BOOL    IsSafeAdvPathComponent(CSTRPTR sz);

#if defined(__cplusplus)
}
#endif

#endif
