#ifndef __SETUPTOUCHINGLIGHTS_H__
#define __SETUPTOUCHINGLIGHTS_H__

//This will setup all the lights that intersect with the specified bounding sphere
void d3d_SetupTouchingLights(const LTVector& vCenter, float fRadius);
#ifdef NOLF2SRC_VITA
// Vita: finds the static lights for a captured system, for d3d_SetupTouchingLights
class LTParticleSystem;
void d3d_SetCapturedLights(const LTParticleSystem* pSystem);
void d3d_CaptureTouchingLights(LTParticleSystem* pSystem, const LTVector& vCenter, float fRadius);
#endif

#endif

