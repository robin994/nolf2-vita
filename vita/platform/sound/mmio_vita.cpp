// winmm's RIFF reader (mmsystem.h). One buffer per file; the driver reads
// through it (mmioGetInfo, mmioAdvance). The files are the game's archives,
// opened by the game's thread for every sound that is streamed: they stay open,
// and are read by position, since several sounds may play from one.

#include <mmsystem.h>

#include "nolf2_read.h"

#include <psp2/io/fcntl.h>

#include <stdlib.h>
#include <string.h>

struct nolf2_mmio
{
	struct Archive* p;
	long nBufferPos;	// the file's position of aBuffer[0]
	int nNext, nEnd;	// in aBuffer
	char aBuffer[16 * 1024];
};

struct Archive
{
	char sName[260];
	int fd, nUsers;
};
static Archive g_aArchives[4];

static Archive* Open(const char* pszName)
{
	Archive* pFree = NULL;
	if (strlen(pszName) >= sizeof(pFree->sName))
		return NULL;
	for (Archive& a : g_aArchives)
	{
		if (a.sName[0] && !strcmp(a.sName, pszName))
		{
			++a.nUsers;
			return &a;
		}
		if (!a.nUsers && (!pFree || !a.sName[0]))
			pFree = &a;
	}
	const int fd = pFree ? nolf2_read_open(pszName) : -1;
	if (fd < 0)
		return NULL;
	if (pFree->sName[0])
		nolf2_read_close(pFree->fd);
	strcpy(pFree->sName, pszName);
	pFree->fd = fd;
	pFree->nUsers = 1;
	return pFree;
}

static bool Fill(HMMIO h)
{
	h->nBufferPos += h->nEnd;
	h->nNext = h->nEnd = 0;
	const int n = sceIoPread(h->p->fd, h->aBuffer, sizeof(h->aBuffer), h->nBufferPos);
	h->nEnd = n > 0 ? n : 0;
	return n > 0;
}

extern "C" {

HMMIO mmioOpen(LPSTR pszName, LPMMIOINFO, DWORD)
{
	Archive* p = Open(pszName);
	if (!p)
		return NULL;
	HMMIO h = (HMMIO)malloc(sizeof(nolf2_mmio));
	if (!h)
	{
		--p->nUsers;
		return NULL;
	}
	h->p = p;
	h->nBufferPos = 0;
	h->nNext = h->nEnd = 0;
	return h;
}

MMRESULT mmioClose(HMMIO h, UINT)
{
	--h->p->nUsers;
	free(h);
	return MMSYSERR_NOERROR;
}

LONG mmioSeek(HMMIO h, LONG lOffset, int iOrigin)
{
	if (iOrigin == SEEK_CUR)
		lOffset += h->nBufferPos + h->nNext;
	else if (iOrigin == SEEK_END)
		return -1;
	if (lOffset >= h->nBufferPos && lOffset <= h->nBufferPos + h->nEnd)
	{
		h->nNext = (int)(lOffset - h->nBufferPos);
		return lOffset;
	}
	if (lOffset < 0)
		return -1;
	h->nBufferPos = lOffset;
	h->nNext = h->nEnd = 0;
	return lOffset;
}

LONG mmioRead(HMMIO h, char* p, LONG n)
{
	LONG nDone = 0;
	while (nDone < n)
	{
		if (h->nNext == h->nEnd && !Fill(h))
			break;
		LONG k = h->nEnd - h->nNext;
		if (k > n - nDone)
			k = n - nDone;
		memcpy(p + nDone, h->aBuffer + h->nNext, k);
		h->nNext += k;
		nDone += k;
	}
	return nDone;
}

MMRESULT mmioDescend(HMMIO h, LPMMCKINFO p, const MMCKINFO* pParent, UINT fuDescend)
{
	const FOURCC nWanted = p->ckid;
	for (;;)
	{
		const DWORD nPos = h->nBufferPos + h->nNext;
		if (pParent && nPos >= pParent->dwDataOffset + pParent->cksize)
			return MMIOERR_CHUNKNOTFOUND;
		DWORD a[2];
		if (mmioRead(h, (char*)a, 8) != 8)
			return MMIOERR_CHUNKNOTFOUND;
		p->ckid = a[0];
		p->cksize = a[1];
		p->fccType = 0;
		p->dwFlags = 0;
		p->dwDataOffset = nPos + 8;
		if ((p->ckid == FOURCC_RIFF || p->ckid == FOURCC_LIST) && mmioRead(h, (char*)&p->fccType, 4) != 4)
			return MMIOERR_CHUNKNOTFOUND;
		if (!(fuDescend & MMIO_FINDCHUNK) || p->ckid == nWanted)
			return MMSYSERR_NOERROR;
		if (mmioAscend(h, p, 0) != MMSYSERR_NOERROR)
			return MMIOERR_CHUNKNOTFOUND;
	}
}

MMRESULT mmioAscend(HMMIO h, LPMMCKINFO p, UINT)
{
	return mmioSeek(h, p->dwDataOffset + ((p->cksize + 1) & ~1u), SEEK_SET) == -1 ? MMIOERR_CANNOTSEEK : MMSYSERR_NOERROR;
}

MMRESULT mmioGetInfo(HMMIO h, LPMMIOINFO p, UINT)
{
	p->dwFlags = 0;
	p->pchBuffer = h->aBuffer;
	p->pchNext = h->aBuffer + h->nNext;
	p->pchEndRead = h->aBuffer + h->nEnd;
	return MMSYSERR_NOERROR;
}

MMRESULT mmioSetInfo(HMMIO h, const MMIOINFO* p, UINT)
{
	h->nNext = (int)(p->pchNext - h->aBuffer);
	return MMSYSERR_NOERROR;
}

MMRESULT mmioAdvance(HMMIO h, LPMMIOINFO p, UINT)
{
	h->nNext = (int)(p->pchNext - h->aBuffer);
	Fill(h);	// at the end nothing: pchNext == pchEndRead tells the caller
	return mmioGetInfo(h, p, 0);
}

}
