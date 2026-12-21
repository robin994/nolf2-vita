/* dinput.h for the Vita build: DirectInput 8's declarations, written from
 * Microsoft's documentation (the values are the documented ones).
 *
 * The key codes (DIK_*, the PC keyboard's scan codes) are what the game
 * compares with the engine's device objects. The interfaces, structures and
 * constants are what the engine's input manager (sys/win/input.cpp) and the
 * modern build's ##gamepad device (src/modern/xinput/gamepad_device.h, an
 * IDirectInputDevice8A of its own) use. The Vita's implementation of
 * DirectInput8Create, the system keyboard and the system mouse is
 * vita/platform/input/vita_dinput.cpp. */
#ifndef NOLF2_VITA_DINPUT_H
#define NOLF2_VITA_DINPUT_H

#define DIK_ESCAPE  0x01
#define DIK_1       0x02
#define DIK_2       0x03
#define DIK_3       0x04
#define DIK_4       0x05
#define DIK_5       0x06
#define DIK_6       0x07
#define DIK_7       0x08
#define DIK_8       0x09
#define DIK_9       0x0A
#define DIK_0       0x0B
#define DIK_MINUS   0x0C
#define DIK_EQUALS  0x0D
#define DIK_BACK    0x0E
#define DIK_TAB     0x0F
#define DIK_Q       0x10
#define DIK_W       0x11
#define DIK_E       0x12
#define DIK_R       0x13
#define DIK_T       0x14
#define DIK_Y       0x15
#define DIK_U       0x16
#define DIK_I       0x17
#define DIK_O       0x18
#define DIK_P       0x19
#define DIK_RETURN  0x1C
#define DIK_LCONTROL 0x1D
#define DIK_A       0x1E
#define DIK_S       0x1F
#define DIK_D       0x20
#define DIK_F       0x21
#define DIK_G       0x22
#define DIK_H       0x23
#define DIK_J       0x24
#define DIK_K       0x25
#define DIK_L       0x26
#define DIK_GRAVE   0x29
#define DIK_LSHIFT  0x2A
#define DIK_Z       0x2C
#define DIK_X       0x2D
#define DIK_C       0x2E
#define DIK_V       0x2F
#define DIK_B       0x30
#define DIK_N       0x31
#define DIK_M       0x32
#define DIK_RSHIFT  0x36
#define DIK_LMENU   0x38
#define DIK_SPACE   0x39
#define DIK_CAPITAL 0x3A
#define DIK_F1      0x3B
#define DIK_F2      0x3C
#define DIK_F3      0x3D
#define DIK_F4      0x3E
#define DIK_F5      0x3F
#define DIK_F6      0x40
#define DIK_F7      0x41
#define DIK_F8      0x42
#define DIK_F9      0x43
#define DIK_F10     0x44
#define DIK_F11     0x57
#define DIK_F12     0x58
#define DIK_F13     0x64
#define DIK_F14     0x65
#define DIK_F15     0x66
#define DIK_RCONTROL 0x9D
#define DIK_RMENU   0xB8
#define DIK_PAUSE   0xC5
#define DIK_HOME    0xC7
#define DIK_UP      0xC8
#define DIK_PRIOR   0xC9
#define DIK_LEFT    0xCB
#define DIK_RIGHT   0xCD
#define DIK_END     0xCF
#define DIK_DOWN    0xD0
#define DIK_NEXT    0xD1
#define DIK_INSERT  0xD2
#define DIK_DELETE  0xD3


#ifdef __cplusplus

#include <windows.h>

#ifndef DIRECTINPUT_VERSION
#define DIRECTINPUT_VERSION 0x0800
#endif

