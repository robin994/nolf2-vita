/* dxerr8.h for the Vita build: names for the errors d3d8.h defines. */
#ifndef NOLF2_VITA_DXERR8_H
#define NOLF2_VITA_DXERR8_H

#include "d3d8.h"

inline const char* DXGetErrorString8(HRESULT hr)
{
	switch (hr) {
	case D3D_OK:                  return "D3D_OK";
	case D3DERR_OUTOFVIDEOMEMORY: return "D3DERR_OUTOFVIDEOMEMORY";
	case D3DERR_NOTAVAILABLE:     return "D3DERR_NOTAVAILABLE";
	case D3DERR_INVALIDCALL:      return "D3DERR_INVALIDCALL";
	case D3DERR_DEVICELOST:       return "D3DERR_DEVICELOST";
	case D3DERR_DEVICENOTRESET:   return "D3DERR_DEVICENOTRESET";
	}
	return "Unknown";
}

#endif /* NOLF2_VITA_DXERR8_H */
