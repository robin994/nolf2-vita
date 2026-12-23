// ----------------------------------------------------------------
//  lithtech (c) 2000
// ----------------------------------------------------------------

#include "bdefs.h"
#include "wave.h"
#include "sysstreamsim.h"
#ifdef NOLF2SRC_VITA
#include <map>
#include <string>
#include "genltstream.h"
#include "nolf2_read.h"
#endif

static const uint32 s_tagRIFF = mmioFOURCC('R', 'I', 'F', 'F');
static const uint32 s_tagFMT  = mmioFOURCC('f', 'm', 't', ' ');
static const uint32 s_tagDATA = mmioFOURCC('d', 'a', 't', 'a');
static const uint32 s_tagFACT = mmioFOURCC( 'f', 'a', 'c', 't' );
static const uint32 s_tagLIST = mmioFOURCC( 'L', 'I', 'S', 'T' );
static const uint32 s_tagINFO = mmioFOURCC( 'i', 'n', 'f', 'o' );
static const uint32 s_tagWAVE = mmioFOURCC( 'W', 'A', 'V', 'E' );
static const uint32 s_tagICMT = mmioFOURCC( 'i', 'c', 'm', 't' );
static const uint32 s_tagLITH = mmioFOURCC( 'l', 'i', 't', 'h' );
static const uint32 s_tagCUE  = mmioFOURCC( 'c', 'u', 'e', ' ' );
static const uint32 s_tagADTL = mmioFOURCC( 'a', 'd', 't', 'l' );
static const uint32 s_tagLTXT = mmioFOURCC( 'l', 't', 'x', 't' );

