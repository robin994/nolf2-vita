#include "music_core.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <atomic>

#define MINIMP3_ONLY_MP3
#include "minimp3.h"

namespace nolf2_music
{
	enum
	{
		MAX_VOICES = 24,
		MAX_CHANNELS = 32,		// the game's use 0 to 5
		RING = 16384,			// decoded frames a voice holds: 0.37 s at 44.1 kHz
		INPUT = 16384,			// bytes read at a time
		PRIME = RATE * 3 / 2,	// how long before its start a wave is opened
		ALMOST = RATE,			// DirectMusic's prepare time: 1 s
		LEAD = RATE / 20,		// "now" is this far: time to open the waves
		RAMP = RATE / 200		// a wave cut short fades in 5 ms
	};
	static const int64_t NEVER = INT64_MAX;

	// --- The files

	static uint32_t U32(const uint8_t* p) { uint32_t n; memcpy(&n, p, 4); return n; }
	static int I32(const uint8_t* p) { int32_t n; memcpy(&n, p, 4); return n; }
	static int I16(const uint8_t* p) { int16_t n; memcpy(&n, p, 2); return n; }
	static bool Is(const uint8_t* p, const char* sz) { return memcmp(p, sz, 4) == 0; }

	static void ParseSequence(const uint8_t* p, size_t n, Segment& s)
	{
		for (size_t i = 0; i + 8 <= n;)
		{
			const size_t nChunk = U32(p + i + 4);
			const uint8_t* q = p + i + 8;
			if (nChunk > n - i - 8)
				return;
			if (Is(p + i, "curl") && nChunk > 4)
			{
				const size_t nItem = U32(q);
				for (size_t k = 4; nItem >= 28 && k + nItem <= nChunk; k += nItem)
				{
					const uint8_t* r = q + k;
					if (r[24] != 4)	// DMUS_CURVET_CCCURVE
						continue;
					const Curve c = { I32(r), I32(r + 4), I32(r + 8), U32(r + 12), r[26], I16(r + 18), I16(r + 20), I16(r + 22), r[25], (r[27] & 1) != 0 };
					s.aCurves.push_back(c);
				}
			}
			i += 8 + nChunk;
		}
	}

	static bool ParseChunks(const uint8_t* p, size_t n, Segment& s, unsigned& nChannel, int& nPartVolume, int nDepth)
	{
		for (size_t i = 0; i + 8 <= n;)
		{
			const size_t nChunk = U32(p + i + 4);
			const uint8_t* id = p + i;
			const uint8_t* q = id + 8;
			if (nChunk > n - i - 8)
				return false;
			if (Is(id, "RIFF") || Is(id, "LIST"))
			{
				if (nChunk < 4 || nDepth > 12 || !ParseChunks(q + 4, nChunk - 4, s, nChannel, nPartVolume, nDepth + 1))
					return false;
			}
			else if (Is(id, "segh") && nChunk >= 12)
				s.nLength = I32(q + 4) * (I32(q) + 1);
			else if (Is(id, "tetr") && nChunk >= 4)
			{
				const size_t nItem = U32(q);
				for (size_t k = 4; nItem >= 16 && k + nItem <= nChunk; k += nItem)
				{
					Segment::Tempo t = { I32(q + k), 0 };
					memcpy(&t.fBPM, q + k + 8, 8);
					if (t.fBPM > 1 && t.fBPM < 1000)
						s.aTempos.push_back(t);
				}
			}
			else if ((Is(id, "tims") || Is(id, "TIMS")) && nChunk >= 4)
			{
				const size_t nItem = U32(q);
				for (size_t k = 4; nItem >= 8 && k + nItem <= nChunk; k += nItem)
				{
					const Segment::Signature t = { I32(q + k), q[k + 4], q[k + 5] };
					if (t.nBeats && t.nBeat)
						s.aSignatures.push_back(t);
				}
			}
			else if (Is(id, "seqt"))
				ParseSequence(q, nChunk, s);
			else if (Is(id, "waph") && nChunk >= 12)
			{
				nPartVolume = I32(q);
				nChannel = U32(q + 8);
			}
			else if (Is(id, "waih") && nChunk >= 48)
			{
				Wave w;	// the times are music time: no segment is in "reference time"
				int64_t nTime, nDuration;
				memcpy(&nTime, q + 16, 8);
				memcpy(&nDuration, q + 40, 8);
				w.nVolume = I32(q) + nPartVolume;
				w.nVariations = U32(q + 8);
				w.nTime = (int)nTime;
				w.nDuration = (int)nDuration;
				w.nChannel = nChannel;
				s.aWaves.push_back(w);
			}
			else if (Is(id, "file") && !s.aWaves.empty() && s.aWaves.back().sName.empty())
				for (size_t k = 0; k + 2 <= nChunk && q[k]; k += 2)
					s.aWaves.back().sName += (char)q[k];
			i += 8 + nChunk + (nChunk & 1);
		}
		return true;
	}

