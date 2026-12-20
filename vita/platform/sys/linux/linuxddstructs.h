// Vita: the device-dependent structs (DDVector, DDMatrix, DDColor) that the
// engine includes under __LINUX (shared/src/sysddstructs.h).
//
// The Vita keeps the D3D renderer (render_a, on an IDirect3DDevice8 subset
// over vitaGL: docs/PORT_PLAN.md), so these are the Windows build's own D3D
// definitions, unchanged, on the D3D8 types of vita/platform/d3d8.
#include "sys/win/d3dddstructs.h"
