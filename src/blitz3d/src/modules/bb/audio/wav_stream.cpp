
#include "wav_stream.h"
#include <string.h>
#include <bb/blitz/app.h>

static const unsigned int wave_pcm=1,wave_ms_adpcm=2,wave_ima_adpcm=0x11;

static const int ima_index[16]={ -1,-1,-1,-1,2,4,6,8,-1,-1,-1,-1,2,4,6,8 };
static const int ima_step[89]={
	7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,
	130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,
	1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,
	5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,
	27086,29794,32767 };
static const int ms_adapt[16]={ 230,230,230,230,307,409,512,614,768,614,512,409,307,230,230,230 };
static const int ms_coef1[7]={ 256,512,0,192,240,460,392 };
static const int ms_coef2[7]={ 0,-256,0,64,0,-208,-232 };

static int clamp16( int v ){
	return v<-32768 ? -32768 : v>32767 ? 32767 : v;
}

static short le16s( const unsigned char *p ){
	return (short)(p[0]|(p[1]<<8));
}

static short imaNibble( int &pred,int &index,int nibble ){
	int step=ima_step[index];
	int diff=step>>3;
	if( nibble&4 ) diff+=step;
	if( nibble&2 ) diff+=step>>1;
	if( nibble&1 ) diff+=step>>2;
	pred=clamp16( nibble&8 ? pred-diff : pred+diff );
	index+=ima_index[nibble];
	index=index<0 ? 0 : index>88 ? 88 : index;
	return (short)pred;
}

struct MSChannel{
	int coef1,coef2,delta,s1,s2;
};

static short msNibble( MSChannel &c,int nibble ){
	int pred=(c.s1*c.coef1+c.s2*c.coef2)/256+(nibble&8 ? nibble-16 : nibble)*c.delta;
	c.s2=c.s1;
	c.s1=clamp16( pred );
	c.delta=(ms_adapt[nibble]*c.delta)>>8;
	if( c.delta<16 ) c.delta=16;
	if( c.delta>0x7fffffff/768 ) c.delta=0x7fffffff/768;
	return (short)c.s1;
}

WAVAudioStream::WAVAudioStream( int buf_size):AudioStream( buf_size),data_end(0),format(0),block_align(0){
}

size_t WAVAudioStream::blockFrames( size_t bytes ){
	size_t ch=channels;
	if( format==wave_ima_adpcm ) return bytes<4*ch ? 0 : 1+(bytes-4*ch)/(4*ch)*8;
	return bytes<7*ch ? 0 : (bytes-6*ch)*2/ch;
}

void WAVAudioStream::decodeBlock( size_t bytes,short *out ){
	const unsigned char *p=block.data();
	unsigned int ch=channels;
	size_t frames=blockFrames( bytes );
	if( format==wave_ima_adpcm ){
		int pred[2],index[2];
		for( unsigned int c=0;c<ch;c++ ){
			pred[c]=le16s( p+c*4 );
			index[c]=p[c*4+2]>88 ? 88 : p[c*4+2];
			out[c]=(short)pred[c];
		}
		p+=4*ch;
		for( size_t frame=1;frame<frames;frame+=8 ){
			for( unsigned int c=0;c<ch;c++ ){
				short *o=out+frame*ch+c;
				for( int k=0;k<8;k+=2 ){
					o[k*ch]=imaNibble( pred[c],index[c],*p&15 );
					o[(k+1)*ch]=imaNibble( pred[c],index[c],*p>>4 );
					p++;
				}
			}
		}
		return;
	}
	MSChannel state[2];
	for( unsigned int c=0;c<ch;c++ ){
		if( p[c]>6 ){
			memset( out,0,frames*ch*sizeof(short) );
			return;
		}
		state[c].coef1=ms_coef1[p[c]];
		state[c].coef2=ms_coef2[p[c]];
		state[c].delta=le16s( p+ch+c*2 );
		state[c].s1=le16s( p+ch*3+c*2 );
		state[c].s2=le16s( p+ch*5+c*2 );
		out[c]=(short)state[c].s2;
		out[ch+c]=(short)state[c].s1;
	}
	p+=7*ch;
	out+=2*ch;
	for( size_t n=(frames-2)*ch/2;n>0;n--,p++ ){
		*out++=msNibble( state[0],*p>>4 );
		*out++=msNibble( state[ch-1],*p&15 );
	}
}

