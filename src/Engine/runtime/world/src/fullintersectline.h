#ifndef __FULLINTERSECTLINE_H__
#define __FULLINTERSECTLINE_H__

class WorldTree;

bool i_BoundingBoxTest(const LTVector& Point1, const LTVector& Point2, const LTObject *pServerObj, 
    LTVector *pIntersectPt, LTPlane *pIntersectPlane);
bool i_IntersectSegment(IntersectQuery* pQuery, IntersectInfo *pInfo, WorldTree* pWorldTree);
#ifdef NOLF2SRC_VITA

// Vita: a query without INTERSECT_OBJECTS hits main world models only: with
// these set (NULL: not), it goes to them instead of to every object on its way
void i_SetMainWorldModels(LTObject* const* ppObjects, uint32 nObjects);
#endif

#endif


