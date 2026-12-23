/*
 * nolf2_front.h: the frontend's side of the engine's renderer (nolf2_frame.h):
 * the function table of the engine and ILTDrawPrim, recorded.
 */
#ifndef NOLF2_FRONT_H
#define NOLF2_FRONT_H

struct RenderStruct;

/* Puts the frontend before the functions the renderer has just filled in */
void nolf2_front_setup(RenderStruct* pStruct);

#endif /* NOLF2_FRONT_H */