/* Results */
#define DI_OK                     S_OK
#define DI_NOTATTACHED            S_FALSE
#define DI_BUFFEROVERFLOW         S_FALSE
#define DI_PROPNOEFFECT           S_FALSE
#define DI_NOEFFECT               S_FALSE
#define DI_POLLEDDEVICE           ((HRESULT)0x00000002L)
#define DI_DOWNLOADSKIPPED        ((HRESULT)0x00000003L)
#define DI_EFFECTRESTARTED        ((HRESULT)0x00000004L)
#define DI_TRUNCATED              ((HRESULT)0x00000008L)
#define DI_SETTINGSNOTSAVED       ((HRESULT)0x0000000BL)
#define DI_TRUNCATEDANDRESTARTED  ((HRESULT)0x0000000CL)
#define DIERR_OLDDIRECTINPUTVERSION  HRESULT_FROM_WIN32(1150)
#define DIERR_BETADIRECTINPUTVERSION HRESULT_FROM_WIN32(1153)
#define DIERR_BADDRIVERVER        HRESULT_FROM_WIN32(119)
#define DIERR_DEVICENOTREG        REGDB_E_CLASSNOTREG
#define DIERR_NOTFOUND            HRESULT_FROM_WIN32(2)
#define DIERR_OBJECTNOTFOUND      HRESULT_FROM_WIN32(2)
#define DIERR_INVALIDPARAM        E_INVALIDARG
#define DIERR_NOINTERFACE         E_NOINTERFACE
#define DIERR_GENERIC             E_FAIL
#define DIERR_OUTOFMEMORY         E_OUTOFMEMORY
#define DIERR_UNSUPPORTED         E_NOTIMPL
#define DIERR_NOTINITIALIZED      HRESULT_FROM_WIN32(21)
#define DIERR_ALREADYINITIALIZED  HRESULT_FROM_WIN32(1247)
#define DIERR_NOAGGREGATION       CLASS_E_NOAGGREGATION
#define DIERR_OTHERAPPHASPRIO     E_ACCESSDENIED
#define DIERR_INPUTLOST           HRESULT_FROM_WIN32(30)
#define DIERR_ACQUIRED            HRESULT_FROM_WIN32(170)
#define DIERR_NOTACQUIRED         HRESULT_FROM_WIN32(12)
#define DIERR_READONLY            E_ACCESSDENIED
#define DIERR_HANDLEEXISTS        E_ACCESSDENIED
#define DIERR_INSUFFICIENTPRIVS   ((HRESULT)0x80040200L)
#define DIERR_DEVICEFULL          ((HRESULT)0x80040201L)
#define DIERR_MOREDATA            ((HRESULT)0x80040202L)
#define DIERR_NOTDOWNLOADED       ((HRESULT)0x80040203L)
#define DIERR_HASEFFECTS          ((HRESULT)0x80040204L)
#define DIERR_NOTEXCLUSIVEACQUIRED ((HRESULT)0x80040205L)
#define DIERR_INCOMPLETEEFFECT    ((HRESULT)0x80040206L)
#define DIERR_NOTBUFFERED         ((HRESULT)0x80040207L)
#define DIERR_EFFECTPLAYING       ((HRESULT)0x80040208L)
#define DIERR_UNPLUGGED           ((HRESULT)0x80040209L)
#define DIERR_REPORTFULL          ((HRESULT)0x8004020AL)

/* Device types (dwDevType: the low byte the type, the next the subtype) */
#define DI8DEVCLASS_ALL         0
#define DI8DEVCLASS_DEVICE      1
#define DI8DEVCLASS_POINTER     2
#define DI8DEVCLASS_KEYBOARD    3
#define DI8DEVCLASS_GAMECTRL    4
#define DI8DEVTYPE_DEVICE       0x11
#define DI8DEVTYPE_MOUSE        0x12
#define DI8DEVTYPE_KEYBOARD     0x13
#define DI8DEVTYPE_JOYSTICK     0x14
#define DI8DEVTYPE_GAMEPAD      0x15
#define DI8DEVTYPE_DRIVING      0x16
#define DI8DEVTYPE_FLIGHT       0x17
#define DI8DEVTYPE_1STPERSON    0x18
#define DI8DEVTYPEMOUSE_TRADITIONAL   2
#define DI8DEVTYPEKEYBOARD_PCENH      4
#define DI8DEVTYPEGAMEPAD_STANDARD    2
#define DIDEVTYPE_HID           0x00010000
#define GET_DIDEVICE_TYPE(t)    LOBYTE(t)
#define GET_DIDEVICE_SUBTYPE(t) HIBYTE(t)
#define DIEFT_GETTYPE(n)        LOBYTE(n)

