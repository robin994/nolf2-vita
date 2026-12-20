// (c) 1997-2000 Monolith Productions, Inc.  All Rights Reserved

#ifndef _AITYPES_H_
#define _AITYPES_H_

#include "ltbasetypes.h"
//#include "GameBaseLite.h"

template <typename T> const char* ToString(const T& t);

// Sensitivites type

enum After
{
	eAfterStay,
	eAfterReturn,
	eAfterSearch,
};

extern After s_aeAfters[];
extern const char* s_aszAfters[];
extern uint32 s_cAfters;
#ifdef NOLF2SRC_VITA
// Vita: an explicit specialization needs template<> (VC6 took it without)
template<> inline const char* ToString<After>(const After& eAfter) { return s_aszAfters[eAfter]; }
#else
inline const char* ToString<After>(const After& eAfter) { return s_aszAfters[eAfter]; }
#endif

// Sensitivites type

enum Sensitivity
{
	eSensitivityEnemies,
	eSensitivityDisturbances,
	eSensitivityEnemiesAndDisturbances,
};

extern Sensitivity s_aeSensitivities[];
extern const char* s_aszSensitivities[];
extern uint32 s_cSensitivities;
#ifdef NOLF2SRC_VITA
// Vita: an explicit specialization needs template<> (VC6 took it without)
template<> inline const char* ToString<Sensitivity>(const Sensitivity& eSensitivity) { return s_aszSensitivities[eSensitivity]; }
#else
inline const char* ToString<Sensitivity>(const Sensitivity& eSensitivity) { return s_aszSensitivities[eSensitivity]; }
#endif

// Attack style type

enum AttackStyle
{
	eAttackStyleCharge,
	eAttackStyleCover,
	eAttackStyleNormal,
	eAttackStyleVantage,
};

extern AttackStyle s_aeAttackStyles[];
extern const char* s_aszAttackStyles[];
extern uint32 s_cAttackStyles;
#ifdef NOLF2SRC_VITA
// Vita: an explicit specialization needs template<> (VC6 took it without)
template<> inline const char* ToString<AttackStyle>(const AttackStyle& eAttackStyle) { return s_aszAttackStyles[eAttackStyle]; }
#else
inline const char* ToString<AttackStyle>(const AttackStyle& eAttackStyle) { return s_aszAttackStyles[eAttackStyle]; }
#endif

// Priority type

enum Priority
{
	ePriorityLow			= 0,
	ePriorityMediumLow		= 1,
	ePriorityMedium			= 2,
	ePriorityMediumHigh		= 3,
	ePriorityHigh			= 4,
};

extern Priority s_aePriorities[];
extern const char* s_aszPriorities[];
extern uint32 s_cPriorities;
#ifdef NOLF2SRC_VITA
// Vita: an explicit specialization needs template<> (VC6 took it without)
template<> inline const char* ToString<Priority>(const Priority& ePriority) { return s_aszPriorities[ePriority]; }
#else
inline const char* ToString<Priority>(const Priority& ePriority) { return s_aszPriorities[ePriority]; }
#endif

// Junction action type

enum JunctionAction
{
	eJunctionActionNothing				= 0,
	eJunctionActionContinue				= 1,
	eJunctionActionPeek					= 2,
	eJunctionActionSearch				= 3,
};

extern JunctionAction s_aeJunctionActions[];
extern const char* s_aszJunctionActions[];
extern uint32 s_cJunctionActions;
#ifdef NOLF2SRC_VITA
// Vita: an explicit specialization needs template<> (VC6 took it without)
template<> inline const char* ToString<JunctionAction>(const JunctionAction& eJunctionAction) { return s_aszJunctionActions[eJunctionAction]; }
#else
inline const char* ToString<JunctionAction>(const JunctionAction& eJunctionAction) { return s_aszJunctionActions[eJunctionAction]; }
#endif

// Move type

enum Move
{
	eMoveRun		= 0,
	eMoveSwim		= 1,
	eMoveWalk		= 2,
};

extern Move s_aeMoves[];
extern const char* s_aszMoves[];
extern uint32 s_cMoves;
#ifdef NOLF2SRC_VITA
// Vita: an explicit specialization needs template<> (VC6 took it without)
template<> inline const char* ToString<Move>(const Move& eMove) { return s_aszMoves[eMove]; }
#else
inline const char* ToString<Move>(const Move& eMove) { return s_aszMoves[eMove]; }
#endif

// Posture type

enum Posture
{
	ePostureCrouch	= 0,
	ePostureStand	= 1,
};

extern Posture s_aePostures[];
extern const char* s_aszPostures[];
extern uint32 s_cPostures;
#ifdef NOLF2SRC_VITA
// Vita: an explicit specialization needs template<> (VC6 took it without)
template<> inline const char* ToString<Posture>(const Posture& ePosture) { return s_aszPostures[ePosture]; }
#else
inline const char* ToString<Posture>(const Posture& ePosture) { return s_aszPostures[ePosture]; }
#endif

// Mood type

enum Mood
{
	eMoodHappy		= 0,
	eMoodAngry		= 1,
	eMoodSad		= 2,
	eMoodTense		= 3,
	eMoodAgree		= 4,
	eMoodDisagree	= 5,
};

extern Mood s_aeMoods[];
extern const char* s_aszMoods[];
extern uint32 s_cMoods;
#ifdef NOLF2SRC_VITA
// Vita: an explicit specialization needs template<> (VC6 took it without)
template<> inline const char* ToString<Mood>(const Mood& eMood) { return s_aszMoods[eMood]; }
#else
inline const char* ToString<Mood>(const Mood& eMood) { return s_aszMoods[eMood]; }
#endif

