/* Bot chat equivalence harness (#253): the botlib chat files, and what the chat
 * code makes of a fixed corpus of chat lines.
 *
 * It includes one tree's real be_ai_chat.c, found through that tree's include
 * path, to read the loaded lists, and links its l_precomp.c, l_script.c,
 * l_memory.c, l_libvar.c, l_log.c and q_shared.c. botimport is a stub: files
 * come from the data directory, memory from the harness's zone and hunk, and
 * prints go to the console, which is printed line by line. Each loader's
 * structures follow strings of any length in one block, misaligned, so the
 * driver builds this without UBSan's alignment check.
 *
 * Each input is loaded by the function the engine loads it with, and every
 * list is printed: botfiles/syn.c (BotLoadSynonyms), rnd.c
 * (BotLoadRandomStrings), match.c (BotLoadMatchTemplates), rchat.c
 * (BotLoadReplyChat) and bots/<name>_t.c, the chat files a bot character
 * names, of which every chat "<name>" is loaded with BotLoadChatFile. Then
 * each line of the corpus (--corpus: one chat line per line, \xHH and \\
 * escapes, # comments) goes through that input's functions:
 *   syn.c    BotReplaceSynonyms in the game's synonym contexts, StringContains
 *            and StringContainsWord with a few needles;
 *   match.c  BotFindMatch in the game's two contexts, with every variable;
 *   rchat.c  with syn.c, rnd.c and match.c loaded too: the game's receive
 *            path (BotCheckConsoleMessages) and BotReplyChat, once with
 *            bot_testrchat, which prints every reply of the chosen reply
 *            chat, and once for the reply the bot would say;
 * and rnd.c draws each random string, a chat file (with syn.c and rnd.c)
 * expands every initial chat of each type with fixed variables.
 *
 * Choices are random: rand() is seeded from the input, the line and the step
 * before each call, so both builds draw alike, and the clock moves on 100 s
 * between calls, so no message is still "recently used". A message is a
 * 256-byte buffer, as the engine's are, with a zeroed tail to 4096 bytes:
 * retail's word search read past the terminator and its synonym replacement
 * wrote past the message. A line retail grew past 255 characters is printed
 * by its length and goes no further, since what retail did next depended on
 * what it overwrote. */
#include "be_ai_chat.c"
#include "real_content_harness.h"

botlib_import_t botimport;
botlib_globals_t botlibglobals;
#if REAL_CONTENT_BASELINE
int bot_developer;
#else
int botDeveloper;
#endif

static float rc_time = 1000.0f;
float AAS_Time( void ) { return rc_time; }
void EA_Command( int client, char *command ) { (void)client; (void)command; RC_Fatal( "EA_Command" ); }
void Com_Memset( void *dest, const int value, const size_t count ) { memset( dest, value, count ); }
void Com_Memcpy( void *dest, const void *source, const size_t count ) { memcpy( dest, source, count ); }
void QDECL Com_Printf( const char *format, ... ) { va_list args; va_start( args, format ); RC_ConsoleVPrintf( format, args ); va_end( args ); }
void QDECL Com_Error( int level, const char *format, ... ) { va_list args; va_start( args, format ); RC_VError( level, format, args ); va_end( args ); }

static void QDECL BotPrint( int type, char *format, ... ) {
	char text[16];
	va_list args;
	snprintf( text, sizeof( text ), "[%d] ", type );
	RC_ConsoleAppend( text );
	va_start( args, format );
	RC_ConsoleVPrintf( format, args );
	va_end( args );
}
static int ZoneAvailable( void ) { return 64 * 1024 * 1024; }
/* l_memory.c puts an unsigned long before each block; the stubs offset their
 * blocks so that what follows it is aligned for token_t's long double */
#define RC_BOT_PAD ( ( 16 - sizeof( unsigned long ) % 16 ) % 16 )
static void *BotZoneAlloc( int size ) { return (char *)RC_ZoneAlloc( size + RC_BOT_PAD ) + RC_BOT_PAD; }
static void BotZoneFree( void *pointer ) { RC_ZoneFree( (char *)pointer - RC_BOT_PAD ); }
static void *BotHunkAlloc( int size ) { return (char *)RC_HunkAlloc( size + RC_BOT_PAD ) + RC_BOT_PAD; }

/* ---- files: whole files from the data directory, a few open at a time */
#define RC_MAX_FILES 16
static struct { unsigned char *data; int length, position; } rc_files[RC_MAX_FILES + 1];

