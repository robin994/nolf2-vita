// A player for DirectMusic segments, as far as NOLF 2's use them: the game's
// 1542 segments are MP3 waves on performance channels, with tempos, time
// signatures and volume curves. No notes, styles or instruments.
//
// Nothing here knows the Vita or COM (dmusic_vita.cpp does), so that the same
// code plays the game's music on a PC in the tests.
//
// Time is the mixer's: 48 kHz frames since the performance began. A segment
// starts on an exact frame, and its waves, curves and end are placed from
// there by its tempos. A wave belongs to the performance, not to its segment:
// it sounds past the segment's end (the game's last 2.8 s more, typically).
#ifndef NOLF2_MUSIC_CORE_H
#define NOLF2_MUSIC_CORE_H

#include <stdint.h>
#include <stddef.h>

#include <memory>
#include <string>
#include <vector>

namespace nolf2_music
{
	enum { RATE = 48000, PPQN = 768 };

	// Where a wave's file is: a file by itself or a part of a .REZ
	struct File
	{
		File() : nPos(0), nSize(0) {}
		std::string sPath;
		uint32_t nPos, nSize;
	};

	struct Wave
	{
		std::string sName;		// as the segment refers to it
		File cFile;				// filled in by who loads the segment; no path: silent
		int nTime, nDuration;	// ticks
		int nVolume;			// hundredths of a decibel
		uint32_t nVariations;	// a bit for each variation it plays in
		unsigned nChannel;
	};

	struct Curve
	{
		int nTime, nDuration, nResetDuration;
		unsigned nChannel, nControl;	// 7: volume, 11: expression
		int nFrom, nTo, nReset, nShape;
		bool bReset;
	};

	struct Segment
	{
		struct Tempo { int nTime; double fBPM; };
		struct Signature { int nTime, nBeats, nBeat; };

		int nLength;	// ticks, repeats included
		std::vector<Tempo> aTempos;
		std::vector<Signature> aSignatures;
		std::vector<Wave> aWaves;		// by time
		std::vector<Curve> aCurves;		// by time

		double FrameAt(int nTick) const;
		int TickAt(double fFrame) const;
		// The first beat or measure at nTick or later; the end at most
		int Boundary(int nTick, bool bMeasure) const;
	};
	typedef std::shared_ptr<const Segment> SegmentPtr;

	// A .SGT file; false if it isn't one
	bool Parse(const uint8_t* p, size_t n, Segment& s);

	enum When { NOW, BEAT, MEASURE, SEGMENT_END };
	enum What { STARTED, ALMOST_ENDED, ENDED, ABORTED };
	struct Event { What eWhat; unsigned nId; void* pTag; };

	struct Voice;

	// Mix, Work, and everything else may be called each from a thread of its
	// own. Lock and Unlock (recursion not needed) are the platform's
	class Performance
	{
	public:
		Performance(void (*pfnLock)(), void (*pfnUnlock)());
		~Performance();	// with Mix and Work no longer called

		// Returns the playing segment's id
		unsigned Play(const SegmentPtr& pSegment, When eWhen, bool bSecondary, bool bInvalidate, int nStartTick, void* pTag);
		// nId 0: any; pSegment NULL: any. The waves stop too
		void Stop(unsigned nId, const Segment* pSegment, When eWhen);
		bool IsPlaying(unsigned nId, const Segment* pSegment);
		void SetVolume(int nHundredths);
		// The primary segment that plays now: its tag, or NULL
		void* Current();
		int64_t Now();
		bool NextEvent(Event& e);

		// Adds nFrames stereo frames; true if there are new events
		bool Mix(float* pOut, int nFrames);
		// Opens, reads and decodes ahead; true if there may be more to do
		bool Work();

		struct Stats { unsigned nLate, nStarved, nMissing; int nVoices; };
		Stats TakeStats();

	private:
		struct Playing;
		struct Channel;
		int64_t Resolve(When eWhen) const;
		void Notify(What eWhat, const Playing& p);
		void Begin(Playing& p, int64_t nUntil);
		void Invalidate(int64_t nFrame);
		void StartVoice(const Playing& p, const Wave& w, int64_t nFrame);
		void CutVoices(unsigned nId, int64_t nFrame, bool bLaterOnly);

		void (*m_pfnLock)();
		void (*m_pfnUnlock)();
		int64_t m_nNow;
		unsigned m_nNextId;
		float m_fVolume, m_fVolumeWas;
		std::vector<Playing> m_aPlaying;	// primary ones by start
		std::vector<Event> m_aEvents;
		size_t m_nEventRead;
		std::unique_ptr<Channel[]> m_aChannels;
		std::unique_ptr<Voice[]> m_aVoices;
		uint32_t m_nRandom;
		Stats m_Stats;

		Performance(const Performance&);
		Performance& operator=(const Performance&);
	};
}

#endif
