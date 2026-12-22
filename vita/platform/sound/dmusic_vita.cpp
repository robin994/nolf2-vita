// DirectMusic 8 (dmusici.h) over music_core: COM's shell, the threads and the
// notifications. The engine's own music manager and loader run above it.
//
// The mixer's thread adds the music to its blocks; "nolf2_music", on the same
// core below it, reads the files, decodes them ahead and tells the manager's
// thread about the notifications.

#include <dmusici.h>

#include "music_core.h"
#include "nolf2_job.h"
#include "nolf2_mixer.h"
#include "nolf2_prof.h"

#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>

#include <math.h>
#include <string.h>

#include <atomic>
#include <memory>
#include <string>
#include <vector>

extern "C" void nolf2_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

const GUID CLSID_DirectMusicPerformance = { 0xd2ac2881, 0xb39b, 0x11d1, { 0x87, 0x04, 0x00, 0x60, 0x08, 0x93, 0xb1, 0xbd } };
const GUID CLSID_DirectMusicSegment = { 0xd2ac2882, 0xb39b, 0x11d1, { 0x87, 0x04, 0x00, 0x60, 0x08, 0x93, 0xb1, 0xbd } };
const GUID CLSID_DirectMusicStyle = { 0xd2ac288a, 0xb39b, 0x11d1, { 0x87, 0x04, 0x00, 0x60, 0x08, 0x93, 0xb1, 0xbd } };
const GUID CLSID_DirectMusicChordMap = { 0xd2ac288f, 0xb39b, 0x11d1, { 0x87, 0x04, 0x00, 0x60, 0x08, 0x93, 0xb1, 0xbd } };
const GUID CLSID_DirectMusicCollection = { 0x480ff4b0, 0x28b2, 0x11d1, { 0xbe, 0xf7, 0x00, 0xc0, 0x4f, 0xbf, 0x8f, 0xef } };
const GUID CLSID_DirectSoundWave = { 0x8a667154, 0xf9cb, 0x11d2, { 0xad, 0x8a, 0x00, 0x60, 0xb0, 0x57, 0x5a, 0xbc } };
const GUID IID_IStream = { 0x0000000c, 0, 0, { 0xc0, 0, 0, 0, 0, 0, 0, 0x46 } };
const GUID IID_IPersistStream = { 0x00000109, 0, 0, { 0xc0, 0, 0, 0, 0, 0, 0, 0x46 } };
const GUID IID_IDirectMusicObject8 = { 0xd2ac28b5, 0xb39b, 0x11d1, { 0x87, 0x04, 0x00, 0x60, 0x08, 0x93, 0xb1, 0xbd } };
const GUID IID_IDirectMusicLoader8 = { 0x19e7c08c, 0x0a44, 0x4e6a, { 0xa1, 0x16, 0x59, 0x5a, 0x7c, 0xd5, 0xde, 0x8c } };
const GUID IID_IDirectMusicGetLoader8 = { 0x68a04844, 0xd13d, 0x11d1, { 0xaf, 0xa6, 0x00, 0xaa, 0x00, 0x24, 0xd8, 0xb6 } };
const GUID IID_IDirectMusicPerformance8 = { 0x679c4137, 0xc62e, 0x4147, { 0xb2, 0xb4, 0x9d, 0x56, 0x9a, 0xcb, 0x25, 0x4c } };
const GUID IID_IDirectMusicSegment8 = { 0xc6784488, 0x41a3, 0x418f, { 0xaa, 0x15, 0xb3, 0x50, 0x93, 0xba, 0x42, 0xd4 } };
const GUID IID_IDirectMusicSegmentState8 = { 0xa50e4730, 0x0ae4, 0x48a7, { 0x98, 0x39, 0xbc, 0x04, 0xbf, 0xe0, 0x77, 0x72 } };
const GUID IID_IDirectMusicStyle8 = { 0xfd24ad8a, 0xa260, 0x453d, { 0xbf, 0x50, 0x6f, 0x93, 0x84, 0xf7, 0x09, 0x85 } };
const GUID IID_IDirectSoundFXWavesReverb8 = { 0x46858c3a, 0x0dc6, 0x45e3, { 0xb7, 0x60, 0xd4, 0xee, 0xf1, 0x6c, 0xb3, 0x25 } };
const GUID GUID_DSFX_WAVES_REVERB = { 0x87fc0268, 0x9a55, 0x4360, { 0x95, 0xaa, 0x00, 0x4a, 0x1d, 0x9d, 0xe2, 0x6c } };
const GUID GUID_NULL = { 0, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } };
const GUID GUID_DirectMusicAllTypes = { 0xd2ac2893, 0xb39b, 0x11d1, { 0x87, 0x04, 0x00, 0x60, 0x08, 0x93, 0xb1, 0xbd } };
const GUID GUID_NOTIFICATION_SEGMENT = { 0xd2ac2899, 0xb39b, 0x11d1, { 0x87, 0x04, 0x00, 0x60, 0x08, 0x93, 0xb1, 0xbd } };
const GUID GUID_PerfMasterVolume = { 0xd2ac28b1, 0xb39b, 0x11d1, { 0x87, 0x04, 0x00, 0x60, 0x08, 0x93, 0xb1, 0xbd } };

