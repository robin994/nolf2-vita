//----------------------------------------------------------------------------
//              
//	MODULE:		IHitBoxUser.h
//              
//	PURPOSE:	IHitBoxUser declaration
//              
//	CREATED:	11.04.2002
//
//	(c) 2002 Monolith Productions, Inc.  All Rights Reserved
//
//
//	COMMENTS:	-
//              
//              
//----------------------------------------------------------------------------

#ifndef __IHITBOXUSER_H__
#define __IHITBOXUSER_H__

#include "GameBase.h"

class CAttachments;
class CAnimator;
#ifdef NOLF2SRC_VITA
// Vita: VC6 forward-declared enums without a type (they are int); C++11 needs the underlying type, the same on the declaration and the definition
enum ModelNode : int;
#else
enum ModelNode;
#endif
#ifdef NOLF2SRC_VITA
// Vita: VC6 forward-declared enums without a type (they are int); C++11 needs the underlying type, the same on the declaration and the definition
enum ModelSkeleton : int;
#else
enum ModelSkeleton;
#endif

//----------------------------------------------------------------------------
//              
//	STRUCT:	IHitBoxUser
//              
//	PURPOSE:	
//              
//----------------------------------------------------------------------------
struct IHitBoxUser
{
	public:
		virtual CAttachments* GetAttachments() = 0;
		virtual ModelSkeleton GetModelSkeleton() const = 0;
		virtual void SetModelNodeLastHit(ModelNode eModelNode ) = 0;
		virtual LTBOOL UsingHitDetection() const = 0;
		virtual HATTACHMENT GetAttachment() const = 0;
		virtual LTFLOAT ComputeDamageModifier(ModelNode eModelNode) = 0;
		virtual float GetNodeRadius( ModelSkeleton, ModelNode ) = 0;
		virtual void UpdateClientHitBox() = 0;
		virtual CAnimator*	GetAnimator() { return LTNULL; }
};

#endif // __IHITBOXUSER_H__

