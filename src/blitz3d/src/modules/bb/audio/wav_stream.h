#ifndef BB_AUDIO_WAV_STREAM_H
#define BB_AUDIO_WAV_STREAM_H

#include "stream.h"
#include <vector>

class WAVAudioStream : public AudioStream{
	std::streamoff data_end;
	unsigned int format,block_align;
	std::vector<unsigned char> block;

	size_t blockFrames( size_t bytes );
	void decodeBlock( size_t bytes,short *out );
public:
	WAVAudioStream( int buf_size);
	bool readHeader();

	void seek( long pos );
	long pos();
	size_t decode();

	double toSeconds( long pos );
};


#endif