// The port's own: a wave object as what it is
static const GUID IID_Nolf2Wave = { 0x6e6f6c66, 0x3277, 0x6176, { 0x65, 0, 0, 0, 0, 0, 0, 1 } };

namespace
{
	namespace nm = nolf2_music;

	template <class T> class Refs : public T
	{
	public:
		Refs() : m_nRefs(1) {}
		STDMETHOD_(ULONG, AddRef)() { return ++m_nRefs; }
		STDMETHOD_(ULONG, Release)()
		{
			const ULONG n = --m_nRefs;
			if (!n)
				delete this;
			return n;
		}
		STDMETHOD(QueryInterface)(REFIID, void** ppv) { *ppv = NULL; return E_NOINTERFACE; }
	private:
		std::atomic<ULONG> m_nRefs;
	};

	// What the loader makes: an object that loads itself from a stream
	template <class T> class Loadable : public Refs<T>, public IDirectMusicObject, public IPersistStream
	{
	public:
		explicit Loadable(const GUID& iid) : m_iid(iid) {}
		STDMETHOD_(ULONG, AddRef)() { return Refs<T>::AddRef(); }
		STDMETHOD_(ULONG, Release)() { return Refs<T>::Release(); }
		STDMETHOD(QueryInterface)(REFIID riid, void** ppv)
		{
			if (riid == m_iid)
				*ppv = static_cast<T*>(this);
			else if (riid == IID_IDirectMusicObject8)
				*ppv = static_cast<IDirectMusicObject*>(this);
			else if (riid == IID_IPersistStream)
				*ppv = static_cast<IPersistStream*>(this);
			else
			{
				*ppv = NULL;
				return E_NOINTERFACE;
			}
			AddRef();
			return S_OK;
		}
		STDMETHOD(GetDescriptor)(LPDMUS_OBJECTDESC p) { p->dwValidData = 0; return S_OK; }	// the loader keeps none of them
		STDMETHOD(Load)(IStream*) { return S_OK; }
	private:
		const GUID& m_iid;
	};

	struct IWave : public IUnknown
	{
		nm::File m_cFile;
	};
	class Wave : public Loadable<IWave>
	{
	public:
		Wave() : Loadable<IWave>(IID_Nolf2Wave) {}
	};

	class Segment : public Loadable<IDirectMusicSegment8>
	{
	public:
		Segment() : Loadable<IDirectMusicSegment8>(IID_IDirectMusicSegment8), m_nStartPoint(0) {}
		STDMETHOD(SetStartPoint)(MUSIC_TIME mt)
		{
			if (mt < 0 || !m_p || mt >= m_p->nLength)
				return DMUS_E_OUT_OF_RANGE;
			m_nStartPoint = mt;
			return S_OK;
		}
		STDMETHOD(SetParam)(REFGUID, DWORD, DWORD, MUSIC_TIME, void*) { return S_OK; }
		STDMETHOD(Download)(IUnknown*) { return S_OK; }	// no instruments
		STDMETHOD(Unload)(IUnknown*) { return S_OK; }
		STDMETHOD(Load)(IStream* pStream);

		nm::SegmentPtr m_p;
		MUSIC_TIME m_nStartPoint;
	};

