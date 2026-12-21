// DirectInput 8 (dinput.h) for the engine's input manager
// (sys/win/input.cpp): DirectInput8Create, the system keyboard and the
// system mouse, with Win32 DirectInput's behaviour as documented:
//
// - The devices list their objects (EnumObjects, GetObjectInfo) with
//   DirectInput's types and instances: the keyboard one push button per key,
//   its instance the key's scan code (DIK_*); the mouse its X, Y and wheel
//   axes, relative, and four buttons.
// - SetDataFormat matches each object of the application's format to a
//   device object (by type, GUID and instance, the first one not taken), as
//   the engine's own format (one DWORD per bound object) needs.
// - GetDeviceState writes the state in that format: a button 0x80 or 0 in a
//   byte, an axis a LONG (the mouse's: the motion since the last call).
//   GetDeviceData returns the buffered changes (DIPROP_BUFFERSIZE), each
//   with its object's offset in the format, a time stamp and a sequence
//   number; a full buffer drops the newest change and the next read says
//   DI_BUFFEROVERFLOW.
// - No joysticks: the controller is the modern build's ##gamepad device
//   (src/modern/xinput/gamepad_device.h, on the Vita's controls), which the
//   engine makes itself. No force feedback.
//
// The Vita has no keyboard or mouse of its own: what types or points (the
// on-screen keyboard, the touch screen, a keyboard later) calls
// nolf2_dinput_key and nolf2_dinput_mouse_* (vita_dinput.h), as the
// hardware feeds DirectInput on Windows.

#include <windows.h>
#include <dinput.h>

#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include <new>
#include <vector>

#include "vita_dinput.h"
#include "win32_internal.h"

// --- GUIDs (DirectInput's documented values) ------------------------------