static LTBOOL ReadChunk( ILTStream &inStream, uint32 dwType, uint32 dwLength, uint32 dwForm, CWaveHeader &waveHeader )
{
	uint32 dwEnd;

	// Get end of chunk
	dwEnd = inStream.GetPos( ) + dwLength;
	// Must end on even word boundary.
	if( dwEnd & 1 )
		dwEnd++;
	// Don't go past file length.
	if( dwEnd > inStream.GetLen( ))
		dwEnd = inStream.GetLen( );

	// Look through WAVE form chunks.
	switch( dwType )
	{
		case s_tagFMT:
		{
			if( dwForm == s_tagWAVE )
			{
				uint32 nSizeToRead = sizeof(waveHeader.m_WaveFormat);
				if( dwLength < nSizeToRead )
					nSizeToRead = dwLength;
				inStream.Read( &waveHeader.m_WaveFormat, nSizeToRead );
			}
			
			break;
		}

		case s_tagDATA:
		{
			uint32 dwSamplesPerBlock;

			if( dwForm == s_tagWAVE )
			{
				waveHeader.m_dwDataPos = inStream.GetPos();
				waveHeader.m_dwDataSize = dwLength;

				// Calculate the default ADPCM samples value.
				if( waveHeader.m_WaveFormat.wFormatTag == WAVE_FORMAT_IMA_ADPCM )
				{
					dwSamplesPerBlock = 4 << ( waveHeader.m_WaveFormat.nChannels / 2 );
					dwSamplesPerBlock = 1 + ( waveHeader.m_WaveFormat.nBlockAlign - dwSamplesPerBlock ) * 8 / dwSamplesPerBlock;
					waveHeader.m_dwSamples = (( waveHeader.m_dwDataSize + waveHeader.m_WaveFormat.nBlockAlign - 1 ) / 
						waveHeader.m_WaveFormat.nBlockAlign ) * dwSamplesPerBlock;
				}
				else
				{
					waveHeader.m_dwSamples = 0;
				}
			}

			break;
		}

		case s_tagFACT:
		{
			if( dwForm == s_tagWAVE )
			{
				// Look for ADPCM extra data.
				if( waveHeader.m_WaveFormat.wFormatTag == WAVE_FORMAT_IMA_ADPCM )
				{
					inStream.Read( &waveHeader.m_dwSamples, sizeof( uint32 ));
				}
			}

			break;
		}
		
		case s_tagLITH:
		{
			if( dwForm == s_tagINFO )
			{
				uint32 nSizeToRead = sizeof( WAVEHEADER_lith );
				if( dwLength < nSizeToRead )
					nSizeToRead = dwLength;
				inStream.Read( &waveHeader.m_lith, nSizeToRead );
			}
			
			break;
		}
		
		case s_tagCUE:
		{
			uint32 dwNumCuePoints, nSizeToRead, dwNewLength;
			WAVEHEADER_cuepoint cuePoint;

			// Read number of cue points.
			inStream.Read( &dwNumCuePoints, sizeof( uint32 ));
			dwNewLength = dwLength - sizeof( uint32 );

			if( dwNumCuePoints > 0 )
			{
				nSizeToRead = sizeof( WAVEHEADER_cuepoint );
				if( dwLength < dwNewLength )
					nSizeToRead = dwNewLength;
				inStream.Read( &cuePoint, nSizeToRead );
				dwNewLength -= nSizeToRead;

				// Make sure the cue point is for the 'data' chunk.
				if( cuePoint.m_fccChunk == s_tagDATA )
				{
					waveHeader.m_CuePoint.m_bValid = LTTRUE;
					waveHeader.m_CuePoint.m_dwName = cuePoint.m_dwName;
					waveHeader.m_CuePoint.m_dwPosition = cuePoint.m_dwPosition;
				}
			}
			
			break;
		}
		
		case s_tagLTXT:
		{
			if( dwForm == s_tagADTL )
			{
				uint32 nSizeToRead;
				WAVEHEADER_ltxt ltxt;

				nSizeToRead = sizeof( WAVEHEADER_ltxt );
				if( dwLength < nSizeToRead )
					nSizeToRead = dwLength;
				inStream.Read( &ltxt, nSizeToRead );

				if( waveHeader.m_CuePoint.m_bValid && ltxt.m_dwName == waveHeader.m_CuePoint.m_dwName )
				{
					waveHeader.m_CuePoint.m_dwLength = ltxt.m_dwSampleLength;
				}
			}
			
			break;
		}
		
		case s_tagRIFF:
		case s_tagLIST:
		{
			uint32 dwForm;

			inStream.Read( &dwForm, sizeof( uint32 ));

			// Run through the tags.
			while( inStream.GetPos( ) < dwEnd )
			{
				uint32 dwLength;
				uint32 dwType;

				inStream.Read( &dwType, sizeof( uint32 ));
				inStream.Read( &dwLength, sizeof( uint32 ));
				if( !ReadChunk( inStream, dwType, dwLength, dwForm, waveHeader ))
					break;
			}

			break;
		}
	}

	// Read to end of chunk.
	inStream.SeekTo( dwEnd );

	return LTTRUE;
}


LTBOOL GetWaveInfo( ILTStream &inStream, CWaveHeader &waveHeader )
{
	uint32 dwType;
	uint32 dwTypeLength;

	inStream.SeekTo( 0 );
	memset( &waveHeader, 0, sizeof( CWaveHeader ));

	// Read the file.
	while( inStream.GetPos( ) < inStream.GetLen( ))
	{
		if( inStream.Read( &dwType, sizeof( uint32 )) != LT_OK )
			break;
		if( inStream.Read( &dwTypeLength, sizeof( uint32 )) != LT_OK )
			break;
		if( !ReadChunk( inStream, dwType, dwTypeLength, 0, waveHeader ))
			break;
	}

	if( waveHeader.m_WaveFormat.wFormatTag == WAVE_FORMAT_PCM ||
		waveHeader.m_WaveFormat.wFormatTag == WAVE_FORMAT_IMA_ADPCM ||
		waveHeader.m_WaveFormat.wFormatTag == WAVE_FORMAT_MPEGLAYER3 )
		return LTTRUE;

	return LTFALSE;
}

 
#ifdef NOLF2SRC_VITA
// Vita: the archive's window reads 64 KB for the chunk headers at the start of
// a file and 64 KB more for those after its samples, which most of the game's
// MP3s have. This stream reads a few KB at both ends, and answers as
// RezFileStream does.
namespace
{
	class CWaveEnds : public CGenLTStream
	{
	public:
		CWaveEnds( const CWavePlace &place ) : m_Place( place ), m_nAt( 0 ) { m_aEnd[0].n = m_aEnd[1].n = 0; }