static int BotFOpenFile( const char *qpath, fileHandle_t *file, fsMode_t mode ) {
	void *data;
	int handle, length;
	*file = 0;
	if ( mode != FS_READ ) RC_Fatal( "FS_FOpenFile mode" );
	for ( handle = 1 ; handle <= RC_MAX_FILES && rc_files[handle].data ; handle++ ) {}
	if ( handle > RC_MAX_FILES ) RC_Fatal( "too many open files" );
	length = RC_ReadFile( qpath, &data );
	if ( length < 0 ) return -1;
	rc_files[handle].data = data;
	rc_files[handle].length = length;
	rc_files[handle].position = 0;
	*file = handle;
	return length;
}
static int BotRead( void *buffer, int length, fileHandle_t file ) {
	int available;
	if ( file < 1 || file > RC_MAX_FILES || !rc_files[file].data || length < 0 ) RC_Fatal( "FS_Read" );
	available = rc_files[file].length - rc_files[file].position;
	if ( length > available ) length = available;
	memcpy( buffer, rc_files[file].data + rc_files[file].position, length );
	rc_files[file].position += length;
	return length;
}
static void BotFCloseFile( fileHandle_t file ) {
	if ( file < 1 || file > RC_MAX_FILES || !rc_files[file].data ) RC_Fatal( "FS_FCloseFile" );
	RC_FreeFile( rc_files[file].data );
	rc_files[file].data = NULL;
}

/* ---- output: strings quoted, with \xHH for bytes outside printable ASCII */
static const char *Quote( const char *text ) {
	static char quoted[4][4096 * 4 + 3];
	static int next;
	char *out = quoted[next++ & 3], *p = out;
	*p++ = '"';
	for ( ; *text && p - out < (int)sizeof( quoted[0] ) - 6 ; text++ ) {
		unsigned char c = *text;
		if ( c < 0x20 || c >= 0x7f || c == '"' || c == '\\' ) p += sprintf( p, "\\x%02x", c );
		else *p++ = c;
	}
	*p++ = '"';
	*p = 0;
	return out;
}
static void HashString( rcHash_t *hash, const char *text ) { RC_HashBytes( hash, text, text ? strlen( text ) + 1 : 0 ); }

/* A result in a message buffer: the text, or the length retail grew it to. */
static void PrintMessage( const char *key, const char *buffer ) {
	if ( strlen( buffer ) >= MAX_MESSAGE_SIZE ) RC_Print( key, "past the message: length %d", (int)strlen( buffer ) );
	else RC_Print( key, "%s", Quote( buffer ) );
}

static void Seed( const char *step, int line ) {
	char text[512];
	rcHash_t hash;
	snprintf( text, sizeof( text ), "%s %s %d", rc_input, step, line );
	RC_HashInit( &hash );
	RC_HashBytes( &hash, text, strlen( text ) );
	srand( (unsigned int)( hash.value ^ ( hash.value >> 32 ) ) );
}

/* The console's lines since the last reset, quoted, then a reset. */
static const char *ConsoleLines( void ) {
	static char text[sizeof( rc_console ) * 4 + 64];
	char *line = rc_console, *end;
	int length = 0, count = 0;
	text[0] = 0;
	while ( *line ) {
		end = strchr( line, '\n' );
		if ( end ) *end = 0;
		length += snprintf( text + length, sizeof( text ) - length, " %s", Quote( line ) );
		count++;
		if ( !end ) break;
		line = end + 1;
	}
	RC_ConsoleReset();
	snprintf( text + length, sizeof( text ) - length, "%s", count ? "" : " none" );
	return text + 1;
}

static void PrintConsole( const char *format, ... ) {
	char name[200];
	va_list args;
	va_start( args, format );
	vsnprintf( name, sizeof( name ), format, args );
	va_end( args );
	RC_PrintConsole( name );
}

/* ---- the corpus */
#define RC_MAX_LINES 512
static char *rc_lines[RC_MAX_LINES];
static int rc_numLines;

