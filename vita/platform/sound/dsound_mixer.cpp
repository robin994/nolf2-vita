// DirectSound 8 (dsound.h) as a software mixer: every playing buffer, 2D or
// 3D, is resampled and added up in one thread that feeds sceAudioOut, 48 kHz
// stereo, 512 frames at a time.
//
// The play position a buffer reports is the mixer's. The thread runs on the
// core the game leaves free (nolf2_job.h) at a high priority: a block is due
// every 10.7 ms. A buffer's lock is held for one voice's block, some tens of
// microseconds, so the game never waits for a whole mix.
//
// 3D buffers follow DirectSound's distance rule (full volume within the
// minimum distance, minimum/distance beyond it, silence past the maximum
// distance with DSBCAPS_MUTE3DATMAXDISTANCE) and are heard as in headphones:
// the far ear gets the sound later, weaker and duller. That stands for
// DS3DALG_HRTF_FULL, whose filters are Microsoft's.
//
// A file named soundlog.txt in the game's folder makes the thread write what
// it plays to sounddump.wav (its content: how many seconds, 60 if none).

#include <dsound.h>

#include "nolf2_job.h"
#include "nolf2_late.h"
#include "nolf2_read.h"
#include "nolf2_mixer.h"
#include "vita_path.h"

#include <psp2/audioout.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>

#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <atomic>

extern "C" void nolf2_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

const GUID CLSID_DirectSound8 = { 0x3901cc3f, 0x84b5, 0x4fa4, { 0xba, 0x35, 0xaa, 0x81, 0x72, 0xb8, 0xa0, 0x9b } };
const GUID IID_IDirectSound8 = { 0xc50a7e93, 0xf395, 0x4834, { 0x9e, 0xf6, 0x7f, 0xa9, 0x9d, 0xe5, 0x09, 0x66 } };
const GUID IID_IDirectSoundBuffer8 = { 0x6825a449, 0x7524, 0x4d82, { 0x92, 0x0f, 0x50, 0xe3, 0x6a, 0xb3, 0xab, 0x1e } };
const GUID IID_IDirectSound3DBuffer = { 0x279afa86, 0x4981, 0x11ce, { 0xa5, 0x21, 0x00, 0x20, 0xaf, 0x0b, 0xe5, 0x60 } };
const GUID IID_IDirectSound3DListener = { 0x279afa84, 0x4981, 0x11ce, { 0xa5, 0x21, 0x00, 0x20, 0xaf, 0x0b, 0xe5, 0x60 } };
const GUID IID_IKsPropertySet = { 0x31efac30, 0x515c, 0x11d0, { 0xa9, 0xaa, 0x00, 0xaa, 0x00, 0x61, 0xbe, 0x93 } };
const GUID DS3DALG_DEFAULT = { 0, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } };
const GUID DS3DALG_HRTF_FULL = { 0xc2413340, 0x1c1b, 0x11d2, { 0x94, 0xf5, 0x00, 0xc0, 0x4f, 0xc2, 0x8a, 0xca } };

void (*volatile g_pfnNolf2Music)(float*, int);

namespace
{
	enum { RATE = 48000, BLOCK = 512, MAX_VOICES = 256, EAR_DELAY = 32 };