	template <class T> static bool Earlier(const T& a, const T& b) { return a.nTime < b.nTime; }

	bool Parse(const uint8_t* p, size_t n, Segment& s)
	{
		s = Segment();
		s.nLength = 0;
		if (n < 12 || !Is(p, "RIFF") || !Is(p + 8, "DMSG"))
			return false;
		unsigned nChannel = 0;
		int nPartVolume = 0;
		if (!ParseChunks(p, n, s, nChannel, nPartVolume, 0) || s.nLength <= 0)
			return false;
		std::stable_sort(s.aTempos.begin(), s.aTempos.end(), Earlier<Segment::Tempo>);
		std::stable_sort(s.aSignatures.begin(), s.aSignatures.end(), Earlier<Segment::Signature>);
		std::stable_sort(s.aWaves.begin(), s.aWaves.end(), Earlier<Wave>);
		std::stable_sort(s.aCurves.begin(), s.aCurves.end(), Earlier<Curve>);
		return true;
	}

	// --- A segment's time

	double Segment::FrameAt(int nTick) const
	{
		double fFrame = 0, fPerTick = 60.0 * RATE / PPQN / (aTempos.empty() ? 120.0 : aTempos[0].fBPM);
		int nAt = 0;
		for (size_t i = 0; i < aTempos.size() && aTempos[i].nTime < nTick; ++i)
		{
			if (aTempos[i].nTime > nAt)
			{
				fFrame += (aTempos[i].nTime - nAt) * fPerTick;
				nAt = aTempos[i].nTime;
			}
			fPerTick = 60.0 * RATE / PPQN / aTempos[i].fBPM;
		}
		return fFrame + (nTick - nAt) * fPerTick;
	}

	int Segment::TickAt(double fFrame) const
	{
		int a = 0, b = nLength;	// the first tick at fFrame or later
		while (a < b)
		{
			const int m = a + (b - a) / 2;
			if (FrameAt(m) < fFrame)
				a = m + 1;
			else
				b = m;
		}
		return a;
	}

	int Segment::Boundary(int nTick, bool bMeasure) const
	{
		int nFrom = 0, nStep = bMeasure ? PPQN * 4 : PPQN;
		for (size_t i = 0; i < aSignatures.size() && aSignatures[i].nTime <= nTick; ++i)
		{
			const Signature& t = aSignatures[i];
			nFrom = t.nTime;
			nStep = PPQN * 4 / t.nBeat * (bMeasure ? t.nBeats : 1);
		}
		const int64_t n = nFrom + ((int64_t)nTick - nFrom + nStep - 1) / nStep * nStep;
		return n < nLength ? (int)n : nLength;
	}

	// --- A channel's volume

	struct Performance::Channel
	{
		struct Control
		{
			float fFrom, fTo, fReset;	// 0 to 127
			int64_t nBegin, nEnd, nResetEnd;
			int nShape;
			bool bReset;

			float At(int64_t nFrame) const
			{
				if (nFrame >= nEnd)
					return fTo;
				if (nFrame <= nBegin)
					return nShape == 1 ? fTo : fFrom;
				float x = (float)((double)(nFrame - nBegin) / (double)(nEnd - nBegin));
				switch (nShape)	// DMUS_CURVES_*
				{
				case 1: x = 1; break;					// instant
				case 2: x = x * x * x * x; break;		// exponential
				case 3: x = sqrtf(x); break;			// logarithmic
				case 4: x = 0.5f - 0.5f * cosf(x * 3.14159265f); break;
				}
				return fFrom + (fTo - fFrom) * x;
			}
			void Set(float f) { fFrom = fTo = f; nBegin = nEnd = nResetEnd = 0; bReset = false; nShape = 0; fReset = f; }
		};
		Control cVolume, cExpression;