static void LoadCorpus( const char *path ) {
	FILE *file = fopen( path, "rb" );
	char text[4096];
	if ( !file ) RC_Fatal( "cannot open the corpus" );
	while ( fgets( text, sizeof( text ), file ) ) {
		char line[MAX_MESSAGE_SIZE], *in = text;
		int length = 0;
		text[strcspn( text, "\r\n" )] = 0;
		if ( text[0] == '#' ) continue;
		while ( *in ) {
			int c = (unsigned char)*in++;
			if ( c == '\\' && *in == '\\' ) in++;
			else if ( c == '\\' && in[0] == 'x' && in[1] && in[2] ) {
				char hex[3] = { in[1], in[2], 0 };
				c = (int)strtol( hex, NULL, 16 );
				in += 3;
				if ( !c ) RC_Fatal( "a corpus line with \\x00" );
			}
			/* the engine's console messages hold 255 characters */
			if ( length == MAX_MESSAGE_SIZE - 1 ) RC_Fatal( "a corpus line longer than 255 characters" );
			line[length++] = (char)c;
		}
		line[length] = 0;
		if ( rc_numLines == RC_MAX_LINES ) RC_Fatal( "too many corpus lines" );
		rc_lines[rc_numLines] = malloc( length + 1 );
		if ( !rc_lines[rc_numLines] ) RC_Fatal( "out of memory" );
		memcpy( rc_lines[rc_numLines++], line, length + 1 );
	}
	fclose( file );
}

static char rc_buffer[4096];
static char *Message( const char *line ) {
	memset( rc_buffer, 0, sizeof( rc_buffer ) );
	strcpy( rc_buffer, line );
	return rc_buffer;
}

/* BotReplaceSynonyms with what the native game passes: the bytes left in its
 * 256-byte message (#294); retail took no size. */
static void ReplaceSynonyms( char *string, unsigned long int context, char *message ) {
#if REAL_CONTENT_BASELINE
	(void)message;
	BotReplaceSynonyms( string, context );
#else
	BotReplaceSynonyms( string, context, (int)( message + MAX_MESSAGE_SIZE - string ) );
#endif
}

/* the game's synonym contexts (BotSynonymContext): a game, and CTF on red */
#define RC_CONTEXT_GAME ( 1 | 2 | 1024 )
#define RC_CONTEXT_CTF ( RC_CONTEXT_GAME | 4 )
#define RC_CONTEXT_REPLY 16
/* match.h: the game's command match (BotMatchMessage) and reply chat contexts */
#define RC_MATCH_COMMAND ( 2 | 4 | 256 )
#define RC_MATCH_REPLY 128
#define RC_NETNAME 0
#define RC_MESSAGE 2
#define RC_ST_TEAM 32768

static const char *MatchText( int found, bot_match_t *match ) {
	static char text[8192];
	int length, i;
	length = snprintf( text, sizeof( text ), "%d", found );
	if ( !found ) return text;
	length += snprintf( text + length, sizeof( text ) - length, " type %d subtype %d", match->type, match->subtype );
	for ( i = 0 ; i < MAX_MATCHVARIABLES ; i++ ) {
		char value[MAX_MESSAGE_SIZE];
		/* the game reads offsets itself; a negative one is unset */
		if ( match->variables[i].offset < 0 ) continue;
		BotMatchVariable( match, i, value, sizeof( value ) );
		length += snprintf( text + length, sizeof( text ) - length, " %d@%d+%d:%s", i, match->variables[i].offset,
			match->variables[i].length, Quote( value ) );
	}
	return text;
}

/* ---- the loaded lists */
static void PrintSynonyms( void ) {
	bot_synonymlist_t *syn;
	bot_synonym_t *synonym;
	int i = 0;
	for ( syn = synonyms ; syn ; syn = syn->next, i++ ) {
		rcHash_t hash;
		int count = 0;
		RC_HashInit( &hash );
		for ( synonym = syn->firstsynonym ; synonym ; synonym = synonym->next, count++ ) {
			HashString( &hash, synonym->string );
			RC_HashFloat( &hash, synonym->weight );
		}
		RC_Print( RC_Key( "syn.%d", i ), "context %lu synonyms %d totalweight %.9g %s %016llx", syn->context, count,
			syn->totalweight, Quote( syn->firstsynonym ? syn->firstsynonym->string : "" ), (unsigned long long)hash.value );
	}
	RC_Print( RC_Key( "syn.lists" ), "%d", i );
}