	struct Vec { float x, y, z; };
	float Dot(const Vec& a, const Vec& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
	Vec Sub(const Vec& a, const Vec& b) { Vec v = { a.x - b.x, a.y - b.y, a.z - b.z }; return v; }
	Vec Cross(const Vec& a, const Vec& b)
	{
		Vec v = { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
		return v;
	}
	Vec Unit(const Vec& a)
	{
		const float f = sqrtf(Dot(a, a));
		Vec v = { 0, 0, 0 };
		if (f > 1e-6f)
			v.x = a.x / f, v.y = a.y / f, v.z = a.z / f;
		return v;
	}

	float Gain(LONG lHundredths)
	{
		return lHundredths <= DSBVOLUME_MIN ? 0.0f : lHundredths >= 0 ? 1.0f : powf(10.0f, lHundredths / 2000.0f);
	}

	struct Lock
	{
		explicit Lock(SceKernelLwMutexWork& m) : m_m(m) { sceKernelLockLwMutex(&m_m, 1, NULL); }
		~Lock() { sceKernelUnlockLwMutex(&m_m, 1); }
		SceKernelLwMutexWork& m_m;
	};

	struct Listener
	{
		Vec Pos, Vel, Front, Top;
		float fDoppler;
	};

	class Buffer;
	SceKernelLwMutexWork g_Mutex;	// the voices, the listener, the volumes
	Buffer* g_apVoices[MAX_VOICES];
	Listener g_Listener = { { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 1 }, { 0, 1, 0 }, 1.0f };
	float g_fMaster = 1.0f;

	class Buffer : public IDirectSoundBuffer8
	{
	public:
		explicit Buffer(const DSBUFFERDESC& d);
		virtual ~Buffer();

		STDMETHOD(QueryInterface)(REFIID riid, void** ppv);
		STDMETHOD_(ULONG, AddRef)() { return ++m_nRefs; }
		STDMETHOD_(ULONG, Release)()
		{
			const ULONG n = --m_nRefs;
			if (!n)
				delete this;
			return n;
		}

		STDMETHOD(GetCurrentPosition)(LPDWORD pdwPlay, LPDWORD pdwWrite)
		{
			::Lock cLock(g_Mutex);
			const DWORD nFrame = (DWORD)(m_nPos >> 32);
			if (pdwPlay)
				*pdwPlay = nFrame * m_nAlign;
			if (pdwWrite)	// the next block's reach
				*pdwWrite = m_nFrames ? (nFrame + (m_bPlaying ? BLOCK * m_nRate / RATE + 1 : 0)) % m_nFrames * m_nAlign : 0;
			return DS_OK;
		}
		STDMETHOD(GetVolume)(LONG* pl) { *pl = m_lVolume; return DS_OK; }
		STDMETHOD(GetPan)(LONG* pl) { *pl = m_lPan; return DS_OK; }
		STDMETHOD(GetFrequency)(LPDWORD p) { *p = m_nRate; return DS_OK; }
		STDMETHOD(GetStatus)(LPDWORD p)
		{
			*p = m_bPlaying ? DSBSTATUS_PLAYING | (m_bLoop ? DSBSTATUS_LOOPING : 0) : 0;
			return DS_OK;
		}
		STDMETHOD(Lock)(DWORD dwOffset, DWORD dwBytes, LPVOID* pp1, LPDWORD pn1, LPVOID* pp2, LPDWORD pn2, DWORD)
		{
			if (dwOffset >= m_nBytes || dwBytes > m_nBytes)
				return DSERR_INVALIDPARAM;
			if (!Own())
				return DSERR_OUTOFMEMORY;
			const DWORD n1 = dwBytes < m_nBytes - dwOffset ? dwBytes : m_nBytes - dwOffset;
			*pp1 = m_pData + dwOffset;
			*pn1 = n1;
			if (pp2)
				*pp2 = n1 < dwBytes ? m_pData : NULL;
			if (pn2)
				*pn2 = dwBytes - n1;
			return DS_OK;
		}
		STDMETHOD(Unlock)(LPVOID, DWORD, LPVOID, DWORD) { return DS_OK; }
		STDMETHOD(Play)(DWORD, DWORD, DWORD dwFlags)
		{
			if (m_bPrimary)
				return DS_OK;
			::Lock cLock(g_Mutex);
			m_bLoop = (dwFlags & DSBPLAY_LOOPING) != 0;
			if (!m_bPlaying)
			{
				m_bPlaying = true;
				m_bFresh = true;
			}
			return DS_OK;
		}
		STDMETHOD(SetCurrentPosition)(DWORD dwPosition)
		{
			if (dwPosition >= m_nBytes)
				return DSERR_INVALIDPARAM;
			::Lock cLock(g_Mutex);
			m_nPos = (uint64_t)(dwPosition / m_nAlign) << 32;
			return DS_OK;
		}
		STDMETHOD(SetFormat)(LPCWAVEFORMATEX) { return DS_OK; }	// the primary's: the port's is fixed
		STDMETHOD(SetVolume)(LONG l)
		{
			if (l < DSBVOLUME_MIN || l > DSBVOLUME_MAX)
				return DSERR_INVALIDPARAM;
			::Lock cLock(g_Mutex);
			m_lVolume = l;
			m_fVolume = Gain(l);
			if (m_bPrimary)
				g_fMaster = m_fVolume;
			return DS_OK;
		}
		STDMETHOD(SetPan)(LONG l)
		{
			if (l < DSBPAN_LEFT || l > DSBPAN_RIGHT)
				return DSERR_INVALIDPARAM;
			::Lock cLock(g_Mutex);
			m_lPan = l;
			m_aPan[0] = Gain(-l);
			m_aPan[1] = Gain(l);
			return DS_OK;
		}
		STDMETHOD(SetFrequency)(DWORD n)
		{
			::Lock cLock(g_Mutex);
			m_nRate = n ? n : m_nOwnRate;
			return DS_OK;
		}
		STDMETHOD(Stop)()
		{
			::Lock cLock(g_Mutex);
			m_bPlaying = false;
			return DS_OK;
		}
		STDMETHOD(Restore)() { return DS_OK; }

		// Memory of its own for the samples, once somebody writes some
		bool Own()
		{
			if (m_pData && !m_bLent)
				return true;
			BYTE* const p = (BYTE*)malloc(m_nBytes);
			if (!p)
			{
				nolf2_log("sound: no memory for a buffer of %u bytes", (unsigned)m_nBytes);
				return false;
			}
			if (m_bLent)
			{
				if (m_nLate >= 0)
					nolf2_late_need(m_pData, m_nBytes);
				memcpy(p, m_pData, m_nBytes);
			}
			else
				memset(p, m_nBits == 8 ? 0x80 : 0, m_nBytes);
			::Lock cLock(g_Mutex);
			m_pData = p;
			if (m_bLent)
				m_nLate = -1;
			m_bLent = false;
			return true;
		}

		// With the lock held. Adds one block to pMix; false if silent
		bool Mix(float* pMix);

		class Buffer3D : public IDirectSound3DBuffer
		{
		public:
			Buffer* m_p;
			STDMETHOD(QueryInterface)(REFIID riid, void** ppv) { return m_p->QueryInterface(riid, ppv); }
			STDMETHOD_(ULONG, AddRef)() { return m_p->AddRef(); }
			STDMETHOD_(ULONG, Release)() { return m_p->Release(); }
			STDMETHOD(SetConeOrientation)(float, float, float, DWORD) { return DS_OK; }	// cones stay 360 degrees wide
			STDMETHOD(SetMaxDistance)(float f, DWORD) { ::Lock cLock(g_Mutex); m_p->m_fMax = f; return DS_OK; }
			STDMETHOD(SetMinDistance)(float f, DWORD) { ::Lock cLock(g_Mutex); m_p->m_fMin = f; return DS_OK; }
			STDMETHOD(SetPosition)(float x, float y, float z, DWORD)
			{
				::Lock cLock(g_Mutex);
				m_p->m_vPos.x = x, m_p->m_vPos.y = y, m_p->m_vPos.z = z;
				return DS_OK;
			}
			STDMETHOD(SetVelocity)(float x, float y, float z, DWORD)
			{
				::Lock cLock(g_Mutex);
				m_p->m_vVel.x = x, m_p->m_vVel.y = y, m_p->m_vVel.z = z;
				return DS_OK;
			}
		};
		class Listener3D : public IDirectSound3DListener
		{
		public:
			Buffer* m_p;
			STDMETHOD(QueryInterface)(REFIID riid, void** ppv) { return m_p->QueryInterface(riid, ppv); }
			STDMETHOD_(ULONG, AddRef)() { return m_p->AddRef(); }
			STDMETHOD_(ULONG, Release)() { return m_p->Release(); }
			STDMETHOD(SetDopplerFactor)(float f, DWORD) { ::Lock cLock(g_Mutex); g_Listener.fDoppler = f; return DS_OK; }
			STDMETHOD(SetOrientation)(float xF, float yF, float zF, float xT, float yT, float zT, DWORD)
			{
				const Vec vF = { xF, yF, zF }, vT = { xT, yT, zT };
				::Lock cLock(g_Mutex);
				g_Listener.Front = Unit(vF);
				g_Listener.Top = Unit(vT);
				return DS_OK;
			}
			STDMETHOD(SetPosition)(float x, float y, float z, DWORD)
			{
				const Vec v = { x, y, z };
				::Lock cLock(g_Mutex);
				g_Listener.Pos = v;
				return DS_OK;
			}
			STDMETHOD(SetVelocity)(float x, float y, float z, DWORD)
			{
				const Vec v = { x, y, z };
				::Lock cLock(g_Mutex);
				g_Listener.Vel = v;
				return DS_OK;
			}
		};

		std::atomic<ULONG> m_nRefs;
		Buffer3D m_3D;
		Listener3D m_Listener;
		BYTE* m_pData;	// NULL until there is something to play
		bool m_bLent;	// nolf2_sound_lend: the memory isn't its own
		DWORD m_nBytes, m_nFrames, m_nAlign, m_nChannels, m_nBits, m_nOwnRate, m_nRate, m_dwFlags;
		uint64_t m_nPos;	// frames, 32.32
		bool m_bPrimary, m_bLoop, m_bFresh;
		volatile bool m_bPlaying;
		LONG m_lVolume, m_lPan;
		float m_fVolume, m_aPan[2];
		Vec m_vPos, m_vVel;
		float m_fMin, m_fMax;
		// What the last block ended with
		float m_aGain[2], m_aDelay[2], m_aLow[2], m_aHistory[EAR_DELAY];
		int m_nSlot;
		int m_nLate;	// nolf2_late.h; -1: all the sound is there
		volatile bool m_bHeld;	// nolf2_sound_hold

	private:
		DWORD Resample(float* pOut, float fSpeed);
	};

	Buffer::Buffer(const DSBUFFERDESC& d)
		: m_nRefs(1), m_pData(NULL), m_bLent(false), m_nBytes(d.dwBufferBytes), m_nFrames(0), m_nAlign(4), m_nChannels(2), m_nBits(16),
		m_nOwnRate(RATE), m_nRate(RATE), m_dwFlags(d.dwFlags), m_nPos(0), m_bPrimary((d.dwFlags & DSBCAPS_PRIMARYBUFFER) != 0),
		m_bLoop(false), m_bFresh(true), m_bPlaying(false), m_lVolume(0), m_lPan(0), m_fVolume(1.0f), m_fMin(1.0f), m_fMax(1e9f), m_nSlot(-1), m_nLate(-1),
		m_bHeld(false)
	{
		m_3D.m_p = m_Listener.m_p = this;
		m_aPan[0] = m_aPan[1] = 1.0f;
		memset(&m_vPos, 0, sizeof(m_vPos));
		memset(&m_vVel, 0, sizeof(m_vVel));
		memset(m_aGain, 0, sizeof(m_aGain));
		memset(m_aDelay, 0, sizeof(m_aDelay));
		memset(m_aLow, 0, sizeof(m_aLow));
		memset(m_aHistory, 0, sizeof(m_aHistory));
		if (m_bPrimary)
			return;
		m_nChannels = d.lpwfxFormat->nChannels;
		m_nBits = d.lpwfxFormat->wBitsPerSample;
		m_nAlign = m_nChannels * m_nBits / 8;
		m_nOwnRate = m_nRate = d.lpwfxFormat->nSamplesPerSec;
		m_nBytes -= m_nBytes % m_nAlign;
		m_nFrames = m_nBytes / m_nAlign;
		::Lock cLock(g_Mutex);
		for (int i = 0; i < MAX_VOICES && m_nSlot < 0; ++i)
			if (!g_apVoices[i])
			{
				g_apVoices[i] = this;
				m_nSlot = i;
			}
	}

	Buffer::~Buffer()
	{
		if (m_nSlot >= 0)
		{
			::Lock cLock(g_Mutex);
			g_apVoices[m_nSlot] = NULL;
		}
		if (m_bLent)
			return;
		if (m_nLate >= 0)
			nolf2_late_end(this);
		free(m_pData);
	}

	HRESULT Buffer::QueryInterface(REFIID riid, void** ppv)
	{
		if (riid == IID_IDirectSoundBuffer8)
			*ppv = static_cast<IDirectSoundBuffer8*>(this);
		else if (riid == IID_IDirectSound3DBuffer && !m_bPrimary && (m_dwFlags & DSBCAPS_CTRL3D))
			*ppv = static_cast<IDirectSound3DBuffer*>(&m_3D);
		else if (riid == IID_IDirectSound3DListener && m_bPrimary && (m_dwFlags & DSBCAPS_CTRL3D))
			*ppv = static_cast<IDirectSound3DListener*>(&m_Listener);
		else
		{
			*ppv = NULL;
			return E_NOINTERFACE;
		}
		AddRef();
		return S_OK;
	}

	// One sample, -1..1
	inline float Sample(const BYTE* p, DWORD nBits, DWORD i)
	{
		return nBits == 16 ? ((const short*)p)[i] * (1.0f / 32768.0f) : (p[i] - 128) * (1.0f / 128.0f);
	}

	// BLOCK frames (m_nChannels floats each); returns how many are sound, and
	// moves the position. A buffer without a loop ends by itself
	DWORD Buffer::Resample(float* pOut, float fSpeed)
	{
		const uint64_t nEnd = (uint64_t)m_nFrames << 32;
		const uint64_t nStep = (uint64_t)((double)m_nRate * fSpeed / RATE * 4294967296.0);
		uint64_t nPos = m_nPos;
		DWORD i = 0;
		for (; i < BLOCK; ++i)
		{
			while (nPos >= nEnd)
			{
				if (!m_bLoop)
				{
					m_bPlaying = false;
					m_nPos = 0;
					return i;
				}
				nPos -= nEnd;
			}
			const DWORD a = (DWORD)(nPos >> 32);
			DWORD b = a + 1;
			if (b == m_nFrames)
				b = m_bLoop ? 0 : a;
			const float t = (float)((DWORD)nPos >> 8) * (1.0f / 16777216.0f);
			for (DWORD c = 0; c < m_nChannels; ++c)
			{
				const float f = Sample(m_pData, m_nBits, a * m_nChannels + c);
				pOut[i * m_nChannels + c] = f + (Sample(m_pData, m_nBits, b * m_nChannels + c) - f) * t;
			}
			nPos += nStep;
		}
		m_nPos = nPos;
		return BLOCK;
	}

	bool Buffer::Mix(float* pMix)
	{
		static float s_aIn[EAR_DELAY + BLOCK * 2];
		float* const pIn = s_aIn + EAR_DELAY;
		const bool b3D = (m_dwFlags & DSBCAPS_CTRL3D) && m_nChannels == 1;
		if (m_bHeld)
			return false;
		if (!m_pData)
		{
			m_bPlaying = false;	// its memory was taken back
			return false;
		}
		// Still being decoded: it waits for what this block may reach
		if (m_nLate >= 0)
		{
			const DWORD nReady = nolf2_late_ready(m_nLate) / m_nAlign;
			const DWORD nReach = (DWORD)(m_nPos >> 32) + BLOCK * 3 * (m_nRate / RATE + 1) + 1;	// 3: the most Doppler makes of it
			if (nReady < m_nFrames && nReady < nReach)
				return false;
		}
		const bool bFresh = m_bFresh;
		float aGain[2], aDelay[2] = { 0, 0 }, aDull[2] = { 1, 1 }, fSpeed = 1.0f;
		m_bFresh = false;
		if (b3D)
		{
			const Vec vTo = Sub(m_vPos, g_Listener.Pos);
			const float fDist = sqrtf(Dot(vTo, vTo));
			float fGain = m_fVolume;
			if (fDist > m_fMax && (m_dwFlags & DSBCAPS_MUTE3DATMAXDISTANCE))
				fGain = 0.0f;
			else if (fDist > m_fMin)
				fGain *= m_fMin / (fDist < m_fMax ? fDist : m_fMax);
			aGain[0] = aGain[1] = fGain;
			if (fDist > 1e-3f)
			{
				const Vec vDir = Unit(vTo);
				const Vec vRight = Cross(g_Listener.Top, g_Listener.Front);	// left-handed axes
				const float fSide = Dot(vDir, vRight), fFront = Dot(vDir, g_Listener.Front);
				const int nFar = fSide > 0 ? 0 : 1;
				const float fAside = fabsf(fSide);
				aGain[nFar] *= powf(10.0f, -0.55f * fAside);	// 11 dB at the side
				aDelay[nFar] = fAside * (EAR_DELAY - 1);		// 0.65 ms
				aDull[nFar] = 1.0f - 0.72f * fAside;
				if (fFront < 0)	// the ears' shells face forwards
				{
					aDull[0] *= 1.0f + 0.45f * fFront;
					aDull[1] *= 1.0f + 0.45f * fFront;
				}
				if (g_Listener.fDoppler > 0)
				{
					const float fSound = 343.0f, fLimit = fSound * 0.5f;
					float fMine = Dot(g_Listener.Vel, vDir) * g_Listener.fDoppler, fIts = Dot(m_vVel, vDir) * g_Listener.fDoppler;
					fMine = fMine < -fLimit ? -fLimit : fMine > fLimit ? fLimit : fMine;
					fIts = fIts < -fLimit ? -fLimit : fIts > fLimit ? fLimit : fIts;
					fSpeed = (fSound + fMine) / (fSound + fIts);
				}
			}
		}
		else
		{
			aGain[0] = m_fVolume * m_aPan[0];
			aGain[1] = m_fVolume * m_aPan[1];
		}
		if (bFresh)
		{
			memcpy(m_aGain, aGain, sizeof(aGain));
			memcpy(m_aDelay, aDelay, sizeof(aDelay));
			memset(m_aLow, 0, sizeof(m_aLow));
			memset(m_aHistory, 0, sizeof(m_aHistory));
		}
		const DWORD n = Resample(pIn, fSpeed);
		const bool bSilent = aGain[0] + aGain[1] + m_aGain[0] + m_aGain[1] <= 0.0f;
		if (b3D)
		{
			// The ears' tails past the sound's end are cut: under a millisecond
			memset(pIn + n, 0, (BLOCK - n) * sizeof(float));
			memcpy(s_aIn, m_aHistory, sizeof(m_aHistory));
			memcpy(m_aHistory, pIn + BLOCK - EAR_DELAY, sizeof(m_aHistory));
		}
		if (!bSilent)
			for (int e = 0; e < 2; ++e)
			{
				float fGain = m_aGain[e];
				const float fGainStep = (aGain[e] - fGain) * (1.0f / BLOCK);
				float* pOut = pMix + e;
				if (b3D)
				{
					float fDelay = m_aDelay[e], fLow = m_aLow[e];
					const float fDelayStep = (aDelay[e] - fDelay) * (1.0f / BLOCK), fDull = aDull[e];
					for (int i = 0; i < BLOCK; ++i)
					{
						const int nBack = (int)fDelay;
						const float t = fDelay - nBack;
						const float* q = pIn + i - nBack;
						const float f = t > 0 ? q[0] + (q[-1] - q[0]) * t : q[0];
						fLow += (f - fLow) * fDull;
						pOut[i * 2] += fLow * fGain;
						fGain += fGainStep;
						fDelay += fDelayStep;
					}
					m_aLow[e] = fLow;
				}
				else
				{
					const float* q = pIn + (m_nChannels == 2 ? e : 0);
					for (DWORD i = 0; i < n; ++i, q += m_nChannels)
					{
						pOut[i * 2] += *q * fGain;
						fGain += fGainStep;
					}
				}
			}
		memcpy(m_aGain, aGain, sizeof(aGain));
		memcpy(m_aDelay, aDelay, sizeof(aDelay));
		return !bSilent;
	}

	// --- The thread

	class Dump
	{
	public:
		Dump() : m_f(NULL), m_nLeft(0), m_nBytes(0)
		{
			char sz[256];
			snprintf(sz, sizeof(sz), "%s/soundlog.txt", nolf2_cwd());
			FILE* f = fopen(sz, "r");
			if (!f)
				return;
			int nSeconds = 60;
			if (fscanf(f, "%d", &nSeconds) != 1)
				nSeconds = 60;
			fclose(f);
			snprintf(sz, sizeof(sz), "%s/sounddump.wav", nolf2_cwd());
			m_f = fopen(sz, "wb");
			m_nLeft = nSeconds * RATE / BLOCK;
			Header();
		}
		void Write(const short* p)
		{
			if (!m_f)
				return;
			fwrite(p, 4, BLOCK, m_f);
			m_nBytes += BLOCK * 4;
			--m_nLeft;
			if (m_nLeft % 94 == 0)	// once a second the header tells the length
			{
				fseek(m_f, 0, SEEK_SET);
				Header();
				fseek(m_f, 0, SEEK_END);
				fflush(m_f);
			}
			if (m_nLeft <= 0)
			{
				fclose(m_f);
				m_f = NULL;
			}
		}
	private:
		void Header()
		{
			if (!m_f)
				return;
			const DWORD a[11] = { 0x46464952, 36 + m_nBytes, 0x45564157, 0x20746d66, 16, 0x00020001, RATE, RATE * 4, 0x00100004, 0x61746164, m_nBytes };
			fwrite(a, 1, 44, m_f);
		}
		FILE* m_f;
		int m_nLeft;
		DWORD m_nBytes;
	};

	int MixThread(SceSize, void*)
	{
		static float s_aMix[BLOCK * 2] __attribute__((aligned(16)));
		static short s_aOut[2][BLOCK * 2] __attribute__((aligned(64)));
		const int nPort = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, BLOCK, RATE, SCE_AUDIO_OUT_MODE_STEREO);
		if (nPort < 0)
			nolf2_log("sound: sceAudioOutOpenPort: 0x%08x", (unsigned)nPort);
		else
		{
			int aVolume[2] = { SCE_AUDIO_OUT_MAX_VOL, SCE_AUDIO_OUT_MAX_VOL };
			sceAudioOutSetVolume(nPort, (SceAudioOutChannelFlag)(SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH), aVolume);
		}
		Dump cDump;
		int nMostPlaying = 0, nPeak = 0;
		unsigned nClipped = 0, nLate = 0, nBlocks = 0;
		uint64_t nBusy = 0, nWorst = 0;
		for (int nTurn = 0;; nTurn ^= 1)
		{
			const uint64_t nStart = sceKernelGetProcessTimeWide();
			memset(s_aMix, 0, sizeof(s_aMix));
			int nPlaying = 0;
			for (int i = 0; i < MAX_VOICES; ++i)
				if (g_apVoices[i])
				{
					Lock cLock(g_Mutex);
					Buffer* p = g_apVoices[i];	// it may have gone meanwhile
					if (p && p->m_bPlaying)
						nPlaying += p->Mix(s_aMix);
				}
			if (g_pfnNolf2Music)
				g_pfnNolf2Music(s_aMix, BLOCK);
			short* pOut = s_aOut[nTurn];
			const float fMaster = g_fMaster * 32767.0f;
			for (int i = 0; i < BLOCK * 2; ++i)
			{
				int n = (int)(s_aMix[i] * fMaster);
				if (n > 32767)
					n = 32767, ++nClipped;
				else if (n < -32768)
					n = -32768, ++nClipped;
				if (abs(n) > nPeak)
					nPeak = abs(n);
				pOut[i] = (short)n;
			}
			const uint64_t nTook = sceKernelGetProcessTimeWide() - nStart;
			nBusy += nTook;
			nWorst = nTook > nWorst ? nTook : nWorst;
			nLate += nTook > BLOCK * 1000000ull / RATE;
			nMostPlaying = nPlaying > nMostPlaying ? nPlaying : nMostPlaying;
			cDump.Write(pOut);
			if (++nBlocks == 10 * RATE / BLOCK)
			{
				nolf2_log("sound: 10 s, up to %d voices heard, peak %d, %u samples clipped, mix %u us a block (worst %u of %u), %u late",
					nMostPlaying, nPeak, nClipped, (unsigned)(nBusy / nBlocks), (unsigned)nWorst, BLOCK * 1000000u / RATE, nLate);
				nMostPlaying = nPeak = 0;
				nClipped = nLate = nBlocks = 0;
				nBusy = nWorst = 0;
			}
			if (nPort < 0 || sceAudioOutOutput(nPort, pOut) < 0)
				sceKernelDelayThread(BLOCK * 1000000 / RATE);
		}
		return 0;
	}

	class DirectSound : public IDirectSound8
	{
	public:
		DirectSound() : m_nRefs(1) {}
		STDMETHOD(QueryInterface)(REFIID, void** ppv) { *ppv = NULL; return E_NOINTERFACE; }
		STDMETHOD_(ULONG, AddRef)() { return ++m_nRefs; }
		STDMETHOD_(ULONG, Release)()
		{
			const ULONG n = --m_nRefs;
			if (!n)
				delete this;
			return n;
		}
		STDMETHOD(CreateSoundBuffer)(LPCDSBUFFERDESC pDesc, LPDIRECTSOUNDBUFFER* ppBuffer, LPUNKNOWN)
		{
			*ppBuffer = NULL;
			if (!(pDesc->dwFlags & DSBCAPS_PRIMARYBUFFER))
			{
				const WAVEFORMATEX* p = pDesc->lpwfxFormat;
				if (!p || !pDesc->dwBufferBytes)
					return DSERR_INVALIDPARAM;
				if (p->wFormatTag != WAVE_FORMAT_PCM || p->nChannels < 1 || p->nChannels > 2 || (p->wBitsPerSample != 8 && p->wBitsPerSample != 16)
					|| !p->nSamplesPerSec)
					return DSERR_BADFORMAT;
			}
			Buffer* p = new Buffer(*pDesc);
			if (!p->m_bPrimary && p->m_nSlot < 0)
			{
				nolf2_log("sound: no voice for a buffer of %u bytes", (unsigned)pDesc->dwBufferBytes);
				p->Release();
				return DSERR_OUTOFMEMORY;
			}
			*ppBuffer = p;
			return DS_OK;
		}
		STDMETHOD(GetCaps)(LPDSCAPS p)
		{
			// A card that mixes everything by itself, in the system's memory
			// (streaming buffers: the driver then keeps no sound "on board")
			p->dwFlags = 0;
			p->dwMaxHwMixingStaticBuffers = p->dwMaxHwMixingStreamingBuffers = p->dwMaxHw3DAllBuffers = 64;
			return DS_OK;
		}
		STDMETHOD(SetCooperativeLevel)(HWND, DWORD) { return DS_OK; }
		STDMETHOD(Initialize)(const GUID*) { return DS_OK; }
	private:
		std::atomic<ULONG> m_nRefs;
	};
}

bool nolf2_late_sound(void* pBuffer, const WAVEFORMATEX* pFormat, const void* pSrc, size_t nSrc, size_t nDst)
{
	Buffer* p = static_cast<Buffer*>(static_cast<IDirectSoundBuffer*>(pBuffer));
	if (nDst > p->m_nBytes || p->m_nLate >= 0 || !p->Own())
		return false;
	const int n = nolf2_late_start(p, pFormat, pSrc, nSrc, p->m_pData, nDst);
	Lock cLock(g_Mutex);
	p->m_nLate = n;
	return n >= 0;
}

bool nolf2_sound_lend(void* pBuffer, const void* pSrc, size_t nBytes)
{
	Buffer* p = static_cast<Buffer*>(static_cast<IDirectSoundBuffer*>(pBuffer));
	// (a buffer may be longer than its sound; 16-bit samples at an odd address
	// can't be read in place)
	if (p->m_bPrimary || p->m_pData || p->m_nLate >= 0 || nBytes < p->m_nBytes || (p->m_nBits == 16 && ((uintptr_t)pSrc & 1)))
		return false;
	Lock cLock(g_Mutex);
	p->m_nLate = nolf2_late_find(pSrc);
	p->m_pData = (BYTE*)pSrc;
	p->m_bLent = true;
	return true;
}

void nolf2_sound_hold(void* pBuffer, bool bHold)
{
	Lock cLock(g_Mutex);
	static_cast<Buffer*>(static_cast<IDirectSoundBuffer*>(pBuffer))->m_bHeld = bHold;
}

void nolf2_sound_take_back(const void* pBlock)
{
	if (!pBlock)
		return;
	const size_t nBlock = malloc_usable_size(const_cast<void*>(pBlock));
	Lock cLock(g_Mutex);
	for (Buffer* p : g_apVoices)
		if (p && p->m_bLent && p->m_pData >= (const BYTE*)pBlock && p->m_pData < (const BYTE*)pBlock + nBlock)
		{
			p->m_pData = NULL;
			p->m_bLent = false;
			p->m_nLate = -1;
			p->m_bPlaying = false;
		}
}

bool nolf2_mixer_start(void)
{
	static bool s_bStarted;
	if (!s_bStarted)
	{
		sceKernelCreateLwMutex(&g_Mutex, "nolf2 sound", SCE_KERNEL_MUTEX_ATTR_RECURSIVE, 0, NULL);
		const SceUID n = sceKernelCreateThread("nolf2_sound", MixThread, 0x40, 64 * 1024, 0, nolf2_spare_core(), NULL);
		const int nStart = n >= 0 ? sceKernelStartThread(n, 0, NULL) : n;
		nolf2_log("sound: mixer thread 0x%08x, core mask 0x%x", (unsigned)nStart, nolf2_spare_core());
		if (nStart < 0)
			return false;
		s_bStarted = true;
		nolf2_late_init();
		nolf2_read_init();
	}
	return true;
}

HRESULT CoCreateInstance(REFGUID clsid, LPUNKNOWN, DWORD, REFIID riid, LPVOID* ppv)
{
	*ppv = NULL;
	if (!(clsid == CLSID_DirectSound8))
		return nolf2_dmusic_create(clsid, riid, ppv);
	if (!nolf2_mixer_start())
		return DSERR_NODRIVER;
	*ppv = static_cast<IDirectSound8*>(new DirectSound);
	return S_OK;
}