// Task type

enum Task
{
	eTaskWait		= 0,
	eTaskClipboard	= 1,
	eTaskDust		= 2,
	eTaskSweep		= 3,
	eTaskWipe		= 4,
	eTaskTicket		= 5,
};

extern Task s_aeTasks[];
extern const char* s_aszTasks[];
extern uint32 s_cTasks;
#ifdef NOLF2SRC_VITA
// Vita: an explicit specialization needs template<> (VC6 took it without)
template<> inline const char* ToString<Task>(const Task& eTask) { return s_aszTasks[eTask]; }
#else
inline const char* ToString<Task>(const Task& eTask) { return s_aszTasks[eTask]; }
#endif

// Face type

enum Face
{
	eFaceTarget		= 0,
	eFaceObject		= 1,
	eFaceDirection	= 2,
	eFacePosition	= 3,
};

extern Face s_aeFaces[];
extern const char* s_aszFaces[];
extern uint32 s_cFaces;
#ifdef NOLF2SRC_VITA
// Vita: an explicit specialization needs template<> (VC6 took it without)
template<> inline const char* ToString<Face>(const Face& eFace) { return s_aszFaces[eFace]; }
#else
inline const char* ToString<Face>(const Face& eFace) { return s_aszFaces[eFace]; }
#endif

// Simple types

inline const char* ToString(const HSTRING* ahstrStrings, const uint32 cStrings)
{
	static char szString[256];
	szString[0] = 0;
	LTBOOL bFirst = LTTRUE;

	for ( uint32 iString = 0 ; iString < cStrings ; iString++ )
	{
		if ( !!ahstrStrings[iString] )
		{
			if ( !bFirst )
			{
				strcat(szString, ",");
			}

			bFirst = LTFALSE;

			strcat(szString, g_pLTServer->GetStringData(ahstrStrings[iString]));
		}
	}

	return szString;
}

#ifdef NOLF2SRC_VITA
// Vita: the parameter is not the template's (const T&), so this is no
// specialization: a plain overload, which a call ToString(szString) picks
// over the template, as VC6 did.
inline const char* ToString(const char *szString)
#else
inline const char* ToString<const char *>(const char *szString)
#endif
{
	return szString;
}

#ifdef NOLF2SRC_VITA
// Vita: an explicit specialization needs template<> (VC6 took it without)
template<> inline const char* ToString<LTFLOAT>(const LTFLOAT& fFloat)
#else
inline const char* ToString<LTFLOAT>(const LTFLOAT& fFloat)
#endif
{
	static char szString[256];
	sprintf(szString, "%f", fFloat);
	return szString;
}

#ifdef NOLF2SRC_VITA
// Vita: an explicit specialization needs template<> (VC6 took it without)
template<> inline const char* ToString<uint32>(const uint32& nInt)
#else
inline const char* ToString<uint32>(const uint32& nInt)
#endif
{
	static char szString[256];
	sprintf(szString, "%d", nInt);
	return szString;
}

#ifdef NOLF2SRC_VITA
// Vita: LTBOOL is unsigned int, the same type as uint32 above, so this is
// a second specialization of ToString<unsigned int>, which C++ refuses.
// VC6 took both; which one its calls got is not known. The uint32 one
// ("%d") is kept. Only AI debug traces (AITRACE) format with ToString.
#else
inline const char* ToString<LTBOOL>(const LTBOOL& bBool)
{
	return bBool ? "TRUE" : "FALSE";
}
#endif

#ifdef NOLF2SRC_VITA
// Vita: an explicit specialization needs template<> (VC6 took it without)
template<> inline const char* ToString<HSTRING>(const HSTRING& hstrString)
#else
inline const char* ToString<HSTRING>(const HSTRING& hstrString)
#endif
{
	return g_pLTServer->GetStringData(hstrString);
}

#ifdef NOLF2SRC_VITA
// Vita: an explicit specialization needs template<> (VC6 took it without)
template<> inline const char* ToString<HOBJECT>(const HOBJECT& hObject)
#else
inline const char* ToString<HOBJECT>(const HOBJECT& hObject)
#endif
//inline const char* ToString(HOBJECT hObject)
{
	static char szString[256];

	if (g_pLTServer->GetObjectName(hObject, szString, sizeof(szString)) != LT_OK)
		return "";

	return szString;
}

/*
#ifdef NOLF2SRC_VITA
// Vita: an explicit specialization needs template<> (VC6 took it without)
template<> inline const char* ToString<const GameBaseLite*>(const GameBaseLite* const & pObject)
#else
inline const char* ToString<const GameBaseLite*>(const GameBaseLite* const & pObject)
#endif
{
	return pObject->GetName();
}

inline const char* ToString(const ILTBaseClass* pObject)
{
	if (!pObject)
		return "";
	if (!pObject->m_hObject)
		return ToString((const GameBaseLite*)pObject);
	else
		return ToString(pObject->m_hObject);
}
*/

#ifdef NOLF2SRC_VITA
// Vita: an explicit specialization needs template<> (VC6 took it without)
template<> inline const char* ToString<LTVector>(const LTVector& vVector)
#else
inline const char* ToString<LTVector>(const LTVector& vVector)
#endif
{
	static char szString[256];
	sprintf(szString, "%f,%f,%f", EXPANDVEC(vVector));
	return szString;
}

/*
#ifdef NOLF2SRC_VITA
// Vita: an explicit specialization needs template<> (VC6 took it without)
template<> inline const char* ToString<int>(const int& nInt)
#else
inline const char* ToString<int>(const int& nInt)
#endif
{
	static char szString[15];
	itoa(nInt, szString, 10);
	return szString;
}
*/

#endif
