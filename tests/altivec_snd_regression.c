/* The mixer adds up a sound the same with AltiVec as without (issue #28).
 * Actual S_PaintChannelFrom16 and S_PaintSamples_AltiVec. */
#include "../code/client/snd_mix.c"
#include <stdio.h>
#include <stdlib.h>

#define	NUM_CHUNKS	4

short			*sfxScratchBuffer;
sfx_t			*sfxScratchPointer;
int				sfxScratchIndex;
static qboolean	useAltiVec;

qboolean Com_UseAltiVec( void ) { return useAltiVec; }
void QDECL Com_Printf( const char *format, ... ) { (void)format; }
void QDECL Com_DPrintf( const char *format, ... ) { (void)format; }
void QDECL Com_Error( int level, const char *format, ... ) { (void)level; (void)format; exit( 1 ); }

int main( void ) {
	static const int				volumes[] = { 0, 1, 127, 128, 255 };
	static portable_samplepair_t	before[PAINTBUFFER_SIZE], plain[PAINTBUFFER_SIZE];
	static sndBuffer				chunks[NUM_CHUNKS];
	static sfx_t					sound;
	static channel_t				channel;
	int								i, j, test;

	srand( 1 );
	for ( i = 0 ; i < NUM_CHUNKS ; i++ ) {
		for ( j = 0 ; j < SND_CHUNK_SIZE ; j++ ) {
			chunks[i].sndChunk[j] = j % 64 == 0 ? -32768 : j % 64 == 1 ? 32767 : rand();
		}
		chunks[i].next = i + 1 < NUM_CHUNKS ? &chunks[i + 1] : NULL;
	}
	sound.soundData = chunks;

	for ( test = 0 ; test < 5000 ; test++ ) {
		const int	total = NUM_CHUNKS * SND_CHUNK_SIZE;
		const int	first = test % 7 ? rand() % total : total - 1 - test % 40;
		const int	paintTo = rand() % ( PAINTBUFFER_SIZE - 64 );
		int			count = test % 3 ? rand() % 64 : total - first;

		if ( count > total - first ) {
			count = total - first;
		}
		if ( count > PAINTBUFFER_SIZE - paintTo ) {
			count = PAINTBUFFER_SIZE - paintTo;
		}
		// 204 is s_volume's default, 0.8; 255 of it is too loud for 16 bits
		snd_vol = test % 2 ? 204 : rand() % 256;
		channel.leftvol = volumes[rand() % 5];
		channel.rightvol = volumes[rand() % 5];
		for ( i = 0 ; i < PAINTBUFFER_SIZE ; i++ ) {
			before[i].left = rand() % 0x1000000 - 0x800000;
			before[i].right = rand() % 0x1000000 - 0x800000;
		}

		memcpy( paintbuffer, before, sizeof( before ) );
		useAltiVec = qfalse;
		S_PaintChannelFrom16( &channel, &sound, count, first, paintTo );
		memcpy( plain, paintbuffer, sizeof( plain ) );

		memcpy( paintbuffer, before, sizeof( before ) );
		useAltiVec = qtrue;
		S_PaintChannelFrom16( &channel, &sound, count, first, paintTo );
		for ( i = 0 ; i < PAINTBUFFER_SIZE ; i++ ) {
			if ( paintbuffer[i].left != plain[i].left || paintbuffer[i].right != plain[i].right ) {
				fprintf( stderr, "AltiVec mixer: %i samples from %i to %i, volumes %i %i of %i: at %i, %i %i, not %i %i\n",
					count, first, paintTo, channel.leftvol, channel.rightvol, snd_vol,
					i, paintbuffer[i].left, paintbuffer[i].right, plain[i].left, plain[i].right );
				return 1;
			}
		}
	}

	puts( "AltiVec mixer regression passed" );
	return 0;
}