bool WAVAudioStream::readHeader(){
	read( buf, 4 );
	if( buf[0]!='R' || buf[1]!='I' || buf[2]!='F' || buf[3]!='F' ){
		LOGD( "%s","missing RIFF" );
		return false;
	}

	read( buf, 4 );

	read( buf, 4 );
	if( buf[0]!='W' || buf[1]!='A' || buf[2]!='V' || buf[3]!='E' ){
		LOGD( "%s","missing WAVE" );
		return false;
	}

	read( buf,4 );
	if( buf[0]!='f' || buf[1]!='m' || buf[2]!='t' || buf[3]!=' ' ){
		LOGD( "%s","missing 'fmt '" );
		return false;
	}

	read( buf,4 );
	unsigned int fmt_len=buf[0]|(buf[1]<<8)|(buf[2]<<16)|((unsigned int)buf[3]<<24);

	read( buf,2 );
	format=buf[0]|(buf[1]<<8);
	if( format!=wave_pcm && format!=wave_ms_adpcm && format!=wave_ima_adpcm ){
		LOGD( "unsupported format type %i %i",buf[0],buf[1] );
		return false;
	}

	read( buf,2 );
	channels  = buf[1]<<8;
	channels |= buf[0];

	read( buf,4 );
	frequency  = buf[3]<<24;
	frequency |= buf[2]<<16;
	frequency |= buf[1]<<8;
	frequency |= buf[0];

	read( buf,4 );

	read( buf,2 );
	block_align=buf[0]|(buf[1]<<8);

	read( buf,2 );
	bits  = buf[1]<<8;
	bits |= buf[0];

	// The OpenAL path only has 8/16-bit mono/stereo formats; reject anything else here
	// so LoadSound returns 0 instead of PlaySound raising a runtime error later.
	if( format==wave_pcm ){
		if( (channels!=1 && channels!=2) || (bits!=8 && bits!=16) ){
			LOGD( "unsupported PCM layout %u channels %u bits",channels,bits );
			return false;
		}
	}else{
		if( (channels!=1 && channels!=2) || bits!=4 || !blockFrames( block_align ) ){
			LOGD( "unsupported ADPCM layout %u channels %u bits %u block",channels,bits,block_align );
			return false;
		}
		bits=16;
	}

	if( fmt_len>16 ) in.seekg( fmt_len-16,std::ios_base::cur );

	for( int guard=0;;guard++ ){
		if( read( buf,4 )<4 || guard>=64 ){
			LOGD( "%s","missing 'data'" );
			return false;
		}
		bool is_data = buf[0]=='d' && buf[1]=='a' && buf[2]=='t' && buf[3]=='a';
		read( buf,4 );
		unsigned int size=buf[0]|(buf[1]<<8)|(buf[2]<<16)|((unsigned int)buf[3]<<24);
		if( is_data ){
			data_end=(std::streamoff)in.tellg()+(std::streamoff)size;
			if( format==wave_pcm ){
				if( bits>=8 ) samples=size/(bits/8);
				break;
			}
			samples=(unsigned int)((size/block_align*blockFrames( block_align )+blockFrames( size%block_align ))*channels);
			block.resize( block_align );
			size_t decoded=blockFrames( block_align )*channels*sizeof(short);
			if( decoded>(size_t)buf_size ){
				delete[] buf;
				buf=new unsigned char[decoded];
				buf_size=(int)decoded;
			}
			break;
		}
		if( size&1 ) size++;
		in.seekg( size,std::ios_base::cur );
	}

	return true;
}

void WAVAudioStream::seek( long pos ){
	in.clear();
	in.seekg( pos,std::ios_base::beg );
}

long WAVAudioStream::pos(){
	return in.tellg();
}

size_t WAVAudioStream::decode(){
	std::streamoff p=in.tellg();
	if( p<0 || p>=data_end ) return 0;
	if( format==wave_pcm ){
		size_t n=buf_size;
		if( data_end-p<(std::streamoff)n ) n=(size_t)(data_end-p);
		return read( buf,n );
	}
	size_t out=0;
	while( p<data_end ){
		size_t n=block_align;
		if( data_end-p<(std::streamoff)n ) n=(size_t)(data_end-p);
		size_t frames=blockFrames( n );
		if( !frames || out+frames*channels*sizeof(short)>(size_t)buf_size ) break;
		n=read( block.data(),n );
		frames=blockFrames( n );
		if( !frames ) break;
		decodeBlock( n,(short*)(buf+out) );
		out+=frames*channels*sizeof(short);
		p+=n;
	}
	return out;
}

double WAVAudioStream::toSeconds( long pos ){
	long off=pos-(long)start;
	if( off<0 ) off=0;
	if( format!=wave_pcm ){
		if( !frequency ) return 0;
		return off/block_align*(double)blockFrames( block_align )/(double)frequency;
	}
	unsigned int bytes_per_frame=channels*(bits/8);
	if( !bytes_per_frame || !frequency ) return 0;
	return off/(double)bytes_per_frame/(double)frequency;
}
