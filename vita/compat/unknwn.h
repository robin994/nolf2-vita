/* COM's base for the Vita build: IUnknown and the declaration macros of
 * <objbase.h>, for the interfaces the Vita's platform layer implements
 * itself (DirectInput 8, dinput.h). There is no COM runtime: an object is
 * a C++ class with these virtual methods, made by the layer's own factory
 * function (DirectInput8Create), as COM objects are by theirs.
 * Included by windows.h, outside its extern "C" block. */
#ifndef NOLF2_VITA_UNKNWN_H
#define NOLF2_VITA_UNKNWN_H

#define E_NOTIMPL      ((HRESULT)0x80004001L)
#define E_NOINTERFACE  ((HRESULT)0x80004002L)
#define E_POINTER      ((HRESULT)0x80004003L)
#define E_ACCESSDENIED ((HRESULT)0x80070005L)
#define E_OUTOFMEMORY  ((HRESULT)0x8007000EL)
#define E_INVALIDARG   ((HRESULT)0x80070057L)
#define E_PENDING      ((HRESULT)0x8000000AL)
#define REGDB_E_CLASSNOTREG   ((HRESULT)0x80040154L)
#define CLASS_E_NOAGGREGATION ((HRESULT)0x80040110L)
#define HRESULT_FROM_WIN32(x) ((HRESULT)(x) <= 0 ? (HRESULT)(x) : (HRESULT)(((x) & 0x0000FFFF) | 0x80070000))

#ifdef __cplusplus

#include <string.h>

inline int IsEqualGUID(REFGUID a, REFGUID b)
{
	return memcmp(&a, &b, sizeof(GUID)) == 0;
}
#define IsEqualIID(a, b) IsEqualGUID(a, b)
inline bool operator==(REFGUID a, REFGUID b) { return IsEqualGUID(a, b) != 0; }
inline bool operator!=(REFGUID a, REFGUID b) { return !IsEqualGUID(a, b); }

#define STDMETHODCALLTYPE
#define STDMETHOD(m)        virtual HRESULT STDMETHODCALLTYPE m
#define STDMETHOD_(t, m)    virtual t STDMETHODCALLTYPE m
#define STDMETHODIMP        HRESULT STDMETHODCALLTYPE
#define STDMETHODIMP_(t)    t STDMETHODCALLTYPE
#define PURE                = 0
#define THIS_
#define THIS                void

struct IUnknown
{
	STDMETHOD(QueryInterface)(REFIID riid, void **ppv) PURE;
	STDMETHOD_(ULONG, AddRef)() PURE;
	STDMETHOD_(ULONG, Release)() PURE;
	virtual ~IUnknown() {}
};
typedef IUnknown *LPUNKNOWN;

extern const IID IID_IUnknown;

#endif /* __cplusplus */

#endif /* NOLF2_VITA_UNKNWN_H */