		void Release() {}
		LTRESULT ErrorStatus() { return LT_OK; }
		LTRESULT SeekTo( uint32 offset ) { m_nAt = offset; return LT_OK; }
		LTRESULT GetPos( uint32 *pos ) { *pos = m_nAt; return LT_OK; }
		LTRESULT GetLen( uint32 *len ) { *len = m_Place.m_nSize; return LT_OK; }
		LTRESULT Write( const void*, uint32 ) { return LT_ERROR; }

		LTRESULT Read( void *pData, uint32 size )
		{
			if( !size )
				return LT_OK;
			const uint32 nLeft = m_nAt < m_Place.m_nSize ? m_Place.m_nSize - m_nAt : 0, n = size < nLeft ? size : nLeft;
			const uint32 nAt = m_nAt;
			m_nAt += n;
			if( n == size && n <= END && Get( nAt, n, (uint8*)pData ))
				return LT_OK;
			if( n == size && n > END && nolf2_read( m_Place.m_sFile, m_Place.m_nPos + nAt, n, pData ))
				return LT_OK;
			memset( pData, 0, size );
			return LT_ERROR;
		}

	private:
		enum { END = 2048 };
		struct End { uint32 nPos, n; uint8 a[END * 2]; };

		// The start stays, the other end moves
		bool Get( uint32 nAt, uint32 n, uint8 *p )
		{
			for( int i = 0; i < 2; ++i )
			{
				End &e = m_aEnd[i];
				if( !e.n )
				{
					e.nPos = i ? nAt : 0;
					if( i && m_Place.m_nSize - nAt < END )
						e.nPos = m_Place.m_nSize > END ? m_Place.m_nSize - END : 0;
					e.n = m_Place.m_nSize - e.nPos < sizeof( e.a ) ? m_Place.m_nSize - e.nPos : sizeof( e.a );
					if( !nolf2_read( m_Place.m_sFile, m_Place.m_nPos + e.nPos, e.n, e.a ))
					{
						e.n = 0;
						return false;
					}
				}
				if( nAt >= e.nPos && nAt + n <= e.nPos + e.n )
				{
					memcpy( p, e.a + ( nAt - e.nPos ), n );
					return true;
				}
				if( i )
				{
					e.n = 0;
					--i;	// once more from where it is asked
					if( nAt + n > m_Place.m_nSize )
						return false;
				}
			}
			return false;
		}

		const CWavePlace &m_Place;
		uint32 m_nAt;
		End m_aEnd[2];
	};

	struct CKnownWave { CWaveHeader header; LTBOOL bGood; };
}

int GetWaveInfo( HLTFileTree *hTree, const char *pName, CWaveHeader &waveHeader, CWavePlace &place )
{
	if( !hTree || !df_GetRawInfo( hTree, pName, place.m_sFile, sizeof( place.m_sFile ), &place.m_nPos, &place.m_nSize ))
		return -1;

	// The server asks it to know how long a sound lasts, then the client to
	// play it, and again after it was thrown away
	static std::map< std::pair< uint32, std::string >, CKnownWave > s_Known;
	const std::pair< uint32, std::string > key( place.m_nPos, place.m_sFile );
	std::map< std::pair< uint32, std::string >, CKnownWave >::iterator it = s_Known.find( key );
	if( it == s_Known.end( ))
	{
		CKnownWave known;
		CWaveEnds stream( place );
		known.bGood = GetWaveInfo( stream, known.header );
		it = s_Known.insert( std::make_pair( key, known )).first;
	}
	waveHeader = it->second.header;
	return it->second.bGood;
}

#endif
inline void CopyChunk( SSBufStream &inStream, ILTStream &outStream, uint32 dwType, uint32 dwLength )
{
	outStream.Write( &dwType, sizeof( uint32 ));
	outStream.Write( &dwLength, sizeof( uint32 ));

	outStream.Write( &inStream.m_pData[inStream.ILTStream::GetPos( )], dwLength );
	inStream.SeekTo( inStream.ILTStream::GetPos( ) + dwLength );
}

