// Sections of the world drawn with the same states, gathered into one draw.
//
// The projected shadows and the screen glow draw the world again a section
// at a time, though nothing changes between most sections (a shadow has one
// texture; what does not glow is plain black). Each draw costs the game's
// thread and both drawing threads; copying its indices costs far less. The
// triangles, their order and their states stay those of the separate draws.
#ifndef NOLF2_GATHER_H
#define NOLF2_GATHER_H

#include <vector>
#include <d3d8.h>

struct Nolf2Gather
{
	std::vector<WORD> aIndices;
	UINT nMin, nMax;

	Nolf2Gather() : nMin(0xFFFFFFFF), nMax(0) {}

	// nOffset: from the original indices to the vertex buffer's
	void Add(const WORD* pIndices, UINT nCount, int nOffset, UINT nStartVert, UINT nVerts)
	{
		const size_t nAt = aIndices.size();
		aIndices.resize(nAt + nCount);
		WORD* p = &aIndices[0] + nAt;
		const WORD nAdd = (WORD)nOffset;
		for (UINT i = 0; i < nCount; ++i)
			p[i] = (WORD)(pIndices[i] + nAdd);
		if (nStartVert < nMin)
			nMin = nStartVert;
		if (nStartVert + nVerts > nMax)
			nMax = nStartVert + nVerts;
	}

	bool Empty() const { return aIndices.empty(); }

	// From the current stream 0, which must be the one they were added for
	void Draw(IDirect3DDevice8* pDevice)
	{
		if (!aIndices.empty())
			pDevice->DrawGathered(nMin, nMax - nMin, &aIndices[0], (UINT)aIndices.size() / 3);
		Clear();
	}

	void Clear()
	{
		aIndices.clear();	// (keeps its memory)
		nMin = 0xFFFFFFFF;
		nMax = 0;
	}
};

#endif
