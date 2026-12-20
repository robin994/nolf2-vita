// ----------------------------------------------------------------------- //
//
// MODULE  : AIGoalGuard.h
//
// PURPOSE : AIGoalGuard class definition
//
// CREATED : 11/12/01
//
// (c) 2001 Monolith Productions, Inc.  All Rights Reserved
// ----------------------------------------------------------------------- //

#ifndef __AIGOAL_GUARD_H__
#define __AIGOAL_GUARD_H__

#include "AIGoalAbstractTargeted.h"


// Forward Declarations.
class AINodeGuard;
#ifdef NOLF2SRC_VITA
// Vita: VC6 forward-declared enums without a type (they are int); C++11 needs the underlying type, the same on the declaration and the definition
enum  EnumAINodeType : int;
#else
enum  EnumAINodeType;
#endif

class CAIGoalGuard : public CAIGoalAbstractTargeted
{
	typedef CAIGoalAbstractTargeted super;

	public:

		DECLARE_AI_FACTORY_CLASS_SPECIFIC(Goal, CAIGoalGuard, kGoal_Guard);

		 CAIGoalGuard( );
		~CAIGoalGuard( );

		// Save / Load

		virtual void	Save(ILTMessage_Write *pMsg);
        virtual void	Load(ILTMessage_Read *pMsg);

		// Activation.

		virtual void ActivateGoal();
		virtual void DeactivateGoal();

		// Updating.

		void UpdateGoal();
		virtual void RecalcImportance();

		// Command Handling.

		virtual LTBOOL HandleNameValuePair(const char *szName, const char *szValue);

	protected:

		// Guard Node.

		virtual void	FindGuardNode();
		void			SetGuardNode(AINode* pGuardNode);

		// State Handling.

		virtual void	HandleStateIdle();
		virtual void	HandleStateGoto();
		
		virtual void	GotoNode();

	protected:

        LTObjRef		m_hGuardNode;
		LTBOOL			m_bInRadius;
		EnumAINodeType	m_eNodeType;
		LTFLOAT			m_fMinImportance;
};

#endif