static LTBOOL WriteChunk( SSBufStream &inStream, ILTStream &outStream, uint32 dwType, uint32 dwLength, uint32 dwForm, CWaveHeader &waveHeader )
{
	uint32 dwEnd;
	uint32 dwZero = 0;

	// Get end of chunk
	dwEnd = inStream.ILTStream::GetPos( ) + dwLength;
	// Must end on even word boundary.
	if( dwEnd & 1 )
		dwEnd++;
	// Don't go past file length.
	if( dwEnd > inStream.ILTStream::GetLen( ))
		dwEnd = inStream.ILTStream::GetLen( );

	switch( dwType )
	{
		case s_tagRIFF:
		case s_tagLIST:
		{
			uint32 dwTemp;

			outStream.Write( &dwType, sizeof( uint32 ));
			outStream.Write( &dwLength, sizeof( uint32 ));

			inStream.Read( &dwForm, sizeof( uint32 ));
			outStream.Write( &dwForm, sizeof( uint32 ));

			// Run through the tags.
			while( inStream.ILTStream::GetPos( ) < dwEnd )
			{
				uint32 dwLength;
				uint32 dwType;

				inStream.Read( &dwType, sizeof( uint32 ));
				inStream.Read( &dwLength, sizeof( uint32 ));
				
				if( !WriteChunk( inStream, outStream, dwType, dwLength, dwForm, waveHeader ))
					break;
			}

			// Write lith chunk in a list/info chunk
			outStream.Write(( void * )&s_tagLIST, sizeof( uint32 ));
			dwTemp = sizeof( s_tagINFO ) + sizeof( s_tagLITH ) + 4 + sizeof( WAVEHEADER_lith );
			outStream.Write(( void * )&dwTemp, sizeof( uint32 ));
			outStream.Write(( void * )&s_tagINFO, sizeof( uint32 ));
			outStream.Write(( void * )&s_tagLITH, sizeof( uint32 ));
			dwTemp = sizeof( WAVEHEADER_lith );
			outStream.Write(( void * )&dwTemp, sizeof( uint32 ));
			outStream.Write(( void * )&waveHeader.m_lith, dwTemp );

			break;
		}

		case s_tagFMT:
		{
			if( dwForm == s_tagWAVE )
			{
				outStream.Write( &dwType, sizeof( uint32 ));
				outStream.Write( &dwLength, sizeof( uint32 ));

				outStream.Write( &inStream.m_pData[inStream.ILTStream::GetPos( )], dwLength );
				inStream.SeekTo( inStream.ILTStream::GetPos( ) + dwLength );
			}
			else
				CopyChunk( inStream, outStream, dwType, dwLength );

			break;
		}

		case s_tagLITH:
		{
			if( dwForm == s_tagWAVE )
			{
				// Skip existing lith chunk.
				inStream.SeekTo( inStream.ILTStream::GetPos( ) + dwLength );
			}
			else
				CopyChunk( inStream, outStream, dwType, dwLength );
			
			break;
		}

		// Copy other chunks.
		default:
		{
			CopyChunk( inStream, outStream, dwType, dwLength );
		}
	}

	// Read to end of chunk.
	inStream.SeekTo( dwEnd );

	// Make sure we're on an even word boundary.
	if( outStream.GetPos( ) & 1 )
		outStream.Write( &dwZero, 1 );

	return LTTRUE;
}




LTBOOL WriteWave( SSBufStream &inStream, ILTStream &outStream, CWaveHeader &waveHeader )
{
	uint32 dwType;
	uint32 dwTypeLength;

	inStream.SeekTo( 0 );
	outStream.SeekTo( 0 );

	while( inStream.ILTStream::GetPos( ) < inStream.ILTStream::GetLen( ))
	{
		inStream.Read( &dwType, sizeof( uint32 ));
		inStream.Read( &dwTypeLength, sizeof( uint32 ));

		if( !WriteChunk( inStream, outStream, dwType, dwTypeLength, 0, waveHeader ))
			return LTFALSE;
	}

	// Adjust size.
	dwTypeLength = outStream.GetPos( ) - ( 2 * sizeof( uint32 ));
	outStream.SeekTo( sizeof( uint32 ));
	outStream.Write( &dwTypeLength, sizeof( uint32 ));

	return LTTRUE;
}