static void PrintRandom( void ) {
	bot_randomlist_t *random;
	bot_randomstring_t *string;
	int i = 0;
	for ( random = randomstrings ; random ; random = random->next, i++ ) {
		rcHash_t hash;
		RC_HashInit( &hash );
		for ( string = random->firstrandomstring ; string ; string = string->next ) HashString( &hash, string->string );
		RC_Print( RC_Key( "rnd.%d", i ), "%s strings %d %016llx", Quote( random->string ), random->numstrings,
			(unsigned long long)hash.value );
	}
	RC_Print( RC_Key( "rnd.lists" ), "%d", i );
}

static void HashPieces( rcHash_t *hash, bot_matchpiece_t *piece ) {
	bot_matchstring_t *string;
	for ( ; piece ; piece = piece->next ) {
		RC_HashInt( hash, piece->type );
		RC_HashInt( hash, piece->variable );
		for ( string = piece->firststring ; string ; string = string->next ) HashString( hash, string->string );
		RC_HashInt( hash, -1 );
	}
}

static void PrintMatches( void ) {
	bot_matchtemplate_t *match;
	int i = 0;
	for ( match = matchtemplates ; match ; match = match->next, i++ ) {
		rcHash_t hash;
		RC_HashInit( &hash );
		HashPieces( &hash, match->first );
		RC_Print( RC_Key( "match.%d", i ), "context %lu type %d subtype %d %016llx", match->context, match->type,
			match->subtype, (unsigned long long)hash.value );
	}
	RC_Print( RC_Key( "match.templates" ), "%d", i );
}

static void HashMessages( rcHash_t *hash, bot_chatmessage_t *message ) {
	for ( ; message ; message = message->next ) {
		HashString( hash, message->chatmessage );
		RC_HashFloat( hash, message->time );
	}
}

static void PrintReplyChats( void ) {
	bot_replychat_t *rchat;
	bot_replychatkey_t *key;
	int i = 0;
	for ( rchat = replychats ; rchat ; rchat = rchat->next, i++ ) {
		rcHash_t hash;
		int keys = 0;
		RC_HashInit( &hash );
		for ( key = rchat->keys ; key ; key = key->next, keys++ ) {
			RC_HashInt( &hash, key->flags );
			HashString( &hash, key->string );
			HashPieces( &hash, key->match );
		}
		HashMessages( &hash, rchat->firstchatmessage );
		RC_Print( RC_Key( "rchat.%d", i ), "keys %d priority %.9g messages %d %016llx", keys, rchat->priority,
			rchat->numchatmessages, (unsigned long long)hash.value );
	}
	RC_Print( RC_Key( "rchat.chats" ), "%d", i );
}

/* ---- loading */
/* The file name the loaders take, relative to botfiles. */
static const char *Relative( const char *qpath ) {
	return !strncmp( qpath, "botfiles/", 9 ) ? qpath + 9 : qpath;
}

/* syn.c, rnd.c and match.c for the inputs that use them, if the data has them;
 * their own inputs print how they load. */
static void LoadSupport( int syn, int rnd, int match ) {
	char text[64] = "";
	if ( syn && RC_ReadFile( "botfiles/syn.c", NULL ) >= 0 ) synonyms = BotLoadSynonyms( "syn.c" );
	if ( rnd && RC_ReadFile( "botfiles/rnd.c", NULL ) >= 0 ) randomstrings = BotLoadRandomStrings( "rnd.c" );
	if ( match && RC_ReadFile( "botfiles/match.c", NULL ) >= 0 ) matchtemplates = BotLoadMatchTemplates( "match.c" );
	if ( syn ) strcat( text, synonyms ? " syn 1" : " syn 0" );
	if ( rnd ) strcat( text, randomstrings ? " rnd 1" : " rnd 0" );
	if ( match ) strcat( text, matchtemplates ? " match 1" : " match 0" );
	RC_Print( RC_Key( "support" ), "%s", text + 1 );
	RC_ConsoleReset();
}

static int NewChatState( void ) {
	int handle = BotAllocChatState();
	if ( !handle ) RC_Fatal( "no chat state" );
	BotSetChatName( handle, "Synth", 1 );
	BotSetChatGender( handle, CHAT_GENDERMALE );
	return handle;
}

/* ---- the corpus through each input's functions */
static const char *rc_needles[] = { "sarge", "Sarge", "rl", "leader", "the", "i'm", "" };