extern "C++" {
const IID IID_IUnknown = { 0x00000000, 0x0000, 0x0000, { 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
const IID IID_IDirectInput8A = { 0xBF798030, 0x483A, 0x4DA2, { 0xAA, 0x99, 0x5D, 0x64, 0xED, 0x36, 0x97, 0x00 } };
const IID IID_IDirectInputDevice8A = { 0x54D41080, 0xDC15, 0x4833, { 0xA4, 0x1B, 0x74, 0x8F, 0x73, 0xA3, 0x81, 0x79 } };

#define NOLF2_DI_GUID(name, d1) \
	const GUID name = { d1, 0xC9F3, 0x11CF, { 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00 } }
NOLF2_DI_GUID(GUID_XAxis, 0xA36D02E0);
NOLF2_DI_GUID(GUID_YAxis, 0xA36D02E1);
NOLF2_DI_GUID(GUID_ZAxis, 0xA36D02E2);
NOLF2_DI_GUID(GUID_RzAxis, 0xA36D02E3);
NOLF2_DI_GUID(GUID_Slider, 0xA36D02E4);
NOLF2_DI_GUID(GUID_Button, 0xA36D02F0);
NOLF2_DI_GUID(GUID_POV, 0xA36D02F2);
NOLF2_DI_GUID(GUID_Unknown, 0xA36D02F3);
NOLF2_DI_GUID(GUID_RxAxis, 0xA36D02F4);
NOLF2_DI_GUID(GUID_RyAxis, 0xA36D02F5);
const GUID GUID_Key = { 0x55728220, 0xD33C, 0x11CF, { 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00 } };
const GUID GUID_SysMouse = { 0x6F1D2B60, 0xD5A0, 0x11CF, { 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00 } };
const GUID GUID_SysKeyboard = { 0x6F1D2B61, 0xD5A0, 0x11CF, { 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00 } };
const GUID GUID_Joystick = { 0x6F1D2B70, 0xD5A0, 0x11CF, { 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00 } };
}

// --- The predefined data formats --------------------------------------------

namespace
{
const DWORD kAnyAxis = DIDFT_AXIS | DIDFT_ANYINSTANCE;
const DWORD kAnyButton = DIDFT_BUTTON | DIDFT_ANYINSTANCE;
const DWORD kAnyPov = DIDFT_POV | DIDFT_ANYINSTANCE;

DIOBJECTDATAFORMAT g_MouseObjects[] = {
	{ &GUID_XAxis, DIMOFS_X, kAnyAxis, 0 },
	{ &GUID_YAxis, DIMOFS_Y, kAnyAxis, 0 },
	{ &GUID_ZAxis, DIMOFS_Z, kAnyAxis | DIDFT_OPTIONAL, 0 },
	{ NULL, DIMOFS_BUTTON0, kAnyButton, 0 },
	{ NULL, DIMOFS_BUTTON1, kAnyButton, 0 },
	{ NULL, DIMOFS_BUTTON2, kAnyButton | DIDFT_OPTIONAL, 0 },
	{ NULL, DIMOFS_BUTTON3, kAnyButton | DIDFT_OPTIONAL, 0 },
};

DIOBJECTDATAFORMAT g_KeyboardObjects[256];

// The joystick formats: six axes, two sliders, four POVs, the buttons
DIOBJECTDATAFORMAT g_JoystickObjects[12 + 128];

struct FormatInit
{
	FormatInit()
	{
		for (int i = 0; i < 256; ++i)
		{
			g_KeyboardObjects[i].pguid = &GUID_Key;
			g_KeyboardObjects[i].dwOfs = (DWORD)i;
			g_KeyboardObjects[i].dwType = DIDFT_BUTTON | DIDFT_MAKEINSTANCE(i) | DIDFT_OPTIONAL;
			g_KeyboardObjects[i].dwFlags = 0;
		}
		static const GUID* const s_Axes[] = { &GUID_XAxis, &GUID_YAxis, &GUID_ZAxis,
			&GUID_RxAxis, &GUID_RyAxis, &GUID_RzAxis, &GUID_Slider, &GUID_Slider };
		int n = 0;
		for (int i = 0; i < 8; ++i, ++n)
		{
			g_JoystickObjects[n].pguid = s_Axes[i];
			g_JoystickObjects[n].dwOfs = (DWORD)(i * 4);
			g_JoystickObjects[n].dwType = kAnyAxis | DIDFT_OPTIONAL;
			g_JoystickObjects[n].dwFlags = DIDOI_ASPECTPOSITION;
		}
		for (int i = 0; i < 4; ++i, ++n)
		{
			g_JoystickObjects[n].pguid = &GUID_POV;
			g_JoystickObjects[n].dwOfs = (DWORD)DIJOFS_POV(i);
			g_JoystickObjects[n].dwType = kAnyPov | DIDFT_OPTIONAL;
			g_JoystickObjects[n].dwFlags = 0;
		}
		for (int i = 0; i < 128; ++i, ++n)
		{
			g_JoystickObjects[n].pguid = NULL;
			g_JoystickObjects[n].dwOfs = (DWORD)DIJOFS_BUTTON(i);
			g_JoystickObjects[n].dwType = kAnyButton | DIDFT_OPTIONAL;
			g_JoystickObjects[n].dwFlags = 0;
		}
	}
} g_FormatInit;
} // namespace

extern "C++" {
const DIDATAFORMAT c_dfDIMouse = { sizeof(DIDATAFORMAT), sizeof(DIOBJECTDATAFORMAT), DIDF_RELAXIS,
	sizeof(DIMOUSESTATE), sizeof(g_MouseObjects) / sizeof(g_MouseObjects[0]), g_MouseObjects };
const DIDATAFORMAT c_dfDIKeyboard = { sizeof(DIDATAFORMAT), sizeof(DIOBJECTDATAFORMAT), DIDF_RELAXIS,
	256, 256, g_KeyboardObjects };
const DIDATAFORMAT c_dfDIJoystick = { sizeof(DIDATAFORMAT), sizeof(DIOBJECTDATAFORMAT), DIDF_ABSAXIS,
	sizeof(DIJOYSTATE), 12 + 32, g_JoystickObjects };
const DIDATAFORMAT c_dfDIJoystick2 = { sizeof(DIDATAFORMAT), sizeof(DIOBJECTDATAFORMAT), DIDF_ABSAXIS,
	sizeof(DIJOYSTATE2), 12 + 128, g_JoystickObjects };
}

namespace
{
// --- The devices' objects ---------------------------------------------------

struct Object
{
	const GUID* guid;
	DWORD type;        // DIDFT_* | DIDFT_MAKEINSTANCE(instance)
	DWORD defaultOfs;  // its offset in c_dfDIKeyboard / c_dfDIMouse
	char name[32];
};

// The keyboard's keys and their names (Windows' names for the US layout)
const struct { BYTE dik; const char* name; } kKeyNames[] = {
	{ 0x01, "Esc" }, { 0x02, "1" }, { 0x03, "2" }, { 0x04, "3" }, { 0x05, "4" }, { 0x06, "5" },
	{ 0x07, "6" }, { 0x08, "7" }, { 0x09, "8" }, { 0x0A, "9" }, { 0x0B, "0" }, { 0x0C, "-" },
	{ 0x0D, "=" }, { 0x0E, "Backspace" }, { 0x0F, "Tab" }, { 0x10, "Q" }, { 0x11, "W" },
	{ 0x12, "E" }, { 0x13, "R" }, { 0x14, "T" }, { 0x15, "Y" }, { 0x16, "U" }, { 0x17, "I" },
	{ 0x18, "O" }, { 0x19, "P" }, { 0x1A, "[" }, { 0x1B, "]" }, { 0x1C, "Enter" },
	{ 0x1D, "Ctrl" }, { 0x1E, "A" }, { 0x1F, "S" }, { 0x20, "D" }, { 0x21, "F" }, { 0x22, "G" },
	{ 0x23, "H" }, { 0x24, "J" }, { 0x25, "K" }, { 0x26, "L" }, { 0x27, ";" }, { 0x28, "'" },
	{ 0x29, "`" }, { 0x2A, "Shift" }, { 0x2B, "\\" }, { 0x2C, "Z" }, { 0x2D, "X" }, { 0x2E, "C" },
	{ 0x2F, "V" }, { 0x30, "B" }, { 0x31, "N" }, { 0x32, "M" }, { 0x33, "," }, { 0x34, "." },
	{ 0x35, "/" }, { 0x36, "Right Shift" }, { 0x37, "Num *" }, { 0x38, "Alt" }, { 0x39, "Space" },
	{ 0x3A, "Caps Lock" }, { 0x3B, "F1" }, { 0x3C, "F2" }, { 0x3D, "F3" }, { 0x3E, "F4" },
	{ 0x3F, "F5" }, { 0x40, "F6" }, { 0x41, "F7" }, { 0x42, "F8" }, { 0x43, "F9" },
	{ 0x44, "F10" }, { 0x45, "Pause" }, { 0x46, "Scroll Lock" }, { 0x47, "Num 7" },
	{ 0x48, "Num 8" }, { 0x49, "Num 9" }, { 0x4A, "Num -" }, { 0x4B, "Num 4" }, { 0x4C, "Num 5" },
	{ 0x4D, "Num 6" }, { 0x4E, "Num +" }, { 0x4F, "Num 1" }, { 0x50, "Num 2" }, { 0x51, "Num 3" },
	{ 0x52, "Num 0" }, { 0x53, "Num Del" }, { 0x57, "F11" }, { 0x58, "F12" },
	{ 0x9C, "Num Enter" }, { 0x9D, "Right Ctrl" }, { 0xB5, "Num /" }, { 0xB7, "Prnt Scrn" },
	{ 0xB8, "Right Alt" }, { 0xC5, "Num Lock" }, { 0xC7, "Home" }, { 0xC8, "Up" },
	{ 0xC9, "Page Up" }, { 0xCB, "Left" }, { 0xCD, "Right" }, { 0xCF, "End" }, { 0xD0, "Down" },
	{ 0xD1, "Page Down" }, { 0xD2, "Insert" }, { 0xD3, "Delete" }, { 0xDB, "Left Windows" },
	{ 0xDC, "Right Windows" }, { 0xDD, "Application" },
};

enum Kind { kKeyboard, kMouse };

std::vector<Object> MakeObjects(Kind kind)
{
	std::vector<Object> objs;
	Object o;
	if (kind == kKeyboard)
	{
		for (const auto& k : kKeyNames)
		{
			o.guid = &GUID_Key;
			o.type = DIDFT_PSHBUTTON | DIDFT_MAKEINSTANCE(k.dik);
			o.defaultOfs = k.dik;
			snprintf(o.name, sizeof(o.name), "%s", k.name);
			objs.push_back(o);
		}
		return objs;
	}
	static const char* const s_Axes[] = { "X-axis", "Y-axis", "Wheel" };
	static const GUID* const s_AxisGuids[] = { &GUID_XAxis, &GUID_YAxis, &GUID_ZAxis };
	for (int i = 0; i < 3; ++i)
	{
		o.guid = s_AxisGuids[i];
		o.type = DIDFT_RELAXIS | DIDFT_MAKEINSTANCE(i);
		o.defaultOfs = (DWORD)(i * 4);
		snprintf(o.name, sizeof(o.name), "%s", s_Axes[i]);
		objs.push_back(o);
	}
	for (int i = 0; i < 4; ++i)
	{
		o.guid = &GUID_Button;
		o.type = DIDFT_PSHBUTTON | DIDFT_MAKEINSTANCE(3 + i);
		o.defaultOfs = (DWORD)(DIMOFS_BUTTON0 + i);
		snprintf(o.name, sizeof(o.name), "Button %d", i);
		objs.push_back(o);
	}
	return objs;
}

// --- What the Vita's input layer reports ------------------------------------

pthread_mutex_t g_Lock = PTHREAD_MUTEX_INITIALIZER;
BYTE g_KeyState[256];
BYTE g_MouseButtons[4];
DWORD g_Sequence;

class Device;
std::vector<Device*> g_Devices;

bool TypeMatches(DWORD filter, DWORD type)
{
	// DIDFT_ALL, or any of the filter's type bits; and its instance, if it
	// names one
	if (DIDFT_GETTYPE(filter) && !(DIDFT_GETTYPE(filter) & DIDFT_GETTYPE(type)))
		return false;
	DWORD inst = filter & DIDFT_INSTANCEMASK;
	if (inst != DIDFT_ANYINSTANCE && inst != 0 && inst != (type & DIDFT_INSTANCEMASK))
		return false;
	return true;
}

class Device : public IDirectInputDevice8A
{
public:
	explicit Device(Kind kind)
		: m_nRef(1), m_Kind(kind), m_Objects(MakeObjects(kind)), m_bAcquired(false),
		  m_bFormat(false), m_dwDataSize(0), m_bRelative(true), m_dwBufSize(0), m_bOverflow(false)
	{
		m_FormatOfs.assign(m_Objects.size(), -1);
		m_Motion[0] = m_Motion[1] = m_Motion[2] = 0;
		pthread_mutex_lock(&g_Lock);
		g_Devices.push_back(this);
		pthread_mutex_unlock(&g_Lock);
	}

	~Device()
	{
		pthread_mutex_lock(&g_Lock);
		for (size_t i = 0; i < g_Devices.size(); ++i)
		{
			if (g_Devices[i] == this)
			{
				g_Devices.erase(g_Devices.begin() + i);
				break;
			}
		}
		pthread_mutex_unlock(&g_Lock);
	}

	// Under g_Lock: a change of one of the objects of devices of this kind
	// (a key's instance and a mouse button's can be the same number)
	void Change(Kind kind, DWORD type, DWORD data)
	{
		if (kind != m_Kind)
			return;
		for (size_t i = 0; i < m_Objects.size(); ++i)
		{
			if (m_Objects[i].type != type)
				continue;
			if (m_Kind == kMouse && i < 3)
				m_Motion[i] += (LONG)data;
			if (!m_bAcquired || m_FormatOfs[i] < 0 || m_dwBufSize == 0)
				return;
			if (m_Buf.size() >= m_dwBufSize)
			{
				m_bOverflow = true;
				return;
			}
			DIDEVICEOBJECTDATA d;
			d.dwOfs = (DWORD)m_FormatOfs[i];
			d.dwData = data;
			d.dwTimeStamp = GetTickCount();
			d.dwSequence = ++g_Sequence;
			d.uAppData = 0;
			m_Buf.push_back(d);
			return;
		}
	}

	// IUnknown
	STDMETHODIMP QueryInterface(REFIID riid, void** ppv)
	{
		if (IsEqualGUID(riid, IID_IUnknown) || IsEqualGUID(riid, IID_IDirectInputDevice8A))
		{
			*ppv = (IDirectInputDevice8A*)this;
			AddRef();
			return S_OK;
		}
		*ppv = NULL;
		return E_NOINTERFACE;
	}
	STDMETHODIMP_(ULONG) AddRef() { return __sync_add_and_fetch(&m_nRef, 1); }
	STDMETHODIMP_(ULONG) Release()
	{
		ULONG n = __sync_sub_and_fetch(&m_nRef, 1);
		if (n == 0)
			delete this;
		return n;
	}

	// IDirectInputDevice8A
	STDMETHODIMP GetCapabilities(LPDIDEVCAPS caps)
	{
		if (!caps || caps->dwSize < sizeof(DIDEVCAPS))
			return DIERR_INVALIDPARAM;
		DWORD size = caps->dwSize;
		memset(caps, 0, size);
		caps->dwSize = size;
		caps->dwFlags = DIDC_ATTACHED;
		caps->dwDevType = DevType();
		caps->dwAxes = m_Kind == kMouse ? 3 : 0;
		caps->dwButtons = m_Kind == kMouse ? 4 : (DWORD)m_Objects.size();
		return DI_OK;
	}

	STDMETHODIMP EnumObjects(LPDIENUMDEVICEOBJECTSCALLBACKA cb, LPVOID ref, DWORD flags)
	{
		if (!cb)
			return DIERR_INVALIDPARAM;
		for (size_t i = 0; i < m_Objects.size(); ++i)
		{
			if (!TypeMatches(flags, m_Objects[i].type))
				continue;
			DIDEVICEOBJECTINSTANCEA inst;
			Describe(i, &inst);
			if (cb(&inst, ref) == DIENUM_STOP)
				break;
		}
		return DI_OK;
	}

	STDMETHODIMP GetProperty(REFGUID prop, LPDIPROPHEADER h)
	{
		if (!h)
			return DIERR_INVALIDPARAM;
		if (&prop == &DIPROP_BUFFERSIZE)
		{
			((LPDIPROPDWORD)h)->dwData = m_dwBufSize;
			return DI_OK;
		}
		if (&prop == &DIPROP_AXISMODE)
		{
			((LPDIPROPDWORD)h)->dwData = m_bRelative ? DIPROPAXISMODE_REL : DIPROPAXISMODE_ABS;
			return DI_OK;
		}
		int i = Find(h->dwObj, h->dwHow);
		if (h->dwHow != DIPH_DEVICE && i < 0)
			return DIERR_OBJECTNOTFOUND;
		if (&prop == &DIPROP_RANGE)
		{
			// Relative axes have no range
			if (i < 0 || !(m_Objects[i].type & DIDFT_AXIS))
				return DIERR_UNSUPPORTED;
			((LPDIPROPRANGE)h)->lMin = DIPROPRANGE_NOMIN;
			((LPDIPROPRANGE)h)->lMax = DIPROPRANGE_NOMAX;
			return DI_OK;
		}
		if (&prop == &DIPROP_GRANULARITY)
		{
			if (i < 0 || !(m_Objects[i].type & DIDFT_AXIS))
				return DIERR_UNSUPPORTED;
			// The wheel moves in notches of 120 (WHEEL_DELTA)
			((LPDIPROPDWORD)h)->dwData = (m_Objects[i].guid == &GUID_ZAxis) ? 120 : 1;
			return DI_OK;
		}
		return DIERR_UNSUPPORTED;
	}

	STDMETHODIMP SetProperty(REFGUID prop, LPCDIPROPHEADER h)
	{
		if (!h)
			return DIERR_INVALIDPARAM;
		if (&prop == &DIPROP_BUFFERSIZE)
		{
			if (m_bAcquired)
				return DIERR_ACQUIRED;
			pthread_mutex_lock(&g_Lock);
			m_dwBufSize = ((LPCDIPROPDWORD)h)->dwData;
			m_Buf.clear();
			m_bOverflow = false;
			pthread_mutex_unlock(&g_Lock);
			return DI_OK;
		}
		if (&prop == &DIPROP_AXISMODE)
		{
			if (m_bAcquired)
				return DIERR_ACQUIRED;
			m_bRelative = ((LPCDIPROPDWORD)h)->dwData == DIPROPAXISMODE_REL;
			return DI_OK;
		}
		if (&prop == &DIPROP_RANGE || &prop == &DIPROP_DEADZONE || &prop == &DIPROP_SATURATION)
			return DI_PROPNOEFFECT;
		return DIERR_UNSUPPORTED;
	}

	STDMETHODIMP Acquire()
	{
		if (!m_bFormat)
			return DIERR_INVALIDPARAM;
		pthread_mutex_lock(&g_Lock);
		bool was = m_bAcquired;
		m_bAcquired = true;
		m_Motion[0] = m_Motion[1] = m_Motion[2] = 0;
		pthread_mutex_unlock(&g_Lock);
		return was ? S_FALSE : DI_OK;
	}

	STDMETHODIMP Unacquire()
	{
		pthread_mutex_lock(&g_Lock);
		bool was = m_bAcquired;
		m_bAcquired = false;
		pthread_mutex_unlock(&g_Lock);
		return was ? DI_OK : DI_NOEFFECT;
	}

	STDMETHODIMP GetDeviceState(DWORD cb, LPVOID data)
	{
		if (!m_bAcquired)
			return DIERR_NOTACQUIRED;
		if (!data || cb != m_dwDataSize)
			return DIERR_INVALIDPARAM;
		memset(data, 0, cb);
		pthread_mutex_lock(&g_Lock);
		for (size_t i = 0; i < m_Objects.size(); ++i)
		{
			int ofs = m_FormatOfs[i];
			if (ofs < 0)
				continue;
			if (m_Objects[i].type & DIDFT_AXIS)
			{
				if ((DWORD)ofs + 4 <= cb)
				{
					LONG v = m_Motion[i];
					memcpy((BYTE*)data + ofs, &v, 4);
				}
			}
			else if ((DWORD)ofs < cb)
			{
				((BYTE*)data)[ofs] = ButtonState(i);
			}
		}
		// A relative axis reports the motion since the last read
		if (m_bRelative)
			m_Motion[0] = m_Motion[1] = m_Motion[2] = 0;
		pthread_mutex_unlock(&g_Lock);
		return DI_OK;
	}

	STDMETHODIMP GetDeviceData(DWORD cbObj, LPDIDEVICEOBJECTDATA out, LPDWORD inout, DWORD flags)
	{
		if (!inout || (out && cbObj < sizeof(DIDEVICEOBJECTDATA) - sizeof(UINT_PTR)))
			return DIERR_INVALIDPARAM;
		if (!m_bAcquired)
			return DIERR_NOTACQUIRED;
		if (m_dwBufSize == 0)
			return DIERR_NOTBUFFERED;
		pthread_mutex_lock(&g_Lock);
		DWORD n = *inout < m_Buf.size() ? *inout : (DWORD)m_Buf.size();
		if (out)
		{
			for (DWORD i = 0; i < n; ++i)
				memcpy((BYTE*)out + i * cbObj, &m_Buf[i],
					cbObj < sizeof(DIDEVICEOBJECTDATA) ? cbObj : sizeof(DIDEVICEOBJECTDATA));
		}
		if (!(flags & DIGDD_PEEK))
			m_Buf.erase(m_Buf.begin(), m_Buf.begin() + n);
		*inout = n;
		bool overflow = m_bOverflow;
		if (!(flags & DIGDD_PEEK))
			m_bOverflow = false;
		pthread_mutex_unlock(&g_Lock);
		return overflow ? DI_BUFFEROVERFLOW : DI_OK;
	}

	STDMETHODIMP SetDataFormat(LPCDIDATAFORMAT fmt)
	{
		if (!fmt || fmt->dwObjSize != sizeof(DIOBJECTDATAFORMAT))
			return DIERR_INVALIDPARAM;
		if (m_bAcquired)
			return DIERR_ACQUIRED;
		std::vector<int> ofs(m_Objects.size(), -1);
		for (DWORD j = 0; j < fmt->dwNumObjs; ++j)
		{
			const DIOBJECTDATAFORMAT& f = fmt->rgodf[j];
			int found = -1;
			for (size_t i = 0; i < m_Objects.size(); ++i)
			{
				if (ofs[i] >= 0)
					continue;
				if (f.pguid && !IsEqualGUID(*f.pguid, *m_Objects[i].guid))
					continue;
				if (!TypeMatches(f.dwType & ~DIDFT_OPTIONAL, m_Objects[i].type))
					continue;
				found = (int)i;
				break;
			}
			if (found < 0)
			{
				if (f.dwType & DIDFT_OPTIONAL)
					continue;
				return DIERR_INVALIDPARAM;
			}
			ofs[found] = (int)f.dwOfs;
		}
		pthread_mutex_lock(&g_Lock);
		m_FormatOfs = ofs;
		m_dwDataSize = fmt->dwDataSize;
		m_bRelative = !(fmt->dwFlags & DIDF_ABSAXIS);
		m_bFormat = true;
		m_Buf.clear();
		pthread_mutex_unlock(&g_Lock);
		return DI_OK;
	}

	STDMETHODIMP SetEventNotification(HANDLE) { return DIERR_UNSUPPORTED; }

	STDMETHODIMP SetCooperativeLevel(HWND, DWORD flags)
	{
		if (!(flags & (DISCL_EXCLUSIVE | DISCL_NONEXCLUSIVE)) || !(flags & (DISCL_FOREGROUND | DISCL_BACKGROUND)))
			return DIERR_INVALIDPARAM;
		return DI_OK;
	}

	STDMETHODIMP GetObjectInfo(LPDIDEVICEOBJECTINSTANCEA out, DWORD obj, DWORD how)
	{
		if (!out)
			return DIERR_INVALIDPARAM;
		int i = Find(obj, how);
		if (i < 0)
			return DIERR_OBJECTNOTFOUND;
		Describe((size_t)i, out);
		return DI_OK;
	}

	STDMETHODIMP GetDeviceInfo(LPDIDEVICEINSTANCEA out)
	{
		if (!out || out->dwSize < sizeof(DIDEVICEINSTANCEA))
			return DIERR_INVALIDPARAM;
		Instance(m_Kind, out);
		return DI_OK;
	}

	STDMETHODIMP RunControlPanel(HWND, DWORD) { return DIERR_UNSUPPORTED; }
	STDMETHODIMP Initialize(HINSTANCE, DWORD, REFGUID) { return DIERR_ALREADYINITIALIZED; }
	STDMETHODIMP CreateEffect(REFGUID, LPCDIEFFECT, LPDIRECTINPUTEFFECT* pp, LPUNKNOWN)
	{
		if (pp)
			*pp = NULL;
		return DIERR_UNSUPPORTED;
	}
	STDMETHODIMP EnumEffects(LPDIENUMEFFECTSCALLBACKA, LPVOID, DWORD) { return DI_OK; }
	STDMETHODIMP GetEffectInfo(LPDIEFFECTINFOA, REFGUID) { return DIERR_UNSUPPORTED; }
	STDMETHODIMP GetForceFeedbackState(LPDWORD) { return DIERR_UNSUPPORTED; }
	STDMETHODIMP SendForceFeedbackCommand(DWORD) { return DIERR_UNSUPPORTED; }
	STDMETHODIMP EnumCreatedEffectObjects(LPDIENUMCREATEDEFFECTOBJECTSCALLBACK, LPVOID, DWORD) { return DI_OK; }
	STDMETHODIMP Escape(LPDIEFFESCAPE) { return DIERR_UNSUPPORTED; }
	// Not a polled device
	STDMETHODIMP Poll() { return m_bAcquired ? DI_NOEFFECT : DIERR_NOTACQUIRED; }
	STDMETHODIMP SendDeviceData(DWORD, LPCDIDEVICEOBJECTDATA, LPDWORD, DWORD) { return DIERR_UNSUPPORTED; }
	STDMETHODIMP EnumEffectsInFile(LPCSTR, LPDIENUMEFFECTSINFILECALLBACK, LPVOID, DWORD) { return DIERR_UNSUPPORTED; }
	STDMETHODIMP WriteEffectToFile(LPCSTR, DWORD, LPDIFILEEFFECT, DWORD) { return DIERR_UNSUPPORTED; }
	STDMETHODIMP BuildActionMap(LPDIACTIONFORMATA, LPCSTR, DWORD) { return DIERR_UNSUPPORTED; }
	STDMETHODIMP SetActionMap(LPDIACTIONFORMATA, LPCSTR, DWORD) { return DIERR_UNSUPPORTED; }
	STDMETHODIMP GetImageInfo(LPDIDEVICEIMAGEINFOHEADERA) { return DIERR_UNSUPPORTED; }

	static void Instance(Kind kind, LPDIDEVICEINSTANCEA out)
	{
		DWORD size = out->dwSize;
		memset(out, 0, size);
		out->dwSize = size;
		out->guidInstance = out->guidProduct = kind == kKeyboard ? GUID_SysKeyboard : GUID_SysMouse;
		out->dwDevType = DevType(kind);
		snprintf(out->tszInstanceName, sizeof(out->tszInstanceName), "%s", kind == kKeyboard ? "Keyboard" : "Mouse");
		snprintf(out->tszProductName, sizeof(out->tszProductName), "%s", kind == kKeyboard ? "Keyboard" : "Mouse");
	}

private:
	static DWORD DevType(Kind kind)
	{
		return kind == kKeyboard ? (DI8DEVTYPE_KEYBOARD | (DI8DEVTYPEKEYBOARD_PCENH << 8))
		                         : (DI8DEVTYPE_MOUSE | (DI8DEVTYPEMOUSE_TRADITIONAL << 8));
	}
	DWORD DevType() const { return DevType(m_Kind); }

	BYTE ButtonState(size_t i) const
	{
		if (m_Kind == kKeyboard)
			return g_KeyState[DIDFT_GETINSTANCE(m_Objects[i].type) & 0xFF];
		return g_MouseButtons[(i - 3) & 3];
	}

	DWORD CurrentOfs(size_t i) const
	{
		return (m_bFormat && m_FormatOfs[i] >= 0) ? (DWORD)m_FormatOfs[i] : m_Objects[i].defaultOfs;
	}

	int Find(DWORD obj, DWORD how) const
	{
		for (size_t i = 0; i < m_Objects.size(); ++i)
		{
			if (how == DIPH_BYID)
			{
				if (DIDFT_GETINSTANCE(obj) == DIDFT_GETINSTANCE(m_Objects[i].type) &&
					(DIDFT_GETTYPE(obj) & DIDFT_GETTYPE(m_Objects[i].type)))
					return (int)i;
			}
			else if (how == DIPH_BYOFFSET)
			{
				if (m_bFormat ? (m_FormatOfs[i] >= 0 && (DWORD)m_FormatOfs[i] == obj)
				              : m_Objects[i].defaultOfs == obj)
					return (int)i;
			}
		}
		return -1;
	}

	void Describe(size_t i, LPDIDEVICEOBJECTINSTANCEA out) const
	{
		DWORD size = out->dwSize >= sizeof(DIDEVICEOBJECTINSTANCEA) || out->dwSize == 0
			? sizeof(DIDEVICEOBJECTINSTANCEA) : out->dwSize;
		memset(out, 0, size);
		out->dwSize = size;
		out->guidType = *m_Objects[i].guid;
		out->dwOfs = CurrentOfs(i);
		out->dwType = m_Objects[i].type;
		out->dwFlags = (m_Objects[i].type & DIDFT_AXIS) ? DIDOI_ASPECTPOSITION : 0;
		snprintf(out->tszName, sizeof(out->tszName), "%s", m_Objects[i].name);
	}

	volatile ULONG m_nRef;
	Kind m_Kind;
	std::vector<Object> m_Objects;
	std::vector<int> m_FormatOfs;   // each object's offset in the format, -1: not in it
	bool m_bAcquired;
	bool m_bFormat;
	DWORD m_dwDataSize;
	bool m_bRelative;
	DWORD m_dwBufSize;
	std::vector<DIDEVICEOBJECTDATA> m_Buf;
	bool m_bOverflow;
	LONG m_Motion[3];
};

class DirectInput : public IDirectInput8A
{
public:
	DirectInput() : m_nRef(1) {}

	STDMETHODIMP QueryInterface(REFIID riid, void** ppv)
	{
		if (IsEqualGUID(riid, IID_IUnknown) || IsEqualGUID(riid, IID_IDirectInput8A))
		{
			*ppv = (IDirectInput8A*)this;
			AddRef();
			return S_OK;
		}
		*ppv = NULL;
		return E_NOINTERFACE;
	}
	STDMETHODIMP_(ULONG) AddRef() { return __sync_add_and_fetch(&m_nRef, 1); }
	STDMETHODIMP_(ULONG) Release()
	{
		ULONG n = __sync_sub_and_fetch(&m_nRef, 1);
		if (n == 0)
			delete this;
		return n;
	}

	STDMETHODIMP CreateDevice(REFGUID guid, LPDIRECTINPUTDEVICE8A* pp, LPUNKNOWN outer)
	{
		if (!pp)
			return DIERR_INVALIDPARAM;
		*pp = NULL;
		if (outer)
			return DIERR_NOAGGREGATION;
		Kind kind;
		if (IsEqualGUID(guid, GUID_SysKeyboard))
			kind = kKeyboard;
		else if (IsEqualGUID(guid, GUID_SysMouse))
			kind = kMouse;
		else
			return DIERR_DEVICENOTREG;
		Device* dev = new (std::nothrow) Device(kind);
		if (!dev)
			return DIERR_OUTOFMEMORY;
		*pp = dev;
		return DI_OK;
	}

	STDMETHODIMP EnumDevices(DWORD type, LPDIENUMDEVICESCALLBACKA cb, LPVOID ref, DWORD)
	{
		if (!cb)
			return DIERR_INVALIDPARAM;
		static const Kind s_Kinds[] = { kMouse, kKeyboard };
		for (Kind kind : s_Kinds)
		{
			bool want = type == DI8DEVCLASS_ALL ||
				(kind == kMouse && (type == DI8DEVCLASS_POINTER || type == DI8DEVTYPE_MOUSE)) ||
				(kind == kKeyboard && (type == DI8DEVCLASS_KEYBOARD || type == DI8DEVTYPE_KEYBOARD));
			if (!want)
				continue;
			DIDEVICEINSTANCEA inst;
			inst.dwSize = sizeof(inst);
			Device::Instance(kind, &inst);
			if (cb(&inst, ref) == DIENUM_STOP)
				break;
		}
		return DI_OK;
	}

	STDMETHODIMP GetDeviceStatus(REFGUID guid)
	{
		return (IsEqualGUID(guid, GUID_SysKeyboard) || IsEqualGUID(guid, GUID_SysMouse)) ? DI_OK : DIERR_DEVICENOTREG;
	}
	STDMETHODIMP RunControlPanel(HWND, DWORD) { return DIERR_UNSUPPORTED; }
	STDMETHODIMP Initialize(HINSTANCE, DWORD) { return DI_OK; }
	STDMETHODIMP FindDevice(REFGUID, LPCSTR, GUID*) { return DIERR_DEVICENOTREG; }
	STDMETHODIMP EnumDevicesBySemantics(LPCSTR, LPDIACTIONFORMATA, LPDIENUMDEVICESBYSEMANTICSCBA, LPVOID, DWORD)
	{
		return DIERR_UNSUPPORTED;
	}
	STDMETHODIMP ConfigureDevices(LPDICONFIGUREDEVICESCALLBACK, LPDICONFIGUREDEVICESPARAMSA, DWORD, LPVOID)
	{
		return DIERR_UNSUPPORTED;
	}

private:
	volatile ULONG m_nRef;
};

void Broadcast(DWORD type, DWORD data, Kind kind)
{
	for (Device* d : g_Devices)
		d->Change(kind, type, data);
}
} // namespace

HRESULT WINAPI DirectInput8Create(HINSTANCE, DWORD version, REFIID riid, LPVOID* ppv, LPUNKNOWN outer)
{
	if (!ppv)
		return DIERR_INVALIDPARAM;
	*ppv = NULL;
	if (outer)
		return DIERR_NOAGGREGATION;
	if (version < 0x0800)
		return DIERR_OLDDIRECTINPUTVERSION;
	if (!IsEqualGUID(riid, IID_IDirectInput8A))
		return DIERR_NOINTERFACE;
	DirectInput* di = new (std::nothrow) DirectInput();
	if (!di)
		return DIERR_OUTOFMEMORY;
	*ppv = (IDirectInput8A*)di;
	return DI_OK;
}

// --- The Vita's input layer -------------------------------------------------

extern "C" void nolf2_dinput_key(int dik, int down)
{
	if (dik <= 0 || dik > 255)
		return;
	BYTE v = down ? 0x80 : 0;
	pthread_mutex_lock(&g_Lock);
	if (g_KeyState[dik] != v)
	{
		g_KeyState[dik] = v;
		Broadcast(DIDFT_PSHBUTTON | DIDFT_MAKEINSTANCE(dik), v, kKeyboard);
	}
	pthread_mutex_unlock(&g_Lock);
}

extern "C" void nolf2_dinput_mouse_move(int dx, int dy, int dz)
{
	pthread_mutex_lock(&g_Lock);
	if (dx)
		Broadcast(DIDFT_RELAXIS | DIDFT_MAKEINSTANCE(0), (DWORD)dx, kMouse);
	if (dy)
		Broadcast(DIDFT_RELAXIS | DIDFT_MAKEINSTANCE(1), (DWORD)dy, kMouse);
	if (dz)
		Broadcast(DIDFT_RELAXIS | DIDFT_MAKEINSTANCE(2), (DWORD)dz, kMouse);
	pthread_mutex_unlock(&g_Lock);
}

extern "C" void nolf2_dinput_mouse_button(int button, int down)
{
	if (button < 0 || button > 3)
		return;
	BYTE v = down ? 0x80 : 0;
	pthread_mutex_lock(&g_Lock);
	if (g_MouseButtons[button] != v)
	{
		g_MouseButtons[button] = v;
		Broadcast(DIDFT_PSHBUTTON | DIDFT_MAKEINSTANCE(3 + button), v, kMouse);
	}
	pthread_mutex_unlock(&g_Lock);
}