	HRESULT Segment::Load(IStream* pStream)
	{
		// The size is the header's: these streams have no Stat
		DWORD aHead[2];
		ULONG n = 0;
		if (FAILED(pStream->Read(aHead, 8, &n)) || n != 8 || aHead[1] > 1024 * 1024)
			return DMUS_E_CANNOTREAD;
		std::vector<BYTE> aData(8 + aHead[1]);
		memcpy(aData.data(), aHead, 8);
		if (FAILED(pStream->Read(aData.data() + 8, aHead[1], &n)) || n != aHead[1])
			return DMUS_E_CANNOTREAD;
		std::shared_ptr<nm::Segment> p = std::make_shared<nm::Segment>();
		if (!nm::Parse(aData.data(), aData.size(), *p))
			return DMUS_E_CANNOTREAD;

		IDirectMusicGetLoader8* pGetLoader;
		IDirectMusicLoader* pLoader = NULL;
		if (SUCCEEDED(pStream->QueryInterface(IID_IDirectMusicGetLoader8, (void**)&pGetLoader)))
		{
			pGetLoader->GetLoader(&pLoader);
			pGetLoader->Release();
		}
		for (size_t i = 0; pLoader && i < p->aWaves.size(); ++i)
		{
			DMUS_OBJECTDESC cDesc;
			memset(&cDesc, 0, sizeof(cDesc));
			cDesc.dwSize = sizeof(cDesc);
			cDesc.dwValidData = DMUS_OBJ_CLASS | DMUS_OBJ_FILENAME;
			cDesc.guidClass = CLSID_DirectSoundWave;
			MultiByteToWideChar(CP_ACP, 0, p->aWaves[i].sName.c_str(), -1, cDesc.wszFileName, DMUS_MAX_FILENAME - 1);
			IWave* pWave = NULL;	// one that can't be found is silent, as on Windows
			if (SUCCEEDED(pLoader->GetObject(&cDesc, IID_Nolf2Wave, (void**)&pWave)) && pWave)
			{
				p->aWaves[i].cFile = pWave->m_cFile;
				pWave->Release();
			}
		}
		if (pLoader)
			pLoader->Release();
		m_p = p;
		return S_OK;
	}

	// The game's four FADE.STY: a motif of volume curves that no level plays
	class Style : public Loadable<IDirectMusicStyle8>
	{
	public:
		Style() : Loadable<IDirectMusicStyle8>(IID_IDirectMusicStyle8) {}
		STDMETHOD(GetBand)(WCHAR*, IDirectMusicBand** pp) { *pp = NULL; return S_FALSE; }
		STDMETHOD(GetMotif)(WCHAR*, IDirectMusicSegment** pp) { *pp = NULL; return S_FALSE; }
	};

	class State : public Refs<IDirectMusicSegmentState8>
	{
	public:
		explicit State(Segment* p) : m_nId(0), m_pSegment(p) { p->AddRef(); }
		~State() { m_pSegment->Release(); }
		STDMETHOD(QueryInterface)(REFIID riid, void** ppv)
		{
			// The manager asks a new state for this interface and never
			// releases the first pointer: here the two are one
			*ppv = riid == IID_IDirectMusicSegmentState8 ? static_cast<IDirectMusicSegmentState8*>(this) : NULL;
			return *ppv ? S_OK : E_NOINTERFACE;
		}
		STDMETHOD(GetSegment)(IDirectMusicSegment** pp) { m_pSegment->AddRef(); *pp = m_pSegment; return S_OK; }
		STDMETHOD(GetStartPoint)(MUSIC_TIME* p) { *p = m_pSegment->m_nStartPoint; return S_OK; }

		unsigned m_nId;
	private:
		Segment* m_pSegment;
	};

	class AudioPath : public Refs<IDirectMusicAudioPath>
	{
	public:
		STDMETHOD(GetObjectInPath)(DWORD, DWORD, DWORD, REFGUID, DWORD, REFGUID, void** ppv)
		{
			// The buffer the music would go through: only effects ask for it
			*ppv = NULL;
			IDirectSound8* p;
			HRESULT hr = CoCreateInstance(CLSID_DirectSound8, NULL, CLSCTX_INPROC_SERVER, IID_IDirectSound8, (void**)&p);
			if (FAILED(hr))
				return hr;
			DSBUFFERDESC cDesc;
			memset(&cDesc, 0, sizeof(cDesc));
			cDesc.dwSize = sizeof(cDesc);
			cDesc.dwFlags = DSBCAPS_PRIMARYBUFFER;
			LPDIRECTSOUNDBUFFER pBuffer = NULL;
			hr = p->CreateSoundBuffer(&cDesc, &pBuffer, NULL);
			*ppv = pBuffer;
			p->Release();
			return hr;
		}
		STDMETHOD(Activate)(BOOL) { return S_OK; }
	};

