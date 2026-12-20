// (c) 1997-2000 Monolith Productions, Inc.  All Rights Reserved

#ifndef __AI_SOUNDS_H__
#define __AI_SOUNDS_H__

#include "CharacterAlignment.h"
#include "Character.h"
#include "AISenseRecorderAbstract.h"

class CAI;

//
// ENUM: Types of AI sounds.
//
#ifdef NOLF2SRC_VITA
// Vita: VC6 forward-declared enums without a type (they are int); C++11 needs the underlying type, the same on the declaration and the definition
enum EnumAISoundType : int
#else
enum EnumAISoundType
#endif
{
	kAIS_InvalidType = -1,

	#define AISOUND_TYPE_AS_ENUM 1
	#include "AISoundTypeEnums.h"
	#undef AISOUND_TYPE_AS_ENUM

	kAIS_Count,
};

//
// STRINGS: const strings for AI sound types.
//
static const char* s_aszAISoundTypes[] =
{
	#define AISOUND_TYPE_AS_STRING 1
	#include "AISoundTypeEnums.h"
	#undef AISOUND_TYPE_AS_STRING
};


char* GetSound(CCharacter* pCharacter, EnumAISoundType eSound);
CharacterSoundType GetCharacterSoundType(EnumAISoundType eSound);

#endif // __AI_SOUNDS_H__