static void RunSynonyms( void ) {
	static const struct { const char *name; unsigned long int context; } contexts[] = {
		{ "game", RC_CONTEXT_GAME }, { "ctf", RC_CONTEXT_CTF }, { "all", 0xffffffffUL } };
	int n, c, i;
	for ( n = 0 ; n < rc_numLines ; n++ ) {
		char text[1024];
		int length = 0;
		for ( c = 0 ; c < 3 ; c++ ) {
			char *message = Message( rc_lines[n] );
			ReplaceSynonyms( message, contexts[c].context, message );
			PrintMessage( RC_Key( "%d.syn.%s", n, contexts[c].name ), message );
		}
		for ( i = 0 ; i < (int)( sizeof( rc_needles ) / sizeof( rc_needles[0] ) ) ; i++ ) {
			char *message = Message( rc_lines[n] ), *word;
			int caseSensitive;
			for ( caseSensitive = 0 ; caseSensitive < 2 ; caseSensitive++ ) {
				word = StringContainsWord( message, (char *)rc_needles[i], caseSensitive );
				length += snprintf( text + length, sizeof( text ) - length, " %d/%d", StringContains( message,
					(char *)rc_needles[i], caseSensitive ), word ? (int)( word - message ) : -1 );
			}
		}
		RC_Print( RC_Key( "%d.contains", n ), "%s", text + 1 );
	}
}

static void RunMatches( void ) {
	int n;
	for ( n = 0 ; n < rc_numLines ; n++ ) {
		bot_match_t match;
		int found;
		memset( &match, 0x5a, sizeof( match ) );
		found = BotFindMatch( Message( rc_lines[n] ), &match, RC_MATCH_COMMAND );
		RC_Print( RC_Key( "%d.match.command", n ), "%s", MatchText( found, &match ) );
		memset( &match, 0x5a, sizeof( match ) );
		found = BotFindMatch( Message( rc_lines[n] ), &match, RC_MATCH_REPLY );
		RC_Print( RC_Key( "%d.match.reply", n ), "%s", MatchText( found, &match ) );
	}
}

static void RunReplies( void ) {
	int n, handle = NewChatState();
	for ( n = 0 ; n < rc_numLines ; n++ ) {
		char *message = Message( rc_lines[n] ), *ptr = message, netname[36], text[MAX_MESSAGE_SIZE];
		char reply[MAX_MESSAGE_SIZE], value[8192];
		bot_match_t match;
		int found, length;

		/* BotCheckConsoleMessages: the chat text after the sender's name */
		if ( BotFindMatch( message, &match, RC_MATCH_REPLY ) && match.variables[RC_MESSAGE].offset >= 0 ) {
			ptr = message + match.variables[RC_MESSAGE].offset;
		}
		UnifyWhiteSpaces( ptr );
		ReplaceSynonyms( ptr, RC_CONTEXT_GAME, message );
		PrintMessage( RC_Key( "%d.received", n ), message );
		if ( strlen( message ) >= MAX_MESSAGE_SIZE ) {
			RC_Print( RC_Key( "%d.command", n ), "not run: the received line ran past the message" );
			RC_Print( RC_Key( "%d.reply", n ), "not run: the received line ran past the message" );
			continue;
		}
		found = BotFindMatch( message, &match, RC_MATCH_COMMAND );
		RC_Print( RC_Key( "%d.command", n ), "%s", MatchText( found, &match ) );
		if ( found ) continue;
		found = BotFindMatch( message, &match, RC_MATCH_REPLY );
		if ( !found || ( match.subtype & RC_ST_TEAM ) ) {
			RC_Print( RC_Key( "%d.reply", n ), "%s", found ? "team" : "no match" );
			continue;
		}
		BotMatchVariable( &match, RC_NETNAME, netname, sizeof( netname ) );
		BotMatchVariable( &match, RC_MESSAGE, text, sizeof( text ) );
		UnifyWhiteSpaces( text );
		/* retail appends the names to the message in a 256-byte match string
		 * without a bound, past it into the match's other fields (#332) */
		if ( strlen( text ) + strlen( "Synth" ) + strlen( netname ) >= MAX_MESSAGE_SIZE ) {
			RC_Print( RC_Key( "%d.reply", n ), "not compared: the message and names overflow retail's match string" );
			continue;
		}
		/* one key for the reply step, so a line only one build replies to is one difference */
		LibVarSet( "bot_testrchat", "1" );
		Seed( "candidates", n );
		found = BotReplyChat( handle, text, RC_CONTEXT_GAME, RC_CONTEXT_REPLY, NULL, NULL, NULL, NULL, NULL, NULL,
			"Synth", netname );
		length = snprintf( value, sizeof( value ), "%s: %d, candidates %s", Quote( text ), found, ConsoleLines() );
		LibVarSet( "bot_testrchat", "0" );
		Seed( "reply", n );
		rc_time += 100.0f;
		found = BotReplyChat( handle, text, RC_CONTEXT_GAME, RC_CONTEXT_REPLY, NULL, NULL, NULL, NULL, NULL, NULL,
			"Synth", netname );
		BotGetChatMessage( handle, reply, sizeof( reply ) );
		length += snprintf( value + length, sizeof( value ) - length, "; %d %s", found, found ? Quote( reply ) : "-" );
		RC_Print( RC_Key( "%d.reply", n ), "%s; console %s", value, ConsoleLines() );
	}
	BotFreeChatState( handle );
}