	// --- The threads. s_CoreMutex: music_core's; s_MixMutex and s_WorkMutex:
	// held while the mixer and the music's thread use the performance

	SceKernelLwMutexWork s_CoreMutex, s_MixMutex, s_WorkMutex;
	SceUID s_nWake = -1;
	nm::Performance* s_pCore;
	std::atomic<HANDLE> s_hNotify;
	std::atomic<bool> s_bEvents;

	void LockCore() { sceKernelLockLwMutex(&s_CoreMutex, 1, NULL); }
	void UnlockCore() { sceKernelUnlockLwMutex(&s_CoreMutex, 1); }

	void MixMusic(float* pMix, int nFrames)	// the mixer's thread
	{
		sceKernelLockLwMutex(&s_MixMutex, 1, NULL);
		const bool b = s_pCore != NULL;
		if (b && s_pCore->Mix(pMix, nFrames))
			s_bEvents = true;
		sceKernelUnlockLwMutex(&s_MixMutex, 1);
		if (b)
			sceKernelSignalSema(s_nWake, 1);
	}

	int MusicThread(SceSize, void*)
	{
		uint64_t nReport = sceKernelGetProcessTimeWide(), nBusy = 0;
		for (;;)
		{
			sceKernelWaitSema(s_nWake, 1, NULL);
			const uint64_t nStart = sceKernelGetProcessTimeWide();
			for (bool bMore = true; bMore;)
			{
				if (s_bEvents.exchange(false))
				{
					const HANDLE h = s_hNotify;
					if (h)
						SetEvent(h);
				}
				sceKernelLockLwMutex(&s_WorkMutex, 1, NULL);
				bMore = s_pCore && s_pCore->Work();
				sceKernelUnlockLwMutex(&s_WorkMutex, 1);
			}
			const uint64_t nNow = sceKernelGetProcessTimeWide();
			nBusy += nNow - nStart;
			if (nNow - nReport >= 10000000)
			{
				nm::Performance::Stats s = { 0, 0, 0, 0 };
				sceKernelLockLwMutex(&s_WorkMutex, 1, NULL);
				if (s_pCore)
					s = s_pCore->TakeStats();
				sceKernelUnlockLwMutex(&s_WorkMutex, 1);
				nolf2_log("music: 10 s, up to %d waves at once, %u late, %u starved, %u missing, reading and decoding %.1f%%",
					s.nVoices, s.nLate, s.nStarved, s.nMissing, nBusy * 100.0 / (nNow - nReport));
				nReport = nNow;
				nBusy = 0;
			}
		}
		return 0;
	}

	bool StartThreads()
	{
		static bool s_bStarted;
		if (s_bStarted)
			return true;
		sceKernelCreateLwMutex(&s_CoreMutex, "nolf2 music core", SCE_KERNEL_MUTEX_ATTR_RECURSIVE, 0, NULL);
		sceKernelCreateLwMutex(&s_MixMutex, "nolf2 music mix", SCE_KERNEL_MUTEX_ATTR_RECURSIVE, 0, NULL);
		sceKernelCreateLwMutex(&s_WorkMutex, "nolf2 music work", SCE_KERNEL_MUTEX_ATTR_RECURSIVE, 0, NULL);
		s_nWake = sceKernelCreateSema("nolf2 music", 0, 0, 1, NULL);
		// Below the core's other work: it has 0.37 s of margin
		const SceUID n = sceKernelCreateThread("nolf2_music", MusicThread, 0xB0, 64 * 1024, 0, nolf2_spare_core(), NULL);
		if (s_nWake < 0 || n < 0 || sceKernelStartThread(n, 0, NULL) < 0)
			return false;
		g_pfnNolf2Music = MixMusic;
		s_bStarted = true;
		return true;
	}

	nm::When WhenOf(DWORD dwFlags)
	{
		return dwFlags & DMUS_SEGF_SEGMENTEND ? nm::SEGMENT_END : dwFlags & DMUS_SEGF_MEASURE ? nm::MEASURE
			: dwFlags & (DMUS_SEGF_BEAT | DMUS_SEGF_GRID) ? nm::BEAT : nm::NOW;
	}