/* EnumDevices */
#define DIEDFL_ALLDEVICES       0x00000000
#define DIEDFL_ATTACHEDONLY     0x00000001
#define DIEDFL_FORCEFEEDBACK    0x00000100
#define DIENUM_STOP             0
#define DIENUM_CONTINUE         1

/* Capabilities */
#define DIDC_ATTACHED           0x00000001
#define DIDC_POLLEDDEVICE       0x00000002
#define DIDC_EMULATED           0x00000004
#define DIDC_POLLEDDATAFORMAT   0x00000008
#define DIDC_FORCEFEEDBACK      0x00000100

/* Object types (dwType: the low byte the type, then the instance) */
#define DIDFT_ALL               0x00000000
#define DIDFT_RELAXIS           0x00000001
#define DIDFT_ABSAXIS           0x00000002
#define DIDFT_AXIS              0x00000003
#define DIDFT_PSHBUTTON         0x00000004
#define DIDFT_TGLBUTTON         0x00000008
#define DIDFT_BUTTON            0x0000000C
#define DIDFT_POV               0x00000010
#define DIDFT_COLLECTION        0x00000040
#define DIDFT_NODATA            0x00000080
#define DIDFT_ANYINSTANCE       0x00FFFF00
#define DIDFT_INSTANCEMASK      DIDFT_ANYINSTANCE
#define DIDFT_MAKEINSTANCE(n)   ((WORD)(n) << 8)
#define DIDFT_GETTYPE(n)        LOBYTE(n)
#define DIDFT_GETINSTANCE(n)    LOWORD((n) >> 8)
#define DIDFT_FFACTUATOR        0x01000000
#define DIDFT_FFEFFECTTRIGGER   0x02000000
#define DIDFT_OPTIONAL          0x80000000
#define DIDOI_ASPECTPOSITION    0x00000100

/* Data formats */
#define DIDF_ABSAXIS            0x00000001
#define DIDF_RELAXIS            0x00000002

/* Properties: small numbers in place of GUIDs, compared by address */
#define MAKEDIPROP(prop)        (*(const GUID *)(prop))
#define DIPROP_BUFFERSIZE       MAKEDIPROP(1)
#define DIPROP_AXISMODE         MAKEDIPROP(2)
#define DIPROP_GRANULARITY      MAKEDIPROP(3)
#define DIPROP_RANGE            MAKEDIPROP(4)
#define DIPROP_DEADZONE         MAKEDIPROP(5)
#define DIPROP_SATURATION       MAKEDIPROP(6)
#define DIPH_DEVICE             0
#define DIPH_BYOFFSET           1
#define DIPH_BYID               2
#define DIPH_BYUSAGE            3
#define DIPROPRANGE_NOMIN       ((LONG)0x80000000)
#define DIPROPRANGE_NOMAX       ((LONG)0x7FFFFFFF)
#define DIPROPAXISMODE_ABS      0
#define DIPROPAXISMODE_REL      1

/* Cooperative levels, GetDeviceData */
#define DISCL_EXCLUSIVE         0x00000001
#define DISCL_NONEXCLUSIVE      0x00000002
#define DISCL_FOREGROUND        0x00000004
#define DISCL_BACKGROUND        0x00000008
#define DISCL_NOWINKEY          0x00000010
#define DIGDD_PEEK              0x00000001

/* Effects */
#define DIEFF_OBJECTIDS         0x00000001
#define DIEFF_OBJECTOFFSETS     0x00000002
#define DIEFF_CARTESIAN         0x00000010
#define DIEFF_POLAR             0x00000020
#define DIEFF_SPHERICAL         0x00000040
#define DIEP_DIRECTION          0x00000040
#define DIES_SOLO               0x00000001