static void RunRandom( void ) {
	bot_randomlist_t *random;
	int i = 0, draw;
	for ( random = randomstrings ; random ; random = random->next, i++ ) {
		char text[1024];
		int length = 0;
		for ( draw = 0 ; draw < 3 ; draw++ ) {
			char *string;
			Seed( random->string, draw );
			string = RandomString( random->string );
			length += snprintf( text + length, sizeof( text ) - length, " %s", Quote( string ? string : "-" ) );
		}
		RC_Print( RC_Key( "rnd.%d.draws", i ), "%s", text + 1 );
	}
}

/* Every chat "<name>" in the file's text, outside comments, as the character
 * files name them. */
static int ChatNames( const char *qpath, char names[][64], int max ) {
	char *text, *p;
	int count = 0;
	if ( RC_ReadFile( qpath, (void **)&text ) < 0 ) return 0;
	for ( p = text ; *p ; ) {
		if ( p[0] == '/' && p[1] == '/' ) { while ( *p && *p != '\n' ) p++; continue; }
		if ( p[0] == '/' && p[1] == '*' ) { p = strstr( p + 2, "*/" ); if ( !p ) break; p += 2; continue; }
		if ( *p == '"' ) { for ( p++ ; *p && *p != '"' ; p++ ) {} if ( *p ) p++; continue; }
		if ( !strncmp( p, "chat", 4 ) && ( p == text || !isalnum( (unsigned char)p[-1] ) ) && isspace( (unsigned char)p[4] ) ) {
			char *name = p + 4;
			int length = 0;
			while ( isspace( (unsigned char)*name ) ) name++;
			if ( *name == '"' && count < max ) {
				for ( name++ ; name[length] && name[length] != '"' && length < 63 ; length++ ) names[count][length] = name[length];
				names[count++][length] = 0;
			}
		}
		p++;
	}
	RC_FreeFile( text );
	return count;
}

static void RunChatFile( const char *qpath ) {
	char names[16][64];
	int numNames = ChatNames( qpath, names, 16 ), i;
	RC_Print( RC_Key( "names" ), "%d", numNames );
	for ( i = 0 ; i < numNames ; i++ ) {
		char name[64], *p;
		bot_chattype_t *type;
		int handle = NewChatState(), result, types = 0;
		snprintf( name, sizeof( name ), "%s", names[i] );
		for ( p = name ; *p ; p++ ) if ( !isgraph( (unsigned char)*p ) ) *p = '_';
		result = BotLoadChatFile( handle, (char *)Relative( qpath ), names[i] );
		RC_Print( RC_Key( "%s.load", name ), "%d", result );
		PrintConsole( "%s.console", name );
		for ( type = botchatstates[handle]->chat ? botchatstates[handle]->chat->types : NULL ; type ; type = type->next ) {
			char typeName[MAX_CHATTYPE_NAME + 1], vars[8][16] = { "Visor", "Q3DM17", "rocket launcher", "Sarge",
				"red flag", "Doom", "Synth", "Grunt" };
			rcHash_t hash;
			int count, m;
			memcpy( typeName, type->name, MAX_CHATTYPE_NAME );
			typeName[MAX_CHATTYPE_NAME] = 0;
			for ( p = typeName ; *p ; p++ ) if ( !isgraph( (unsigned char)*p ) ) *p = '_';
			RC_HashInit( &hash );
			HashMessages( &hash, type->firstchatmessage );
			count = BotNumInitialChats( handle, type->name );
			RC_Print( RC_Key( "%s.%s", name, typeName ), "messages %d %d %016llx", type->numchatmessages, count,
				(unsigned long long)hash.value );
			/* each draw marks its message used, so the type's draws take every message once */
			rc_time += 100.0f;
			for ( m = 0 ; m < count ; m++ ) {
				char message[MAX_MESSAGE_SIZE];
				Seed( type->name, m );
				BotInitialChat( handle, type->name, RC_CONTEXT_GAME, vars[0], vars[1], vars[2], vars[3], vars[4], vars[5],
					vars[6], vars[7] );
				BotGetChatMessage( handle, message, sizeof( message ) );
				RC_Print( RC_Key( "%s.%s.%d", name, typeName, m ), "%s", Quote( message ) );
			}
			PrintConsole( "%s.%s.console", name, typeName );
			types++;
		}
		RC_Print( RC_Key( "%s.types", name ), "%d", types );
		BotFreeChatState( handle );
	}
}

