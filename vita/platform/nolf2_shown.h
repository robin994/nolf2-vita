/*
 * nolf2_shown.h: what a scene's camera sees, for the client's particles
 * (SnowFX.cpp), which fill their vertices while the scene is copied.
 */
#ifndef NOLF2_SHOWN_H
#define NOLF2_SHOWN_H

/* The four sides of the view: a point is inside if x*p[0] + y*p[1] + z*p[2] >=
 * p[3]. NULL, for all the particles, but while a scene's are filled
 * (drawvolumeeffects.cpp). Then a snowfall asked with no buffer says how many
 * vertices it may fill at most */
extern "C" const float (*g_pNolf2Sides)[4];

/* Until the last scene's snow is filled: before its particles are freed. It
 * fills what nobody has started */
extern "C" void (*g_pfnNolf2SnowWait)();
static inline void nolf2_snow_wait() { if (g_pfnNolf2SnowWait) g_pfnNolf2SnowWait(); }

/* False if a sphere is all out of the view */
static inline bool nolf2_shown(const float (*p)[4], float x, float y, float z, float fRadius)
{
	return x * p[0][0] + y * p[0][1] + z * p[0][2] - p[0][3] >= -fRadius
		&& x * p[1][0] + y * p[1][1] + z * p[1][2] - p[1][3] >= -fRadius
		&& x * p[2][0] + y * p[2][1] + z * p[2][2] - p[2][3] >= -fRadius
		&& x * p[3][0] + y * p[3][1] + z * p[3][2] - p[3][3] >= -fRadius;
}

#endif /* NOLF2_SHOWN_H */