typedef struct DIDEVCAPS {
	DWORD dwSize;
	DWORD dwFlags;
	DWORD dwDevType;
	DWORD dwAxes;
	DWORD dwButtons;
	DWORD dwPOVs;
	DWORD dwFFSamplePeriod;
	DWORD dwFFMinTimeResolution;
	DWORD dwFirmwareRevision;
	DWORD dwHardwareRevision;
	DWORD dwFFDriverVersion;
} DIDEVCAPS, *LPDIDEVCAPS;

typedef struct _DIOBJECTDATAFORMAT {
	const GUID *pguid;
	DWORD dwOfs;
	DWORD dwType;
	DWORD dwFlags;
} DIOBJECTDATAFORMAT, *LPDIOBJECTDATAFORMAT;
typedef const DIOBJECTDATAFORMAT *LPCDIOBJECTDATAFORMAT;

typedef struct _DIDATAFORMAT {
	DWORD dwSize;
	DWORD dwObjSize;
	DWORD dwFlags;
	DWORD dwDataSize;
	DWORD dwNumObjs;
	LPDIOBJECTDATAFORMAT rgodf;
} DIDATAFORMAT, *LPDIDATAFORMAT;
typedef const DIDATAFORMAT *LPCDIDATAFORMAT;

typedef struct DIDEVICEOBJECTINSTANCEA {
	DWORD dwSize;
	GUID  guidType;
	DWORD dwOfs;
	DWORD dwType;
	DWORD dwFlags;
	CHAR  tszName[MAX_PATH];
	DWORD dwFFMaxForce;
	DWORD dwFFForceResolution;
	WORD  wCollectionNumber;
	WORD  wDesignatorIndex;
	WORD  wUsagePage;
	WORD  wUsage;
	DWORD dwDimension;
	WORD  wExponent;
	WORD  wReportId;
} DIDEVICEOBJECTINSTANCEA, *LPDIDEVICEOBJECTINSTANCEA;
typedef const DIDEVICEOBJECTINSTANCEA *LPCDIDEVICEOBJECTINSTANCEA;
typedef DIDEVICEOBJECTINSTANCEA DIDEVICEOBJECTINSTANCE;
typedef LPDIDEVICEOBJECTINSTANCEA LPDIDEVICEOBJECTINSTANCE;
typedef LPCDIDEVICEOBJECTINSTANCEA LPCDIDEVICEOBJECTINSTANCE;

typedef struct DIDEVICEINSTANCEA {
	DWORD dwSize;
	GUID  guidInstance;
	GUID  guidProduct;
	DWORD dwDevType;
	CHAR  tszInstanceName[MAX_PATH];
	CHAR  tszProductName[MAX_PATH];
	GUID  guidFFDriver;
	WORD  wUsagePage;
	WORD  wUsage;
} DIDEVICEINSTANCEA, *LPDIDEVICEINSTANCEA;
typedef const DIDEVICEINSTANCEA *LPCDIDEVICEINSTANCEA;
typedef DIDEVICEINSTANCEA DIDEVICEINSTANCE;
typedef LPDIDEVICEINSTANCEA LPDIDEVICEINSTANCE;
typedef LPCDIDEVICEINSTANCEA LPCDIDEVICEINSTANCE;

typedef struct DIPROPHEADER {
	DWORD dwSize;
	DWORD dwHeaderSize;
	DWORD dwObj;
	DWORD dwHow;
} DIPROPHEADER, *LPDIPROPHEADER;
typedef const DIPROPHEADER *LPCDIPROPHEADER;

typedef struct DIPROPDWORD {
	DIPROPHEADER diph;
	DWORD dwData;
} DIPROPDWORD, *LPDIPROPDWORD;
typedef const DIPROPDWORD *LPCDIPROPDWORD;

typedef struct DIPROPRANGE {
	DIPROPHEADER diph;
	LONG lMin;
	LONG lMax;
} DIPROPRANGE, *LPDIPROPRANGE;
typedef const DIPROPRANGE *LPCDIPROPRANGE;

typedef struct DIDEVICEOBJECTDATA {
	DWORD    dwOfs;
	DWORD    dwData;
	DWORD    dwTimeStamp;
	DWORD    dwSequence;
	UINT_PTR uAppData;
} DIDEVICEOBJECTDATA, *LPDIDEVICEOBJECTDATA;
typedef const DIDEVICEOBJECTDATA *LPCDIDEVICEOBJECTDATA;

