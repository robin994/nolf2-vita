
#include "bdefs.h"
#include "streamsim.h"



// ----------------------------------------------------------------------------- //
// Structures.
// ----------------------------------------------------------------------------- //

class SSFile : public CGenLTStream
{
public:
			
			SSFile() 
			{
				m_bError = LTFALSE; 
				m_pFile = LTNULL;
#ifdef NOLF2SRC_VITA
				// Vita: see BufferWrites
				m_bBuffered = LTFALSE;
				m_pBuf = LTNULL;
				m_nBufPos = m_nBufLen = m_nBufCap = 0;
#endif
			}
			
			~SSFile()
			{
#ifdef NOLF2SRC_VITA
				// Vita: the whole file goes out here (BufferWrites)
				if(m_pFile && m_nBufLen && fwrite(m_pBuf, 1, m_nBufLen, m_pFile) != m_nBufLen)
					dsi_ConsolePrint("SSFile: writing %u bytes failed", m_nBufLen);
				free(m_pBuf);
#endif
				if(m_pFile)
					fclose(m_pFile);
			}
	
#ifdef NOLF2SRC_VITA
	// Vita: a save goes back to patch an offset for each object, and newlib
	// writes its buffer to the card at every fseek: the save at a level's
	// start took over half a minute. A file opened for writing is put
	// together in memory and written once, when the stream is released.
	void	BufferWrites()
	{
		m_bBuffered = LTTRUE;
	}

	LTRESULT	BufferedWrite(const void *pData, uint32 size)
	{
		uint32 nEnd = m_nBufPos + size;
		if(nEnd > m_nBufCap)
		{
			uint32 nCap = m_nBufCap ? m_nBufCap : 64*1024;
			while(nCap < nEnd)
				nCap *= 2;
			uint8 *pNew = (uint8*)realloc(m_pBuf, nCap);
			if(!pNew)
			{
				m_bError = LTTRUE;
				return LT_ERROR;
			}
			m_pBuf = pNew;
			m_nBufCap = nCap;
		}
		// a seek past the end leaves zeros, as in a file
		if(m_nBufPos > m_nBufLen)
			memset(m_pBuf + m_nBufLen, 0, m_nBufPos - m_nBufLen);
		memcpy(m_pBuf + m_nBufPos, pData, size);
		m_nBufPos = nEnd;
		if(m_nBufLen < nEnd)
			m_nBufLen = nEnd;
		return LT_OK;
	}

#endif
	void	Release()
	{
		delete this;
	}

	LTRESULT	Read(void *pData, uint32 size)
	{
		size_t ret;

		if(!m_pFile)
			return LT_ERROR;

		if(size == 0)
		{
			return LT_OK;
		}
		else
		{
			ret = fread(pData, 1, size, m_pFile);
			if(ret == size)
			{
				return LT_OK;
			}
			else
			{
				memset(pData, 0, size);
				m_bError = TRUE;
				return LT_ERROR;
			}
		}
	}

	LTRESULT Write(const void *pData, uint32 size)
	{
		size_t ret;

		if(!m_pFile)
			return LT_ERROR;

		if(size == 0)
		{
			return LT_OK;
		}
		else
		{
#ifdef NOLF2SRC_VITA
			// Vita: into memory (BufferWrites)
			if(m_bBuffered)
				return BufferedWrite(pData, size);
#endif
			ret = fwrite(pData, 1, size, m_pFile);
			if(ret == size)
			{
				return LT_OK;
			}
			else
			{
				m_bError = TRUE;
				return LT_ERROR;
			}
		}
	}

	LTRESULT	ErrorStatus()
	{
		return m_bError ? LT_ERROR : LT_OK;
	}
	
	LTRESULT	SeekTo(uint32 offset)
	{
		if(!m_pFile)
			return LT_ERROR;

#ifdef NOLF2SRC_VITA
		// Vita: in memory (BufferWrites)
		if(m_bBuffered)
		{
			m_nBufPos = offset;
			return LT_OK;
		}
#endif
		if(fseek(m_pFile, offset, SEEK_SET) == 0)
		{
			return LT_OK;
		}
		else
		{
			return LT_ERROR;
		}
	}
	
	LTRESULT	GetPos(uint32 *offset)
	{
		long theOffset;

		if(!m_pFile)
		{
			*offset = 0;
			return LT_ERROR;
		}

#ifdef NOLF2SRC_VITA
		// Vita: in memory (BufferWrites)
		if(m_bBuffered)
		{
			*offset = m_nBufPos;
			return LT_OK;
		}
#endif
		theOffset = ftell(m_pFile);
		*offset = (unsigned long)theOffset;
		return (theOffset == -1) ? LT_ERROR : LT_OK;
	}
	