		float GainAt(int64_t nFrame) const	// 40 log10(value / 127) each
		{
			const float f = cVolume.At(nFrame) * cExpression.At(nFrame) * (1.0f / (127.0f * 127.0f));
			return f * f;
		}
	};

	// --- A wave that sounds. The mixer owns it, but for the file and the
	// decoder, which are Work's

	struct Voice
	{
		enum State { FREE, OPENING, READY, DYING };
		std::atomic<int> eState;
		std::atomic<bool> bEnd;
		std::atomic<uint32_t> nWritten, nRead;	// frames, at the file's rate
		unsigned nId, nChannel;
		float fGain, fGainWas;
		bool bHeard;
		int64_t nStart, nStop;
		uint32_t nOwed;		// output frames that passed before it was ready
		double fPos;		// past nRead
		std::vector<short> aRing;	// stereo
		File cFile;
		// Work's
		FILE* f;
		int nRate, nChannels;
		bool bMP3;
		uint32_t nLeft;
		std::vector<uint8_t> aInput;
		size_t nInput, nInputRead;
		mp3dec_t cDecoder;

		bool Open();
		bool Decode();
		void Refill();
		void Put(const short* p, int nFrames);
	};

	bool Voice::Open()
	{
		aRing.resize(RING * 2);
		aInput.resize(INPUT * 2);
		nInput = nInputRead = 0;
		if (cFile.sPath.empty() || !(f = fopen(cFile.sPath.c_str(), "rb")))
			return false;
		setvbuf(f, NULL, _IONBF, 0);	// 16 KB at a time as it is
		if (fseek(f, cFile.nPos, SEEK_SET))
			return false;
		nLeft = cFile.nSize;
		Refill();
		const uint8_t* p = aInput.data();
		if (nInput < 12 || !Is(p, "RIFF") || !Is(p + 8, "WAVE"))
			return false;
		bool bFormat = false;
		for (size_t i = 12; i + 8 <= nInput;)
		{
			const uint32_t nChunk = U32(p + i + 4);
			if (Is(p + i, "fmt ") && i + 24 <= nInput)
			{
				const int nTag = (uint16_t)I16(p + i + 8);
				nChannels = I16(p + i + 10);
				nRate = I32(p + i + 12);
				bMP3 = nTag == 0x55;
				bFormat = nRate > 0 && nRate <= 48000 && nChannels >= 1 && nChannels <= 2 && (bMP3 || (nTag == 1 && I16(p + i + 22) == 16));
			}
			else if (Is(p + i, "data"))
			{
				const size_t nHere = nInput - i - 8;
				nInputRead = i + 8;
				if (nChunk <= nHere)
				{
					nInput = nInputRead + nChunk;
					nLeft = 0;
				}
				else if (nLeft > nChunk - nHere)
					nLeft = nChunk - nHere;
				mp3dec_init(&cDecoder);
				return bFormat;
			}
			if (nChunk > INPUT)
				return false;
			i += 8 + nChunk + (nChunk & 1);
		}
		return false;
	}

	void Voice::Refill()
	{
		if (!nLeft || nInput - nInputRead >= INPUT / 2)
			return;
		memmove(aInput.data(), aInput.data() + nInputRead, nInput - nInputRead);
		nInput -= nInputRead;
		nInputRead = 0;
		const size_t nWant = std::min<size_t>(nLeft, INPUT);
		const size_t nGot = fread(aInput.data() + nInput, 1, nWant, f);
		nInput += nGot;
		nLeft = nGot == nWant ? nLeft - (uint32_t)nGot : 0;
	}

	void Voice::Put(const short* p, int nFrames)
	{
		uint32_t nAt = nWritten.load(std::memory_order_relaxed);
		for (int i = 0; i < nFrames; ++i, ++nAt)
		{
			short* q = &aRing[(nAt % RING) * 2];
			q[0] = p[i * nChannels];
			q[1] = p[i * nChannels + nChannels - 1];
		}
		nWritten.store(nAt, std::memory_order_release);
	}