typedef struct _DIMOUSESTATE {
	LONG lX, lY, lZ;
	BYTE rgbButtons[4];
} DIMOUSESTATE, *LPDIMOUSESTATE;
#define DIMOFS_X        0
#define DIMOFS_Y        4
#define DIMOFS_Z        8
#define DIMOFS_BUTTON0  12
#define DIMOFS_BUTTON1  13
#define DIMOFS_BUTTON2  14
#define DIMOFS_BUTTON3  15
#define DIMOFS_BUTTON4  16
#define DIMOFS_BUTTON5  17
#define DIMOFS_BUTTON6  18
#define DIMOFS_BUTTON7  19

typedef struct DIJOYSTATE {
	LONG  lX, lY, lZ;
	LONG  lRx, lRy, lRz;
	LONG  rglSlider[2];
	DWORD rgdwPOV[4];
	BYTE  rgbButtons[32];
} DIJOYSTATE, *LPDIJOYSTATE;

typedef struct DIJOYSTATE2 {
	LONG  lX, lY, lZ;
	LONG  lRx, lRy, lRz;
	LONG  rglSlider[2];
	DWORD rgdwPOV[4];
	BYTE  rgbButtons[128];
	LONG  lVX, lVY, lVZ;
	LONG  lVRx, lVRy, lVRz;
	LONG  rglVSlider[2];
	LONG  lAX, lAY, lAZ;
	LONG  lARx, lARy, lARz;
	LONG  rglASlider[2];
	LONG  lFX, lFY, lFZ;
	LONG  lFRx, lFRy, lFRz;
	LONG  rglFSlider[2];
} DIJOYSTATE2, *LPDIJOYSTATE2;
#define DIJOFS_X            0
#define DIJOFS_Y            4
#define DIJOFS_Z            8
#define DIJOFS_RX           12
#define DIJOFS_RY           16
#define DIJOFS_RZ           20
#define DIJOFS_SLIDER(n)    (24 + (n) * 4)
#define DIJOFS_POV(n)       (32 + (n) * 4)
#define DIJOFS_BUTTON(n)    (48 + (n))

typedef struct DIENVELOPE {
	DWORD dwSize;
	DWORD dwAttackLevel;
	DWORD dwAttackTime;
	DWORD dwFadeLevel;
	DWORD dwFadeTime;
} DIENVELOPE, *LPDIENVELOPE;

typedef struct DIEFFECT {
	DWORD  dwSize;
	DWORD  dwFlags;
	DWORD  dwDuration;
	DWORD  dwSamplePeriod;
	DWORD  dwGain;
	DWORD  dwTriggerButton;
	DWORD  dwTriggerRepeatInterval;
	DWORD  cAxes;
	LPDWORD rgdwAxes;
	LPLONG rglDirection;
	LPDIENVELOPE lpEnvelope;
	DWORD  cbTypeSpecificParams;
	LPVOID lpvTypeSpecificParams;
	DWORD  dwStartDelay;
} DIEFFECT, *LPDIEFFECT;
typedef const DIEFFECT *LPCDIEFFECT;

/* Structures only passed through by pointer here */
typedef struct DIEFFECTINFOA *LPDIEFFECTINFOA;
typedef const struct DIEFFECTINFOA *LPCDIEFFECTINFOA;
typedef struct DIEFFESCAPE *LPDIEFFESCAPE;
typedef struct DIFILEEFFECT *LPDIFILEEFFECT;
typedef const struct DIFILEEFFECT *LPCDIFILEEFFECT;
typedef struct _DIACTIONFORMATA *LPDIACTIONFORMATA;
typedef struct _DIDEVICEIMAGEINFOHEADERA *LPDIDEVICEIMAGEINFOHEADERA;
typedef struct _DICONFIGUREDEVICESPARAMSA *LPDICONFIGUREDEVICESPARAMSA;