static void RunInput( const char *qpath ) {
	const char *name = Relative( qpath );
	jmp_buf errorJump;

	snprintf( rc_prefix, sizeof( rc_prefix ), "chat." );
	RC_ConsoleReset();
	RC_HunkReset();
	rc_errorJump = &errorJump;
	if ( setjmp( errorJump ) ) {
		rc_errorJump = NULL;
		RC_Print( RC_Key( "error" ), "%d %s", rc_errorLevel, rc_errorText );
		RC_PrintConsole( "console" );
		return;
	}
	if ( !strcmp( name, "syn.c" ) ) {
		synonyms = BotLoadSynonyms( (char *)name );
		RC_Print( RC_Key( "load" ), "%d", synonyms != NULL );
		RC_PrintConsole( "console" );
		PrintSynonyms();
		RunSynonyms();
	} else if ( !strcmp( name, "rnd.c" ) ) {
		randomstrings = BotLoadRandomStrings( (char *)name );
		RC_Print( RC_Key( "load" ), "%d", randomstrings != NULL );
		RC_PrintConsole( "console" );
		PrintRandom();
		RunRandom();
	} else if ( !strcmp( name, "match.c" ) ) {
		matchtemplates = BotLoadMatchTemplates( (char *)name );
		RC_Print( RC_Key( "load" ), "%d", matchtemplates != NULL );
		RC_PrintConsole( "console" );
		PrintMatches();
		RunMatches();
	} else if ( !strcmp( name, "rchat.c" ) ) {
		replychats = BotLoadReplyChat( (char *)name );
		RC_Print( RC_Key( "load" ), "%d", replychats != NULL );
		RC_PrintConsole( "console" );
		PrintReplyChats();
		LoadSupport( 1, 1, 1 );
		RunReplies();
	} else {
		LoadSupport( 1, 1, 0 );
		RunChatFile( qpath );
	}
	RC_PrintConsole( "console.run" );
	BotShutdownChatAI();
	LibVarDeAllocAll();
	rc_errorJump = NULL;
	RC_Print( RC_Key( "files" ), "open %d zone %d", rc_openFiles, rc_zoneBlocks );
	RC_PrintConsole( "console.shutdown" );
}

int main( int argc, char **argv ) {
	int traces = 0, i;

	if ( argc < 3 || strcmp( argv[1], "--corpus" ) ) {
		fprintf( stderr, "usage: %s --corpus <file> <data directory> <qpath>...\n", argv[0] );
		return 2;
	}
	LoadCorpus( argv[2] );
	argv[2] = argv[0];
	argc -= 2;
	argv += 2;
	botimport.Print = BotPrint;
	botimport.GetMemory = BotZoneAlloc;
	botimport.FreeMemory = BotZoneFree;
	botimport.AvailableMemory = ZoneAvailable;
	botimport.HunkAlloc = BotHunkAlloc;
	botimport.FS_FOpenFile = BotFOpenFile;
	botimport.FS_Read = BotRead;
	botimport.FS_FCloseFile = BotFCloseFile;
#if !REAL_CONTENT_BASELINE
	botimport.TryGetMemory = BotZoneAlloc;
#endif
	for ( i = RC_ParseArguments( argc, argv, &traces ) ; i < argc ; i++ ) {
		rc_input = argv[i];
		RunInput( argv[i] );
		rc_prefix[0] = 0;
		fflush( stdout );
	}
	return 0;
}