	// One piece; false if the ring is full or the file is over
	bool Voice::Decode()
	{
		if (bEnd || nWritten.load(std::memory_order_relaxed) - nRead.load(std::memory_order_acquire) > RING - 1152 * 2)
			return false;
		Refill();
		const size_t nHave = nInput - nInputRead;
		if (!bMP3)
		{
			const int nFrames = (int)std::min<size_t>(nHave / (2 * nChannels), 1152);
			short aPCM[1152 * 2];
			memcpy(aPCM, &aInput[nInputRead], nFrames * 2 * nChannels);
			Put(aPCM, nFrames);
			nInputRead += nFrames * 2 * nChannels;
			if (!nFrames)
				bEnd = true;
			return nFrames != 0;
		}
		mp3dec_frame_info_t cInfo;
		mp3d_sample_t aPCM[MINIMP3_MAX_SAMPLES_PER_FRAME];
		const int nFrames = nHave ? mp3dec_decode_frame(&cDecoder, &aInput[nInputRead], (int)nHave, aPCM, &cInfo) : 0;
		if (!nHave || !cInfo.frame_bytes)
		{
			bEnd = true;
			return false;
		}
		nInputRead += cInfo.frame_bytes;
		if (nFrames && cInfo.channels == nChannels)
			Put(aPCM, nFrames);
		return true;
	}

	bool Performance::Work()
	{
		bool bMore = false;
		for (int i = 0; i < MAX_VOICES; ++i)
		{
			Voice& v = m_aVoices[i];
			const int eState = v.eState.load(std::memory_order_acquire);
			if (eState == Voice::OPENING)
			{
				if (v.Open())
					for (int k = 0; k < 4; ++k)
						v.Decode();
				else
				{
					v.bEnd = true;
					++m_Stats.nMissing;
				}
				int eWas = Voice::OPENING;	// it may be dying meanwhile
				v.eState.compare_exchange_strong(eWas, Voice::READY);
				bMore = true;
			}
			else if (eState == Voice::READY)
				bMore |= v.Decode();
			else if (eState == Voice::DYING)
			{
				if (v.f)
					fclose(v.f);
				v.f = NULL;
				v.eState.store(Voice::FREE, std::memory_order_release);
			}
		}
		return bMore;
	}

	// --- The performance

	struct Performance::Playing
	{
		unsigned nId;
		void* pTag;
		SegmentPtr pSegment;
		bool bPrimary, bInvalidate, bBegun, bAlmost;
		int64_t nStart, nEnd, nCut;	// nCut: stopped or replaced there
		double fZero;				// the frame of the segment's tick 0
		size_t nWave, nCurve;		// next
		uint32_t nVariation;
	};

	namespace
	{
		struct Guard
		{
			explicit Guard(void (*pfnLock)(), void (*pfnUnlock)()) : m_pfn(pfnUnlock) { pfnLock(); }
			~Guard() { m_pfn(); }
			void (*m_pfn)();
		};
	}
#define LOCKED const Guard cGuard(m_pfnLock, m_pfnUnlock)

	Performance::Performance(void (*pfnLock)(), void (*pfnUnlock)())
		: m_pfnLock(pfnLock), m_pfnUnlock(pfnUnlock), m_nNow(0), m_nNextId(1), m_fVolume(1), m_fVolumeWas(1), m_nEventRead(0),
		m_aChannels(new Channel[MAX_CHANNELS]), m_aVoices(new Voice[MAX_VOICES]), m_nRandom(1)
	{
		memset(&m_Stats, 0, sizeof(m_Stats));
		for (int i = 0; i < MAX_CHANNELS; ++i)
		{
			m_aChannels[i].cVolume.Set(100);	// MIDI's default
			m_aChannels[i].cExpression.Set(127);
		}
		for (int i = 0; i < MAX_VOICES; ++i)
		{
			m_aVoices[i].eState = Voice::FREE;
			m_aVoices[i].f = NULL;
		}
		m_aPlaying.reserve(32);
		m_aEvents.reserve(64);
	}

	Performance::~Performance()
	{
		for (int i = 0; i < MAX_VOICES; ++i)
			if (m_aVoices[i].f)
				fclose(m_aVoices[i].f);
	}

	int64_t Performance::Resolve(When eWhen) const
	{
		const int64_t nNow = m_nNow + LEAD;
		if (eWhen == NOW)
			return nNow;
		// The primary segments follow each other: the first with a boundary
		int64_t nLast = nNow;
		for (size_t i = 0; i < m_aPlaying.size(); ++i)
		{
			const Playing& p = m_aPlaying[i];
			if (!p.bPrimary || p.nStart >= p.nCut)
				continue;
			const int64_t nEnd = std::min(p.nEnd, p.nCut);
			if (eWhen == SEGMENT_END)
			{
				nLast = std::max(nLast, nEnd);
				continue;
			}
			if (nEnd < nNow)
				continue;
			if (p.nStart >= nNow)
				return p.nStart;
			const int nTick = p.pSegment->Boundary(p.pSegment->TickAt((double)nNow - p.fZero), eWhen == MEASURE);
			const int64_t n = (int64_t)(p.fZero + p.pSegment->FrameAt(nTick) + 0.5);
			if (n <= nEnd)
				return n;
		}
		return nLast;
	}