	class Performance : public Refs<IDirectMusicPerformance8>
	{
	public:
		Performance() : m_pCore(NULL) {}
		~Performance() { CloseDown(); }

		STDMETHOD(InitAudio)(IDirectMusic** ppDirectMusic, LPDIRECTSOUND*, HWND, DWORD, DWORD, DWORD, DMUS_AUDIOPARAMS*)
		{
			if (!nolf2_mixer_start() || !StartThreads())
				return E_FAIL;
			if (!m_pCore)
			{
				m_pCore = new nm::Performance(LockCore, UnlockCore);
				Exchange(m_pCore);
			}
			if (ppDirectMusic)
				*ppDirectMusic = new Refs<IDirectMusic>;
			return S_OK;
		}
		STDMETHOD(CreateStandardAudioPath)(DWORD, DWORD, BOOL, IDirectMusicAudioPath** pp) { *pp = new AudioPath; return S_OK; }
		STDMETHOD(SetDefaultAudioPath)(IDirectMusicAudioPath*) { return S_OK; }
		STDMETHOD(CloseDown)()
		{
			if (!m_pCore)
				return S_OK;
			m_pCore->Stop(0, NULL, nm::NOW);
			Exchange(NULL);
			// What still played gives its states back
			float aSilence[512 * 2];
			m_pCore->Mix(aSilence, 512);
			DMUS_NOTIFICATION_PMSG* p;
			while (GetNotificationPMsg(&p) == S_OK)
				FreePMsg(p);
			delete m_pCore;
			m_pCore = NULL;
			return S_OK;
		}
		STDMETHOD(PlaySegment)(IDirectMusicSegment* pSegment, DWORD dwFlags, LONGLONG, IDirectMusicSegmentState** pp)
		{
			if (pp)
				*pp = NULL;
			Segment* p = static_cast<Segment*>(static_cast<IDirectMusicSegment8*>(pSegment));
			if (!m_pCore || !p || !p->m_p)
				return E_POINTER;
			State* pState = new State(p);	// this reference is the performance's
			if (pp)
			{
				pState->AddRef();
				*pp = pState;
			}
			// The core's lock, so that nothing of it is heard before its id is known
			LockCore();
			// Waves sound past their segment's end whatever the flag says:
			// dmusic's page has invalidation cut notes and curves, and says
			// nothing of waves; the game's are recorded with their tails
			pState->m_nId = m_pCore->Play(p->m_p, WhenOf(dwFlags), (dwFlags & DMUS_SEGF_SECONDARY) != 0,
				!(dwFlags & DMUS_SEGF_NOINVALIDATE), p->m_nStartPoint, pState);
			UnlockCore();
			return S_OK;
		}
		STDMETHOD(Stop)(IDirectMusicSegment* pSegment, IDirectMusicSegmentState* pState, MUSIC_TIME, DWORD dwFlags)
		{
			if (!m_pCore)
				return E_FAIL;
			const Segment* p = static_cast<Segment*>(static_cast<IDirectMusicSegment8*>(pSegment));
			m_pCore->Stop(pState ? static_cast<State*>(pState)->m_nId : 0, p ? p->m_p.get() : NULL, WhenOf(dwFlags));
			return S_OK;
		}
		STDMETHOD(IsPlaying)(IDirectMusicSegment* pSegment, IDirectMusicSegmentState* pState)
		{
			const Segment* p = static_cast<Segment*>(static_cast<IDirectMusicSegment8*>(pSegment));
			return m_pCore && m_pCore->IsPlaying(pState ? static_cast<State*>(pState)->m_nId : 0, p ? p->m_p.get() : NULL) ? S_OK : S_FALSE;
		}
		STDMETHOD(GetSegmentState)(IDirectMusicSegmentState** pp, MUSIC_TIME)
		{
			LockCore();
			State* p = m_pCore ? static_cast<State*>(m_pCore->Current()) : NULL;
			if (p)
				p->AddRef();
			UnlockCore();
			*pp = p;
			return p ? S_OK : E_FAIL;
		}
		STDMETHOD(GetTime)(REFERENCE_TIME* prt, MUSIC_TIME* pmt)
		{
			const REFERENCE_TIME rt = m_pCore ? m_pCore->Now() * 10000000 / nm::RATE : 0;
			if (prt)
				*prt = rt;
			return pmt ? ReferenceToMusicTime(rt, pmt) : S_OK;
		}
		STDMETHOD(GetResolvedTime)(REFERENCE_TIME rt, REFERENCE_TIME* prt, DWORD) { *prt = rt; return S_OK; }
		STDMETHOD(ReferenceToMusicTime)(REFERENCE_TIME rt, MUSIC_TIME* pmt)
		{
			*pmt = (MUSIC_TIME)(rt * nm::PPQN * 2 / 10000000);	// at 120 beats a minute, the performance's own
			return S_OK;
		}
		STDMETHOD(SetGlobalParam)(REFGUID rguid, void* p, DWORD n)
		{
			if (!m_pCore || !(rguid == GUID_PerfMasterVolume) || n != sizeof(long))
				return E_INVALIDARG;
			m_pCore->SetVolume((int)*(const long*)p);
			return S_OK;
		}
		STDMETHOD(AddNotificationType)(REFGUID) { return S_OK; }
		STDMETHOD(SetNotificationHandle)(HANDLE h, REFERENCE_TIME) { s_hNotify = h; return S_OK; }
		STDMETHOD(GetNotificationPMsg)(DMUS_NOTIFICATION_PMSG** pp)
		{
			nm::Event e;
			*pp = NULL;
			if (!m_pCore || !m_pCore->NextEvent(e))
				return S_FALSE;
			State* pState = static_cast<State*>(e.pTag);
			DMUS_NOTIFICATION_PMSG* p = new DMUS_NOTIFICATION_PMSG;
			p->dwSize = sizeof(*p);
			p->punkUser = static_cast<IDirectMusicSegmentState8*>(pState);
			p->guidNotificationType = GUID_NOTIFICATION_SEGMENT;
			p->dwNotificationOption = e.eWhat == nm::STARTED ? DMUS_NOTIFICATION_SEGSTART
				: e.eWhat == nm::ALMOST_ENDED ? DMUS_NOTIFICATION_SEGALMOSTEND
				: e.eWhat == nm::ENDED ? DMUS_NOTIFICATION_SEGEND : DMUS_NOTIFICATION_SEGABORT;
			if (e.eWhat == nm::STARTED || e.eWhat == nm::ALMOST_ENDED)
				pState->AddRef();	// the last ones carry the performance's reference
			*pp = p;
			return S_OK;
		}
		STDMETHOD(FreePMsg)(DMUS_PMSG* p)
		{
			if (p->punkUser)
				p->punkUser->Release();
			delete static_cast<DMUS_NOTIFICATION_PMSG*>(p);
			return S_OK;
		}

