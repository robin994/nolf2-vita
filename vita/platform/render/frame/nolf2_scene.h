/*
 * nolf2_scene.h: a scene for the backend (nolf2_frame.h, docs/PORT_PLAN.md).
 *
 * RenderScene is where most of a frame goes, and where it can be cut in two:
 * what is visible and how it is posed needs the game's objects, the drawing
 * does not once it knows. The frontend does the first half with the engine's
 * own functions, then copies in the packet every object found, whole, with
 * what hangs from it (a model's nodes, a system's particles, a grid's
 * heights); the backend draws from the copies with the engine's own functions
 * too, while the game moves the originals.
 *
 * The renderer's globals that both halves use are one for each, by
 * nolf2_side(). When a scene is not captured (a debug drawing, canvases, a
 * list of objects) it is synchronous, all with the game's.
 */
#ifndef NOLF2_SCENE_H
#define NOLF2_SCENE_H

#include "nolf2_frame.h"

struct SceneDesc;
class Attachment;
class LTObject;
class ModelInstance;
class SharedTexture;

extern unsigned short g_aCurFrameCode[2];
extern SceneDesc* g_apSceneDesc[2];
#define g_CurFrameCode	(g_aCurFrameCode[nolf2_side()])
#define g_pSceneDesc	(g_apSceneDesc[nolf2_side()])

/* The calling thread is finding what a scene needs, and must not draw */
extern bool g_bNolf2Capturing;
static inline bool nolf2_capturing() { return g_bNolf2Capturing && !nolf2_side(); }

/* Records the scene; false if it has to be drawn synchronously */
bool nolf2_scene_capture(SceneDesc* pDesc);
/* There is a new device: what it needs before the first capture */
void nolf2_scene_reset();

/* The object of an attachment of a captured model, if it is a model too */
LTObject* nolf2_scene_child(const Attachment* pAttachment);
/* A texture the backend found not loaded: the game's thread loads it before
 * the next scene; and one that goes away */
void nolf2_scene_want(SharedTexture* pTexture);
void nolf2_scene_forget(SharedTexture* pTexture);
/* Evaluates the nodes that a model's pieces need at a distance */
void nolf2_scene_pose(ModelInstance* pInstance, int nLODBias, float fDist, bool bHiddenToo);

#endif /* NOLF2_SCENE_H */