	unsigned Performance::Play(const SegmentPtr& pSegment, When eWhen, bool bSecondary, bool bInvalidate, int nStartTick, void* pTag)
	{
		LOCKED;
		Playing p;
		p.nId = m_nNextId++;
		p.pTag = pTag;
		p.pSegment = pSegment;
		p.bPrimary = !bSecondary;
		p.bInvalidate = bInvalidate;
		p.bBegun = p.bAlmost = false;
		p.nStart = Resolve(eWhen);
		p.fZero = (double)p.nStart - pSegment->FrameAt(nStartTick);
		p.nEnd = (int64_t)(p.fZero + pSegment->FrameAt(pSegment->nLength) + 0.5);
		p.nCut = NEVER;
		p.nWave = p.nCurve = 0;
		while (p.nWave < pSegment->aWaves.size() && pSegment->aWaves[p.nWave].nTime < nStartTick)
			++p.nWave;
		while (p.nCurve < pSegment->aCurves.size() && pSegment->aCurves[p.nCurve].nTime < nStartTick)
			++p.nCurve;
		m_nRandom = m_nRandom * 1103515245 + 12345;
		p.nVariation = (m_nRandom >> 16) & 31;
		if (p.bPrimary)	// one at a time: it takes the place of what plays or waits
			for (size_t i = 0; i < m_aPlaying.size(); ++i)
			{
				Playing& q = m_aPlaying[i];
				if (q.bPrimary && q.nEnd > p.nStart && q.nCut > p.nStart)
				{
					q.nCut = p.nStart;
					CutVoices(q.nId, p.nStart, true);
				}
			}
		m_aPlaying.push_back(p);
		return p.nId;
	}

	void Performance::Stop(unsigned nId, const Segment* pSegment, When eWhen)
	{
		LOCKED;
		const int64_t nFrame = eWhen == NOW ? m_nNow : Resolve(eWhen);
		const bool bAll = !nId && !pSegment;
		for (size_t i = 0; i < m_aPlaying.size(); ++i)
		{
			Playing& p = m_aPlaying[i];
			if (bAll || p.nId == nId || (pSegment && p.pSegment.get() == pSegment))
			{
				p.nCut = std::min(p.nCut, nFrame);
				CutVoices(p.nId, nFrame, false);
			}
		}
		if (bAll)
		{
			CutVoices(0, nFrame, false);
			if (eWhen == NOW)
				Invalidate(nFrame);
		}
		else if (nId)	// its waves may outlive it
			CutVoices(nId, nFrame, false);
	}

	bool Performance::IsPlaying(unsigned nId, const Segment* pSegment)
	{
		LOCKED;
		for (size_t i = 0; i < m_aPlaying.size(); ++i)
			if ((nId && m_aPlaying[i].nId == nId) || (pSegment && m_aPlaying[i].pSegment.get() == pSegment))
				return true;
		return false;
	}

	void Performance::SetVolume(int nHundredths)
	{
		LOCKED;
		m_fVolume = nHundredths <= -9600 ? 0.0f : powf(10.0f, std::min(nHundredths, 2000) / 2000.0f);
	}

	void* Performance::Current()
	{
		LOCKED;
		for (size_t i = m_aPlaying.size(); i-- > 0;)
			if (m_aPlaying[i].bPrimary && m_aPlaying[i].bBegun)
				return m_aPlaying[i].pTag;
		return NULL;
	}

	int64_t Performance::Now()
	{
		LOCKED;
		return m_nNow;
	}

	bool Performance::NextEvent(Event& e)
	{
		LOCKED;
		if (m_nEventRead == m_aEvents.size())
			return false;
		e = m_aEvents[m_nEventRead++];
		if (m_nEventRead == m_aEvents.size())
		{
			m_aEvents.clear();
			m_nEventRead = 0;
		}
		return true;
	}

	Performance::Stats Performance::TakeStats()
	{
		LOCKED;
		const Stats s = m_Stats;
		memset(&m_Stats, 0, sizeof(m_Stats));
		return s;
	}