	private:
		static void Exchange(nm::Performance* p)
		{
			sceKernelLockLwMutex(&s_WorkMutex, 1, NULL);
			sceKernelLockLwMutex(&s_MixMutex, 1, NULL);
			s_pCore = p;
			sceKernelUnlockLwMutex(&s_MixMutex, 1);
			sceKernelUnlockLwMutex(&s_WorkMutex, 1);
		}
		nm::Performance* m_pCore;
	};

	template <class T> HRESULT Make(REFIID riid, void** ppv)
	{
		T* p = new T;
		const HRESULT hr = p->QueryInterface(riid, ppv);
		p->Release();
		return hr;
	}
}

HRESULT nolf2_wave_set_file(IUnknown* pWave, const char* pszPath, DWORD nPos, DWORD nSize)
{
	IWave* p;
	const HRESULT hr = pWave->QueryInterface(IID_Nolf2Wave, (void**)&p);
	if (FAILED(hr))
		return hr;
	p->m_cFile.sPath = pszPath;
	p->m_cFile.nPos = nPos;
	p->m_cFile.nSize = nSize;
	p->Release();
	return S_OK;
}

HRESULT nolf2_dmusic_create(REFGUID clsid, REFIID riid, void** ppv)
{
	if (clsid == CLSID_DirectMusicPerformance)
	{
		*ppv = static_cast<IDirectMusicPerformance8*>(new Performance);
		return S_OK;
	}
	if (clsid == CLSID_DirectMusicSegment)
		return Make<Segment>(riid, ppv);
	if (clsid == CLSID_DirectSoundWave)
		return Make<Wave>(riid, ppv);
	if (clsid == CLSID_DirectMusicStyle)
		return Make<Style>(riid, ppv);
	return REGDB_E_CLASSNOTREG;
}