struct IDirectInputEffect;
struct IDirectInputDevice8A;
typedef IDirectInputEffect *LPDIRECTINPUTEFFECT;
typedef IDirectInputDevice8A *LPDIRECTINPUTDEVICE8A;
typedef LPDIRECTINPUTDEVICE8A LPDIRECTINPUTDEVICE8;
typedef IDirectInputDevice8A IDirectInputDevice8;

typedef BOOL (CALLBACK *LPDIENUMDEVICESCALLBACKA)(LPCDIDEVICEINSTANCEA, LPVOID);
typedef BOOL (CALLBACK *LPDIENUMDEVICEOBJECTSCALLBACKA)(LPCDIDEVICEOBJECTINSTANCEA, LPVOID);
typedef BOOL (CALLBACK *LPDIENUMEFFECTSCALLBACKA)(LPCDIEFFECTINFOA, LPVOID);
typedef BOOL (CALLBACK *LPDIENUMCREATEDEFFECTOBJECTSCALLBACK)(LPDIRECTINPUTEFFECT, LPVOID);
typedef BOOL (CALLBACK *LPDIENUMEFFECTSINFILECALLBACK)(LPCDIFILEEFFECT, LPVOID);
typedef BOOL (CALLBACK *LPDIENUMDEVICESBYSEMANTICSCBA)(LPCDIDEVICEINSTANCEA, LPDIRECTINPUTDEVICE8A, DWORD, DWORD, LPVOID);
typedef BOOL (CALLBACK *LPDICONFIGUREDEVICESCALLBACK)(IUnknown *, LPVOID);
#define LPDIENUMDEVICESCALLBACK       LPDIENUMDEVICESCALLBACKA
#define LPDIENUMDEVICEOBJECTSCALLBACK LPDIENUMDEVICEOBJECTSCALLBACKA

struct IDirectInputEffect : public IUnknown
{
	STDMETHOD(Initialize)(HINSTANCE, DWORD, REFGUID) PURE;
	STDMETHOD(GetEffectGuid)(GUID *) PURE;
	STDMETHOD(GetParameters)(LPDIEFFECT, DWORD) PURE;
	STDMETHOD(SetParameters)(LPCDIEFFECT, DWORD) PURE;
	STDMETHOD(Start)(DWORD, DWORD) PURE;
	STDMETHOD(Stop)() PURE;
	STDMETHOD(GetEffectStatus)(LPDWORD) PURE;
	STDMETHOD(Download)() PURE;
	STDMETHOD(Unload)() PURE;
	STDMETHOD(Escape)(LPDIEFFESCAPE) PURE;
};