	void Performance::Notify(What eWhat, const Playing& p)
	{
		const Event e = { eWhat, p.nId, p.pTag };
		m_aEvents.push_back(e);
	}

	void Performance::CutVoices(unsigned nId, int64_t nFrame, bool bLaterOnly)
	{
		for (int i = 0; i < MAX_VOICES; ++i)
		{
			Voice& v = m_aVoices[i];
			const int eState = v.eState;
			if ((eState == Voice::OPENING || eState == Voice::READY) && (!nId || v.nId == nId) && (!bLaterOnly || v.nStart >= nFrame))
				v.nStop = std::min(v.nStop, nFrame);
		}
	}

	// DirectMusic's invalidation: a curve that says so goes to its reset value
	void Performance::Invalidate(int64_t nFrame)
	{
		for (int i = 0; i < MAX_CHANNELS; ++i)
		{
			Channel::Control* a[2] = { &m_aChannels[i].cVolume, &m_aChannels[i].cExpression };
			for (int k = 0; k < 2; ++k)
				if (a[k]->bReset && nFrame < a[k]->nResetEnd)
					a[k]->Set(a[k]->fReset);
		}
	}

	void Performance::StartVoice(const Playing& p, const Wave& w, int64_t nFrame)
	{
		if (!((w.nVariations >> p.nVariation) & 1) || w.nChannel >= MAX_CHANNELS)
			return;
		for (int i = 0; i < MAX_VOICES; ++i)
		{
			Voice& v = m_aVoices[i];
			if (v.eState.load(std::memory_order_acquire) != Voice::FREE)
				continue;
			v.bEnd = false;
			v.nWritten = v.nRead = 0;
			v.nId = p.nId;
			v.nChannel = w.nChannel;
			v.fGain = powf(10.0f, w.nVolume / 2000.0f);
			v.fGainWas = 0;
			v.bHeard = false;
			v.nStart = nFrame;
			v.nStop = w.nDuration > 0 ? (int64_t)(p.fZero + p.pSegment->FrameAt(w.nTime + w.nDuration)) : NEVER;
			v.nOwed = 0;
			v.fPos = 0;
			v.cFile = w.cFile;
			v.eState.store(Voice::OPENING, std::memory_order_release);
			return;
		}
		++m_Stats.nMissing;
	}

	void Performance::Begin(Playing& p, int64_t nUntil)
	{
		if (!p.bBegun)
		{
			p.bBegun = true;
			Notify(STARTED, p);
			if (p.bPrimary && p.bInvalidate)
				Invalidate(p.nStart);
		}
		for (; p.nCurve < p.pSegment->aCurves.size(); ++p.nCurve)
		{
			const Curve& c = p.pSegment->aCurves[p.nCurve];
			const int64_t nBegin = (int64_t)(p.fZero + p.pSegment->FrameAt(c.nTime));
			if (nBegin >= std::min(nUntil, p.nCut))
				break;
			if (c.nChannel >= MAX_CHANNELS || (c.nControl != 7 && c.nControl != 11))
				continue;
			Channel& ch = m_aChannels[c.nChannel];
			Channel::Control& k = c.nControl == 7 ? ch.cVolume : ch.cExpression;
			k.fFrom = (float)c.nFrom;
			k.fTo = (float)c.nTo;
			k.fReset = (float)c.nReset;
			k.nShape = c.nShape;
			k.nBegin = nBegin;
			k.nEnd = (int64_t)(p.fZero + p.pSegment->FrameAt(c.nTime + c.nDuration));
			k.nResetEnd = (int64_t)(p.fZero + p.pSegment->FrameAt(c.nTime + c.nDuration + c.nResetDuration));
			k.bReset = c.bReset;
		}
		if (!p.bAlmost && p.nEnd <= p.nCut && p.nEnd - ALMOST < nUntil)
		{
			p.bAlmost = true;
			Notify(ALMOST_ENDED, p);
		}
	}