	LTRESULT	GetLen(uint32 *len)
	{
		long curPos;

		if(!m_pFile)
		{
			*len = 0;
			return LT_ERROR;
		}

#ifdef NOLF2SRC_VITA
		// Vita: in memory (BufferWrites)
		if(m_bBuffered)
		{
			*len = m_nBufLen;
			return LT_OK;
		}
#endif
		curPos = ftell(m_pFile);
		fseek(m_pFile, 0, SEEK_END);
		*len = (unsigned long)ftell(m_pFile);
		fseek(m_pFile, curPos, SEEK_SET);
		return LT_OK;
	}

	FILE	*m_pFile;
	LTBOOL	m_bError;
#ifdef NOLF2SRC_VITA
	// Vita: the file being written (BufferWrites)
	LTBOOL	m_bBuffered;
	uint8	*m_pBuf;
	uint32	m_nBufPos, m_nBufLen, m_nBufCap;
#endif
};


class SSMemStream : public CGenLTStream
{
// Overrides.
public:

				SSMemStream(uint32 cacheSize)
				{
					m_Buffer.SetCacheSize(cacheSize);
					m_Pos = 0;
					m_bError = LTFALSE;
				}

	LTRESULT	Read(void *pData, uint32 dataLen)
	{
		// Prevent an unneeded assertion...
		if(dataLen == 0)
			return LT_OK;

		if((m_Pos+dataLen) > m_Buffer.GetSize())
		{
			m_Pos = m_Buffer.GetSize();
			m_bError = TRUE;
			memset(pData, 0, dataLen);
			return LT_ERROR;
		}

		memcpy(pData, &m_Buffer[m_Pos], dataLen);
		m_Pos += dataLen;
		return LT_OK;
	}

	LTRESULT	Write(const void *pData, uint32 dataLen)
	{
		LTRESULT dResult;

		// Prevent an unneeded assertion...
		if(dataLen == 0)
			return LT_OK;

		dResult = Size(m_Pos+dataLen);
		if(dResult != LT_OK)
			return dResult;

		memcpy(&m_Buffer[m_Pos], pData, dataLen);
		m_Pos += dataLen;
		return LT_OK;
	}

	LTRESULT	ErrorStatus()
	{
		return m_bError ? LT_ERROR : LT_OK;
	}
	
	LTRESULT	SeekTo(uint32 offset)
	{
		if(offset > m_Buffer.GetSize())
			return LT_ERROR;

		m_Pos = offset;
		return LT_OK;
	}
	
	LTRESULT	GetPos(uint32 *offset)
	{
		*offset = m_Pos;
		return LT_OK;
	}
	
	LTRESULT	GetLen(uint32 *len)
	{
		*len = m_Buffer.GetSize();
		return LT_OK;
	}

	void			Release()
	{
		delete this;
	}

// Helpers.
public:

	LTRESULT			Size(uint32 size)
	{
		if(m_Buffer.GetSize() < size)
		{
			return m_Buffer.Fast_NiceSetSize(size) ? LT_OK : LT_ERROR;
		}
		else
		{
			return LT_OK;
		}
	}

	CMoArray<uint8>	m_Buffer;
	uint32			m_Pos;
	LTBOOL			m_bError;
};


class SSWinFileHandle : public CGenLTStream
{
public:
			
			SSWinFileHandle() 
			{
				m_bError = LTFALSE; 
				m_hFile = INVALID_HANDLE_VALUE;
			}
			
			~SSWinFileHandle()
			{
				if( m_hFile != INVALID_HANDLE_VALUE )
					CloseHandle( m_hFile );
			}
	
	void	Release()
	{
		delete this;
	}

	LTRESULT	Read(void *pData, uint32 size)
	{
		uint32 dwBytesRead;

		if( m_hFile == INVALID_HANDLE_VALUE )
			return LT_ERROR;

		if(size == 0)
		{
			return LT_OK;
		}
		else
		{
			if( ReadFile( m_hFile, pData, size, (unsigned long*)&dwBytesRead, LTNULL ) && dwBytesRead == size )
			{
				return LT_OK;
			}
			else
			{
				memset(pData, 0, size);
				m_bError = TRUE;
				return LT_ERROR;
			}
		}
	}

	LTRESULT Write( const void *pData, uint32 size )
	{
		uint32 dwBytesWritten;

		if( m_hFile == INVALID_HANDLE_VALUE )
			return LT_ERROR;

		if(size == 0)
		{
			return LT_OK;
		}
		else
		{
			if( WriteFile( m_hFile, pData, size, (unsigned long*)&dwBytesWritten, LTNULL ) && dwBytesWritten == size )
			{
				return LT_OK;
			}
			else
			{
				m_bError = TRUE;
				return LT_ERROR;
			}
		}
	}

