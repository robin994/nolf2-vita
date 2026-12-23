/*
 * d3d8_shader.h: the Cg shaders that do what Direct3D 8's fixed pipeline
 * does for one shader key (d3d8_key.cpp): d3d8_shader.cpp writes their text
 * and the values of their constants, d3d8_gl.cpp compiles and draws.
 */
#ifndef NOLF2_D3D8_SHADER_H
#define NOLF2_D3D8_SHADER_H

#include "d3d8_backend.h"

struct Nolf2Attr {
	const char* pName;
	UINT nOffset, nSize;
	bool bColor;        /* four normalized bytes; else nSize floats */
};

struct Nolf2Shader {
	DWORD nFVF;
	bool bRHW, bLit, bView, bNormal, bNormalize, bFogTable, bFogVertex, bBlend;
	UINT nMatrices;     /* 1, or the matrices a vertex blends */
	UINT aLights[4];    /* number by D3DLIGHTTYPE: point 1, spot 2, directional 3 */
	struct { bool bSampled, bCube; UINT nCoord, nGen, nCount, nIn; bool bProjected;
		bool bCoord, bWhole; /* its coordinates are used; all four of them */
		UINT nBump; /* a bump map's first fragment constant, or 0 */ } aStages[NOLF2_D3D_STAGES];
	Nolf2Attr aAttrs[16];
	UINT nAttrs, nVC, nFC; /* vertex attributes, vertex and fragment constants */
	std::string sVertex, sFragment;
	std::string sProblem; /* what the key asks that this file does not do */
};

enum { NOLF2_MAX_VC = 128, NOLF2_FC = 3, NOLF2_MAX_FC = 11 };

/* What a draw's constants depend on beyond the device: the target's size */
void nolf2_shader_make(const IDirect3DDevice8* pDevice, Nolf2Shader& Shader);
void nolf2_shader_vertex_constants(const IDirect3DDevice8* pDevice, const Nolf2Shader& Shader, float (*pOut)[4]);
void nolf2_shader_fragment_constants(const IDirect3DDevice8* pDevice, const Nolf2Shader& Shader, float (*pOut)[4]);

#endif /* NOLF2_D3D8_SHADER_H */