struct IDirectInputDevice8A : public IUnknown
{
	STDMETHOD(GetCapabilities)(LPDIDEVCAPS) PURE;
	STDMETHOD(EnumObjects)(LPDIENUMDEVICEOBJECTSCALLBACKA, LPVOID, DWORD) PURE;
	STDMETHOD(GetProperty)(REFGUID, LPDIPROPHEADER) PURE;
	STDMETHOD(SetProperty)(REFGUID, LPCDIPROPHEADER) PURE;
	STDMETHOD(Acquire)() PURE;
	STDMETHOD(Unacquire)() PURE;
	STDMETHOD(GetDeviceState)(DWORD, LPVOID) PURE;
	STDMETHOD(GetDeviceData)(DWORD, LPDIDEVICEOBJECTDATA, LPDWORD, DWORD) PURE;
	STDMETHOD(SetDataFormat)(LPCDIDATAFORMAT) PURE;
	STDMETHOD(SetEventNotification)(HANDLE) PURE;
	STDMETHOD(SetCooperativeLevel)(HWND, DWORD) PURE;
	STDMETHOD(GetObjectInfo)(LPDIDEVICEOBJECTINSTANCEA, DWORD, DWORD) PURE;
	STDMETHOD(GetDeviceInfo)(LPDIDEVICEINSTANCEA) PURE;
	STDMETHOD(RunControlPanel)(HWND, DWORD) PURE;
	STDMETHOD(Initialize)(HINSTANCE, DWORD, REFGUID) PURE;
	STDMETHOD(CreateEffect)(REFGUID, LPCDIEFFECT, LPDIRECTINPUTEFFECT *, LPUNKNOWN) PURE;
	STDMETHOD(EnumEffects)(LPDIENUMEFFECTSCALLBACKA, LPVOID, DWORD) PURE;
	STDMETHOD(GetEffectInfo)(LPDIEFFECTINFOA, REFGUID) PURE;
	STDMETHOD(GetForceFeedbackState)(LPDWORD) PURE;
	STDMETHOD(SendForceFeedbackCommand)(DWORD) PURE;
	STDMETHOD(EnumCreatedEffectObjects)(LPDIENUMCREATEDEFFECTOBJECTSCALLBACK, LPVOID, DWORD) PURE;
	STDMETHOD(Escape)(LPDIEFFESCAPE) PURE;
	STDMETHOD(Poll)() PURE;
	STDMETHOD(SendDeviceData)(DWORD, LPCDIDEVICEOBJECTDATA, LPDWORD, DWORD) PURE;
	STDMETHOD(EnumEffectsInFile)(LPCSTR, LPDIENUMEFFECTSINFILECALLBACK, LPVOID, DWORD) PURE;
	STDMETHOD(WriteEffectToFile)(LPCSTR, DWORD, LPDIFILEEFFECT, DWORD) PURE;
	STDMETHOD(BuildActionMap)(LPDIACTIONFORMATA, LPCSTR, DWORD) PURE;
	STDMETHOD(SetActionMap)(LPDIACTIONFORMATA, LPCSTR, DWORD) PURE;
	STDMETHOD(GetImageInfo)(LPDIDEVICEIMAGEINFOHEADERA) PURE;
};

struct IDirectInput8A : public IUnknown
{
	STDMETHOD(CreateDevice)(REFGUID, LPDIRECTINPUTDEVICE8A *, LPUNKNOWN) PURE;
	STDMETHOD(EnumDevices)(DWORD, LPDIENUMDEVICESCALLBACKA, LPVOID, DWORD) PURE;
	STDMETHOD(GetDeviceStatus)(REFGUID) PURE;
	STDMETHOD(RunControlPanel)(HWND, DWORD) PURE;
	STDMETHOD(Initialize)(HINSTANCE, DWORD) PURE;
	STDMETHOD(FindDevice)(REFGUID, LPCSTR, GUID *) PURE;
	STDMETHOD(EnumDevicesBySemantics)(LPCSTR, LPDIACTIONFORMATA, LPDIENUMDEVICESBYSEMANTICSCBA, LPVOID, DWORD) PURE;
	STDMETHOD(ConfigureDevices)(LPDICONFIGUREDEVICESCALLBACK, LPDICONFIGUREDEVICESPARAMSA, DWORD, LPVOID) PURE;
};
typedef IDirectInput8A *LPDIRECTINPUT8A;
typedef LPDIRECTINPUT8A LPDIRECTINPUT8;
typedef IDirectInput8A IDirectInput8;

/* Interface ids, object types, the system devices (vita_dinput.cpp) */
extern const IID IID_IDirectInput8A;
extern const IID IID_IDirectInputDevice8A;
#define IID_IDirectInput8       IID_IDirectInput8A
#define IID_IDirectInputDevice8 IID_IDirectInputDevice8A
extern const GUID GUID_XAxis, GUID_YAxis, GUID_ZAxis;
extern const GUID GUID_RxAxis, GUID_RyAxis, GUID_RzAxis;
extern const GUID GUID_Slider, GUID_Button, GUID_Key, GUID_POV, GUID_Unknown;
extern const GUID GUID_SysMouse, GUID_SysKeyboard, GUID_Joystick;
extern const DIDATAFORMAT c_dfDIMouse, c_dfDIKeyboard, c_dfDIJoystick, c_dfDIJoystick2;

HRESULT WINAPI DirectInput8Create(HINSTANCE hinst, DWORD version, REFIID riid, LPVOID *ppv, LPUNKNOWN outer);

#endif /* __cplusplus */

#endif /* NOLF2_VITA_DINPUT_H */