	LTRESULT	ErrorStatus()
	{
		return m_bError ? LT_ERROR : LT_OK;
	}
	
	LTRESULT	SeekTo(uint32 offset)
	{
		if( m_hFile == INVALID_HANDLE_VALUE )
			return LT_ERROR;

		if( SetFilePointer( m_hFile, offset, 0, FILE_BEGIN ) != ( uint32 )-1 )
		{
			return LT_OK;
		}
		else
		{
			return LT_ERROR;
		}
	}
	
	LTRESULT	GetPos(uint32 *offset)
	{
		uint32 dwOffset;

		if( m_hFile == INVALID_HANDLE_VALUE )
		{
			*offset = 0;
			return LT_ERROR;
		}

		dwOffset = SetFilePointer( m_hFile, 0, 0, FILE_CURRENT );
		if( dwOffset == ( uint32 )-1 )
		{
			*offset = 0;
			return LT_ERROR;
		}

		*offset = dwOffset;
		return LT_OK;
	}
	
	LTRESULT	GetLen(uint32 *len)
	{
		uint32 dwSize;

		if( m_hFile == INVALID_HANDLE_VALUE )
		{
			*len = 0;
			return LT_ERROR;
		}

		dwSize = GetFileSize( m_hFile, LTNULL );
		if( dwSize == 0xFFFFFFFF )
		{
			*len = 0;
			return LT_ERROR;
		}

		*len = dwSize;
		return LT_OK;
	}

	HANDLE	m_hFile;
	LTBOOL	m_bError;
};


// ----------------------------------------------------------------------------- //
// Main interface functions.
// ----------------------------------------------------------------------------- //

ILTStream* streamsim_Open(const char *pFilename, const char *pAccess)
{
	FILE *fp;
	SSFile *pFile;

	fp = fopen(pFilename, pAccess);
	if(!fp)
		return 0;

	LT_MEM_TRACK_ALLOC(pFile = new SSFile,LT_MEM_TYPE_FILE);
#ifdef NOLF2SRC_VITA
	// Vita: see BufferWrites
	if(pFile && strcmp(pAccess, "wb") == 0)
		pFile->BufferWrites();
#endif
	if(pFile)
		pFile->m_pFile = fp;
#ifdef NOLF2SRC_MODERN
	// MODERN.md M-E12: the file was left open when the stream could not
	// be allocated
	else
		fclose(fp);
#endif
	
	return pFile;
}


ILTStream* streamsim_OpenMemStream(uint32 cacheSize)
{
	ILTStream* p;
	LT_MEM_TRACK_ALLOC(p = new SSMemStream(cacheSize),LT_MEM_TYPE_FILE);
	return p;
}


ILTStream* streamsim_MemStreamFromFile(char *pFilename)
{
	FILE *fp;
	SSMemStream *pRet;
	long len, amtRead;

	pRet = LTNULL;
	fp = fopen(pFilename, "rb");
	if(fp)
	{
		fseek(fp, 0, SEEK_END);
		len = ftell(fp);
		fseek(fp, 0, SEEK_SET);
	
		LT_MEM_TRACK_ALLOC(pRet = new SSMemStream(256),LT_MEM_TYPE_FILE);
		if(pRet->m_Buffer.SetSize(len))
		{
			amtRead = fread(pRet->m_Buffer.GetArray(), 1, len, fp);
			if(amtRead != len)
			{
				delete pRet;
				pRet = LTNULL;
			}
		}
		else
		{
			delete pRet;
			pRet = LTNULL;
		}
		
		fclose(fp);
	}

	return pRet;
}


ILTStream* streamsim_AbstractIOWrapper(CAbstractIO *pIO)
{
	ILTStream* p;
	LT_MEM_TRACK_ALLOC(p = new SSAbstractIOWrapper(pIO),LT_MEM_TYPE_FILE);
	return p;
}

ILTStream* streamsim_MemStreamFromBuffer( uint8 *pData, uint32 dwDataSize )
{
	SSBufStream *pRet;
	LT_MEM_TRACK_ALLOC(pRet = new SSBufStream( pData, dwDataSize ),LT_MEM_TYPE_FILE);
	return pRet;
}


ILTStream* streamsim_OpenWinFileHandle( const char *pszFilename, uint32 dwDesiredAccess )
{
	HANDLE hFile;
	SSWinFileHandle *pFile;

	hFile = CreateFile( pszFilename, dwDesiredAccess, FILE_SHARE_READ, LTNULL, OPEN_ALWAYS, 0, LTNULL );
	if( hFile == INVALID_HANDLE_VALUE )
		return LTNULL;

	LT_MEM_TRACK_ALLOC(pFile = new SSWinFileHandle ,LT_MEM_TYPE_FILE);
	if(pFile)
		pFile->m_hFile = hFile;
	
	return pFile;
}

