// winmm's RIFF reader (mmsystem.h) on the C library's files. One buffer per
// file; the driver reads through it (mmioGetInfo, mmioAdvance).

#include <mmsystem.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct nolf2_mmio
{
	FILE* f;
	long nBufferPos;	// the file's position of aBuffer[0]
	int nNext, nEnd;	// in aBuffer
	char aBuffer[16 * 1024];
};

static bool Fill(HMMIO h)
{
	h->nBufferPos += h->nEnd;
	h->nNext = h->nEnd = 0;
	const size_t n = fread(h->aBuffer, 1, sizeof(h->aBuffer), h->f);
	h->nEnd = (int)n;
	return n > 0;
}

extern "C" {

HMMIO mmioOpen(LPSTR pszName, LPMMIOINFO, DWORD)
{
	FILE* f = fopen(pszName, "rb");
	if (!f)
		return NULL;
	setvbuf(f, NULL, _IONBF, 0);
	HMMIO h = (HMMIO)malloc(sizeof(nolf2_mmio));
	if (!h)
	{
		fclose(f);
		return NULL;
	}
	h->f = f;
	h->nBufferPos = 0;
	h->nNext = h->nEnd = 0;
	return h;
}

MMRESULT mmioClose(HMMIO h, UINT)
{
	fclose(h->f);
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
	if (fseek(h->f, lOffset, SEEK_SET) != 0)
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