	bool Performance::Mix(float* pOut, int nFrames)
	{
		LOCKED;
		const int64_t nUntil = m_nNow + nFrames;
		const size_t nEvents = m_aEvents.size();
		for (size_t i = 0; i < m_aPlaying.size();)
		{
			Playing& p = m_aPlaying[i];
			for (; p.nWave < p.pSegment->aWaves.size(); ++p.nWave)
			{
				const Wave& w = p.pSegment->aWaves[p.nWave];
				const int64_t nFrame = (int64_t)(p.fZero + p.pSegment->FrameAt(w.nTime) + 0.5);
				if (nFrame >= std::min(p.nCut, nUntil + PRIME))
					break;
				StartVoice(p, w, nFrame);
			}
			if (p.nStart < nUntil && p.nStart < p.nCut)
				Begin(p, nUntil);
			const bool bCut = p.nCut < p.nEnd;
			if (std::min(p.nCut, p.nEnd) < nUntil)
			{
				Notify(bCut ? ABORTED : ENDED, p);
				m_aPlaying.erase(m_aPlaying.begin() + i);
			}
			else
				++i;
		}

		int nHeard = 0;
		const float fVolumeStep = (m_fVolume - m_fVolumeWas) / nFrames;
		for (int i = 0; i < MAX_VOICES; ++i)
		{
			Voice& v = m_aVoices[i];
			const int eState = v.eState.load(std::memory_order_acquire);
			if (eState != Voice::OPENING && eState != Voice::READY)
				continue;
			if (v.nStop <= v.nStart || v.nStop + RAMP <= m_nNow)
			{
				v.eState.store(Voice::DYING, std::memory_order_release);
				continue;
			}
			if (v.nStart >= nUntil)
				continue;
			const int nFirst = (int)std::max<int64_t>(v.nStart - m_nNow, 0);
			if (eState == Voice::OPENING)
			{
				if (!v.nOwed)
					++m_Stats.nLate;
				v.nOwed += nFrames - nFirst;
				continue;
			}
			const double fStep = (double)v.nRate / RATE;
			const uint32_t nRead = v.nRead.load(std::memory_order_relaxed);
			const uint32_t nHave = v.nWritten.load(std::memory_order_acquire) - nRead;
			const bool bEnd = v.bEnd && v.nWritten.load(std::memory_order_acquire) - nRead == nHave;
			double fPos = v.fPos;
			if (v.nOwed)	// late: go where it should be
			{
				const double f = std::min(v.nOwed * fStep, (double)nHave - fPos);
				if (f > 0)
				{
					fPos += f;
					v.nOwed -= std::min<uint32_t>(v.nOwed, (uint32_t)(f / fStep + 0.5));
				}
			}
			const Channel& ch = m_aChannels[v.nChannel];
			const float fTo = v.fGain * ch.GainAt(nUntil);
			float fGain = v.bHeard ? v.fGainWas : v.fGain * ch.GainAt(m_nNow + nFirst);
			const float fGainStep = (fTo - fGain) / (nFrames - nFirst);
			float fMaster = m_fVolumeWas + fVolumeStep * nFirst;
			bool bOver = false;
			for (int k = nFirst; k < nFrames; ++k)
			{
				const uint32_t n = (uint32_t)fPos;
				if (n + 1 >= nHave)
				{
					if (bEnd)
						bOver = true;
					else
					{
						++m_Stats.nStarved;
						v.nOwed += nFrames - k;
					}
					break;
				}
				float f = fGain * fMaster * (1.0f / 32768.0f);
				const int64_t nPast = m_nNow + k - v.nStop;
				if (nPast >= 0)
				{
					if (nPast >= RAMP)
						break;
					f *= 1.0f - (float)nPast / RAMP;
				}
				const short* a = &v.aRing[((nRead + n) % RING) * 2];
				const short* b = &v.aRing[((nRead + n + 1) % RING) * 2];
				const float t = (float)(fPos - n);
				pOut[k * 2] += (a[0] + (b[0] - a[0]) * t) * f;
				pOut[k * 2 + 1] += (a[1] + (b[1] - a[1]) * t) * f;
				fPos += fStep;
				fGain += fGainStep;
				fMaster += fVolumeStep;
			}
			v.bHeard = true;
			v.fGainWas = fTo;
			++nHeard;
			const uint32_t nWhole = std::min((uint32_t)fPos, nHave);
			v.fPos = fPos - nWhole;
			v.nRead.store(nRead + nWhole, std::memory_order_release);
			if (bOver)
				v.eState.store(Voice::DYING, std::memory_order_release);
		}
		m_fVolumeWas = m_fVolume;
		m_Stats.nVoices = std::max(m_Stats.nVoices, nHeard);
		m_nNow = nUntil;
		return m_aEvents.size() != nEvents;
	}
}
