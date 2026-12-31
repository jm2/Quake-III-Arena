/* Issue #45: a structurally valid map that does not fit the hunk fails inside
 * RE_LoadWorldMap's R_Load* steps with the hunk's own ERR_DROP, as in id's
 * 1.32c, leaving tr.worldMapLoaded set and tr.world NULL. The renderer has no
 * memory preflight; the engine's ERR_DROP path restores it: Com_Error calls
 * CL_FlushMemory, which shuts the renderer down, clears the hunk and starts the
 * renderer again (CL_StartHunkUsers, RE_BeginRegistration, R_Init).
 * This runs that path with the real code: common.c (Com_Error, Com_Printf, the
 * hunk), cl_main.c, cm_load.c and the renderer's tr_init.c, tr_model.c,
 * tr_image.c, tr_shader.c, tr_noise.c, tr_bsp.c and tr_curve.c. GL, the
 * platform layer, the back end, sound, cgame, UI, the server, the file system
 * and the zone are stubs.
 * For every hunk allocation of the load that can be the first to run out, in
 * each R_Load* step, the failing map's ERR_DROP must be followed by a map that
 * fits loading exactly as after a fresh start: tr, the world, the hunk marks
 * and every byte of permanent hunk memory.
 * Issue #599: the zone too. What the failed load held there, the patch grids
 * not yet moved to the hunk and a texture not yet uploaded, must be freed on
 * that path (RE_Shutdown frees them), so no renderer zone block is left after
 * any failure; 1.32c left them. A load that finished, the map change after it,
 * a vid_restart and a quit must free none. The zone stub poisons and frees each
 * block it releases, so a block used after its release is an ASan report. */
#define BSP_FIXTURE_NATIVE_COMMON
#include "bsp_fixture.h"
#include "../code/qcommon/common.c"
#include "renderer_init_gl_stub.h"
#include "../code/renderer/tr_bsp.c"
#include "../code/renderer/tr_curve.c"
#include "../code/client/client.h"
#include <stdint.h>

void QDECL CL_RefPrintf(int level,const char *format,...);

/* Globals of the renderer units this test does not link. */
trGlobals_t tr;
refimport_t ri;
backEndState_t backEnd;
backEndData_t *backEndData[SMP_FRAMES];
shaderCommands_t tess;

/* GL: R_Init and the image uploads only set state. */
static void GLEnum(GLenum a) { (void)a; }
static void GLEnums(GLenum a,GLenum b) { (void)a;(void)b; }
static void GLBind(GLenum a,GLuint b) { (void)a;(void)b; }
static void GLDepth(GLclampd a) { (void)a; }
static void GLMask(GLboolean a) { (void)a; }
static void GLColor(GLfloat a,GLfloat b,GLfloat c,GLfloat d) { (void)a;(void)b;(void)c;(void)d; }
static void GLDelete(GLsizei a,const GLuint *b) { (void)a;(void)b; }
static GLenum GLError(void) { return GL_NO_ERROR; }
static void GLInteger(GLenum a,GLint *b) { Check(a==GL_MAX_TEXTURE_SIZE,"GL query");*b=256; }
static void GLImage(GLenum a,GLint b,GLint c,GLsizei d,GLsizei e,GLint f,GLenum g,GLenum h,const void *i) { (void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)g;(void)h;(void)i; }
static void GLParameter(GLenum a,GLenum b,GLfloat c) { (void)a;(void)b;(void)c; }
static void GLParameters(GLenum a,GLenum b,const GLfloat *c) { (void)a;(void)b;(void)c; }
void (*qglBindTexture)(GLenum,GLuint)=GLBind;
void (*qglClearDepth)(GLclampd)=GLDepth;
void (*qglColor4f)(GLfloat,GLfloat,GLfloat,GLfloat)=GLColor;
void (*qglCullFace)(GLenum)=GLEnum;
void (*qglDeleteTextures)(GLsizei,const GLuint *)=GLDelete;
void (*qglDepthFunc)(GLenum)=GLEnum;
void (*qglDepthMask)(GLboolean)=GLMask;
void (*qglDisable)(GLenum)=GLEnum;
void (*qglEnable)(GLenum)=GLEnum;
void (*qglEnableClientState)(GLenum)=GLEnum;
GLenum (*qglGetError)(void)=GLError;
void (*qglGetIntegerv)(GLenum,GLint *)=GLInteger;
void (*qglPolygonMode)(GLenum,GLenum)=GLEnums;
void (*qglReadPixels)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void *);
void (*qglShadeModel)(GLenum)=GLEnum;
void (*qglTexImage2D)(GLenum,GLint,GLint,GLsizei,GLsizei,GLint,GLenum,GLenum,const void *)=GLImage;
void (*qglTexParameterf)(GLenum,GLenum,GLfloat)=GLParameter;
void (*qglTexParameterfv)(GLenum,GLenum,const GLfloat *)=GLParameters;

/* Platform, back end, scene, fonts and image decoders. */
static int glimpInits,glimpShutdowns,closing;
void GLimp_Init(void) { glimpInits++;glConfig.vidWidth=640;glConfig.vidHeight=480;glConfig.colorBits=32;glConfig.depthBits=24;glConfig.maxActiveTextures=1;Q_strncpyz(glConfig.renderer_string,"fixture",sizeof(glConfig.renderer_string)); }
/* As mac_glimp.c: the window and the GL config go, so R_Init makes them again. */
void GLimp_Shutdown(void) { Check(closing,"window destroyed only by vid_restart or a quit");glimpShutdowns++;Com_Memset(&glConfig,0,sizeof(glConfig)); }
void GLimp_SetGamma(unsigned char red[256],unsigned char green[256],unsigned char blue[256]) { (void)red;(void)green;(void)blue; }
void GL_Bind(image_t *image) { (void)image; }
void GL_SelectTexture(int unit) { (void)unit; }
void GL_TexEnv(int env) { (void)env; }
void RB_StageIteratorGeneric(void) { Check(0,"back end drawn"); }
void RB_StageIteratorSky(void) { Check(0,"back end drawn"); }
void RB_StageIteratorVertexLitTexture(void) { Check(0,"back end drawn"); }
void RB_StageIteratorLightmappedMultitexture(void) { Check(0,"back end drawn"); }
void R_DecomposeSort(unsigned sort,int *entityNum,shader_t **shader,int *fogNum,int *dlightMap) { (void)sort;(void)entityNum;(void)shader;(void)fogNum;(void)dlightMap;Check(0,"render commands sorted"); }
void *R_GetCommandBuffer(int bytes) { (void)bytes;return NULL; }
void R_InitCommandBuffers(void) { }
void R_ShutdownCommandBuffers(void) { }
void R_ToggleSmpFrame(void) { }
void R_SyncRenderThread(void) { }
void RE_ClearScene(void) { }
void RE_StretchPic(float x,float y,float w,float h,float s1,float t1,float s2,float t2,qhandle_t shader) { (void)x;(void)y;(void)w;(void)h;(void)s1;(void)t1;(void)s2;(void)t2;(void)shader; }
void R_ClearFlares(void) { }
void R_InitFreeType(void) { }
void R_DoneFreeType(void) { }
void R_InitSkyTexCoords(float height) { (void)height; }
void R_LoadBMP(const char *name,byte **pic,int *width,int *height) { (void)name;(void)width;(void)height;*pic=NULL; }
void R_LoadJPG(const char *name,byte **pic,int *width,int *height) { (void)name;(void)width;(void)height;*pic=NULL; }
void R_LoadPCX(const char *name,byte **pic,int *width,int *height) { (void)name;(void)width;(void)height;*pic=NULL; }
/* The one texture file: the map's shader image, decoded into the renderer heap as tr_image_tga.c does. */
static int decoding;
void R_LoadTGA(const char *name,byte **pic,int *width,int *height) {
	int i;*pic=NULL;
	if(strcmp(name,"textures/test.tga")) return;
	decoding=1;*pic=ri.Malloc(16*16*4);decoding=0;*width=*height=16;
	for(i=0;i<16*16*4;i++)(*pic)[i]=i%4==3?255:i;
}

/* The steps of RE_LoadWorldMap that allocate, in order. */
enum { STEP_FILE,STEP_SHADERS,STEP_LIGHTMAPS,STEP_PLANES,STEP_FOGS,STEP_SURFACES,STEP_MARKS,STEP_NODES,STEP_MODELS,STEP_VISIBILITY,STEP_ENTITIES,STEP_GRID,STEPS };
static const char *stepNames[STEPS]={"FS_ReadFile","R_LoadShaders","R_LoadLightmaps","R_LoadPlanes","R_LoadFogs","R_LoadSurfaces","R_LoadMarksurfaces","R_LoadNodesAndLeafs","R_LoadSubmodels","R_LoadVisibility","R_LoadEntities","R_LoadLightGrid"};

/* Every hunk allocation of a load is an event. Its need is the hunk total it
 * takes to succeed: what is in use once it has. Its step is the R_Load* that
 * made it, found from the world pointer each step sets from its first
 * allocation: that allocation is the last one before the pointer is seen. */
typedef struct { int need,step,started;qboolean temporary; } event_t;
static event_t events[256];
static int numEvents,recording,lastSize;
static qboolean lastTemporary;
static int Started(void) {
	const void *markers[]={s_worldData.shaders,s_worldData.planes,s_worldData.fogs,s_worldData.surfaces,s_worldData.marksurfaces,s_worldData.nodes,s_worldData.bmodels,s_worldData.novis,s_worldData.entityString,s_worldData.lightGridData};
	int i=0;while(i<10 && markers[i])i++;return i;
}
static void *Record(int index,int started,qboolean temporary,void *p) {
	if(recording) { Check(index<256,"bounded load events");events[index].need=s_hunkTotal-Hunk_MemoryRemaining();events[index].started=started;events[index].temporary=temporary; }
	return p;
}
static void Steps(void) {
	static const int opened[10]={STEP_SHADERS,STEP_PLANES,STEP_FOGS,STEP_SURFACES,STEP_MARKS,STEP_NODES,STEP_MODELS,STEP_VISIBILITY,STEP_ENTITIES,STEP_GRID};
	int i,started;
	for(i=0;i<numEvents;i++) {
		started=events[i].started;
		if(i+1<numEvents && events[i+1].started>started) events[i].step=opened[started];
		else events[i].step=!started?STEP_FILE:started==1?STEP_LIGHTMAPS:opened[started-1];
	}
}
static void *Temporary(int size,qboolean file) { int index=numEvents++,started=file?0:Started();lastSize=size;lastTemporary=qtrue;return Record(index,started,qtrue,Hunk_AllocateTempMemory(size)); }
static void *RendererTemp(int size) { return Temporary(size,qfalse); }
static void *RendererHunk(int size,ha_pref preference) { int index=numEvents++,started=Started();lastSize=size;lastTemporary=qfalse;return Record(index,started,qfalse,Hunk_Alloc(size,preference)); }

/* ri.Malloc is Z_TagMalloc(TAG_RENDERER) in the engine. Keep what is live: the
 * patch grids tr_curve.c makes and the texture R_LoadTGA decodes. A release
 * fills the block with 0xaa, as Z_Free does, and frees it, so a later use of it
 * is an ASan report and reads garbage without one. */
typedef struct { void *p;int size;qboolean texture; } block_t;
static block_t heap[64];
static int heapLive,heapFrees;
static void *RendererMalloc(int size) {
	block_t *b;Check(size>0 && heapLive<64,"bounded renderer heap");b=heap+heapLive++;
	b->p=calloc(1,size);b->size=size;b->texture=decoding;Check(b->p!=NULL,"renderer heap");return b->p;
}
static void RendererFree(void *pointer) { int i;for(i=0;i<heapLive;i++)if(heap[i].p==pointer) { memset(pointer,0xaa,heap[i].size);free(pointer);heap[i]=heap[--heapLive];heapFrees++;return; }Check(0,"unowned renderer heap release"); }

/* Client, server, sound and system services around Com_Error and CL_FlushMemory. */
static cvar_t clientRunning={.integer=1},serverRunning;
static int drops,dropEvent,dropSize,dropHeap,dropTextures,dropBytes,dropFrees,flushes,restarts,fakeTime;
static qboolean expectDrop,dropLoaded,dropTemporary;
static world_t *dropWorld;
static char dropMessage[MAXPRINTMSG];
int cl_connectedToPureServer,g_console_field_width;
field_t g_consoleField;
vm_t *uivm;
void SV_Shutdown(char *message) {
	int i;
	Check(expectDrop && !drops,"one ERR_DROP from the failing load");
	drops++;dropEvent=numEvents;dropSize=lastSize;dropTemporary=lastTemporary;dropLoaded=tr.worldMapLoaded;dropWorld=tr.world;Q_strncpyz(dropMessage,message,sizeof(dropMessage));
	/* What the failed load holds in the zone when the ERR_DROP starts. */
	dropHeap=heapLive;dropFrees=heapFrees;dropTextures=dropBytes=0;
	for(i=0;i<heapLive;i++) { dropTextures+=heap[i].texture;dropBytes+=heap[i].size; }
	/* sv_init.c: a running local server stops, so CL_FlushMemory clears the whole hunk. */
	serverRunning.integer=0;
}
void SV_ShutdownGameProgs(void) { }
void QDECL Sys_Error(const char *error,...) { (void)error;Check(0,"fatal error"); }
int Sys_Milliseconds(void) { return fakeTime+=1000; }
void Sys_Print(const char *message) { (void)message; }
void CL_ConsolePrint(char *text) { (void)text; }
void CL_ShutdownCGame(void) { }
void CL_ShutdownUI(void) { }
void CL_InitUI(void) { restarts++; }
void CL_WritePacket(void) { Check(0,"packet written"); }
void S_DisableSounds(void) { flushes++; }
void S_Init(void) { }
void S_Shutdown(void) { }
void S_BeginRegistration(void) { }
void S_ClearSoundBuffer(void) { }
void SCR_StopCinematic(void) { }
void CIN_CloseAllVideos(void) { }
void VM_Clear(void) { }
int VM_CallArgs(vm_t *vm,int callNum,const int *args,int argCount) { (void)vm;(void)callNum;(void)args;(void)argCount;Check(0,"VM called");return 0; }
void Cvar_Set(const char *name,const char *value) { (void)name;(void)value; }
void Cmd_AddCommand(const char *name,xcommand_t function) { (void)name;(void)function; }
void Cmd_RemoveCommand(const char *name) { (void)name; }
void FS_PureServerSetLoadedPaks(const char *sums,const char *names) { (void)sums;(void)names; }
qboolean FS_Initialized(void) { return qfalse; }
fileHandle_t FS_FOpenFileWrite(const char *name) { (void)name;Check(0,"log file");return 0; }
void FS_ForceFlush(fileHandle_t file) { (void)file; }
int FS_Write(const void *buffer,int length,fileHandle_t file) { (void)buffer;(void)length;(void)file;Check(0,"file write");return 0; }
void FS_FCloseFile(fileHandle_t file) { (void)file;Check(0,"file close"); }

/* The renderer's cvars start at R_Register's defaults, one cvar per name as Cvar_Get gives. */
static cvar_t cvars[256];
static int numCvars;
static cvar_t *RendererCvar(const char *name,const char *value,int flags) {
	int i;cvar_t *cv;(void)flags;
	for(i=0;i<numCvars;i++)if(!strcmp(cvars[i].name,name))return cvars+i;
	Check(numCvars<256,"renderer cvar table");cv=cvars+numCvars++;
	cv->name=(char *)name;cv->string=(char *)value;cv->value=atof(value);cv->integer=atoi(value);return cv;
}
/* R_SetColorMappings sets r_intensity to its own value. */
static void RendererCvarSet(const char *name,const char *value) {
	static char strings[256][MAX_CVAR_VALUE_STRING];cvar_t *cv=RendererCvar(name,"",0);
	Q_strncpyz(strings[cv-cvars],value,sizeof(strings[0]));cv->string=strings[cv-cvars];cv->value=atof(value);cv->integer=atoi(value);
}
static void RendererCommand(const char *name,void (*function)(void)) { (void)name;(void)function; }

static int RendererMilliseconds(void) { return 0; }
static char **NoFiles(const char *path,const char *extension,int *count) { (void)path;(void)extension;*count=0;return NULL; }
static void FreeNoFiles(char **list) { Check(!list,"no file list"); }

/* Only the map exists, read as files.c reads a file: into temporary hunk memory,
 * counted on the load stack before the allocation, freed back in stack order. */
static int loadStack;
static int MapRead(const char *name,void **buffer) {
	byte *data;
	if(strncmp(name,"maps/",5)) { if(buffer)*buffer=NULL;return -1; }
	if(!buffer) return sourceSize;
	loadStack++;data=Temporary(sourceSize+1,qtrue);
	memcpy(data,source,sourceSize);data[sourceSize]=0;*buffer=data;return sourceSize;
}
static void MapFree(void *buffer) { loadStack--;Hunk_FreeTempMemory(buffer);if(!loadStack)Hunk_ClearTempMemory(); }

/* A valid map with each kind of renderer data: one lightmap (and the legacy
 * second slot), enough planes that the planes outgrow the lightmap upload, a
 * fog, a face, a patch, a triangle soup, a flare, two brush submodels,
 * visibility, a worldspawn and a light grid. The entity string is last, so
 * padding it grows only the file and the entity copy. */
#define EXTRA_PLANES 2000
static const char worldspawn[]="{\n\"classname\" \"worldspawn\"\n}\n";
static unsigned int entityOffset;
static int fitSize;
static unsigned int Append(int lump,int size) { unsigned int offset=(sourceSize+3)&~3u;memset(source+sourceSize,0,offset-sourceSize+size);Lump(lump,offset,size);sourceSize=offset+size;return offset; }
static void Vertex(unsigned int offset,int i,float x,float y) { Float(offset+i*sizeof(drawVert_t),x);Float(offset+i*sizeof(drawVert_t)+4,y);Float(offset+i*sizeof(drawVert_t)+offsetof(drawVert_t,normal)+8,1);memset(source+offset+i*sizeof(drawVert_t)+offsetof(drawVert_t,color),255,4); }
static void Surface(unsigned int offset,int type,int firstVert,int vertices,int firstIndex,int indexes,int fog,int lightmap) {
	Word(offset+offsetof(dsurface_t,surfaceType),type);Word(offset+offsetof(dsurface_t,firstVert),firstVert);Word(offset+offsetof(dsurface_t,numVerts),vertices);
	Word(offset+offsetof(dsurface_t,firstIndex),firstIndex);Word(offset+offsetof(dsurface_t,numIndexes),indexes);Word(offset+offsetof(dsurface_t,fogNum),fog);Word(offset+offsetof(dsurface_t,lightmapNum),lightmap);
}
static void Build(void) {
	unsigned int offset;int i,j,planes=12+EXTRA_PLANES;
	BuildCM(2);
	offset=Append(LUMP_LIGHTMAPS,LIGHTMAP_SIZE*LIGHTMAP_SIZE*3);for(i=0;i<LIGHTMAP_SIZE*LIGHTMAP_SIZE*3;i++)source[offset+i]=i*7;
	/* The fixture's 12 brush planes, then planes no brush or node uses. */
	offset=Append(LUMP_PLANES,planes*sizeof(dplane_t));
	for(i=0;i<planes;i++) { Float(offset+i*16+(i<12?(i/4)%3:i%3)*4,(i%4==0 || i%4==3)?-1:1);Float(offset+i*16+12,i<12?(i%2?-1:1):i); }
	offset=Append(LUMP_DRAWVERTS,16*sizeof(drawVert_t));
	for(i=0;i<4;i++)Vertex(offset,i,i&1?1:-1,i&2?1:-1);
	for(i=0;i<9;i++)Vertex(offset,4+i,(i%3)-1,(i/3)-1);
	for(i=0;i<3;i++)Vertex(offset,13+i,i==1,i==2);
	offset=Append(LUMP_DRAWINDEXES,9*4);Word(offset,0);Word(offset+4,1);Word(offset+8,2);Word(offset+12,2);Word(offset+16,1);Word(offset+20,3);for(i=0;i<3;i++)Word(offset+24+i*4,i);
	offset=Append(LUMP_SURFACES,4*sizeof(dsurface_t));
	Surface(offset,MST_PLANAR,0,4,0,6,0xffffffffu,0);Float(offset+offsetof(dsurface_t,lightmapVecs)+8*4,1);offset+=sizeof(dsurface_t);
	Surface(offset,MST_PATCH,4,9,0,0,0xffffffffu,0xffffffffu);Word(offset+offsetof(dsurface_t,patchWidth),3);Word(offset+offsetof(dsurface_t,patchHeight),3);
	Float(offset+offsetof(dsurface_t,lightmapVecs),-1);Float(offset+offsetof(dsurface_t,lightmapVecs)+4,-1);Float(offset+offsetof(dsurface_t,lightmapVecs)+3*4,1);Float(offset+offsetof(dsurface_t,lightmapVecs)+4*4,1);offset+=sizeof(dsurface_t);
	Surface(offset,MST_TRIANGLE_SOUP,13,3,6,3,0,0xffffffffu);offset+=sizeof(dsurface_t);
	Surface(offset,MST_FLARE,0,0,0,0,0xffffffffu,0xffffffffu);
	offset=Append(LUMP_LEAFSURFACES,4*4);for(i=0;i<4;i++)Word(offset+i*4,i);Word(BSP_FileWord(source+8+LUMP_LEAFS*8)+offsetof(dleaf_t,numLeafSurfaces),4);
	offset=Append(LUMP_MODELS,3*sizeof(dmodel_t));
	for(i=0;i<3;i++)for(j=0;j<3;j++) { Float(offset+i*sizeof(dmodel_t)+j*4,-1);Float(offset+i*sizeof(dmodel_t)+12+j*4,1); }
	Word(offset+offsetof(dmodel_t,numSurfaces),4);Word(offset+offsetof(dmodel_t,numBrushes),1);
	offset=Append(LUMP_FOGS,sizeof(dfog_t));memcpy(source+offset,"textures/fog",13);Word(offset+offsetof(dfog_t,visibleSide),0xffffffffu);
	offset=Append(LUMP_VISIBILITY,9);Word(offset,1);Word(offset+4,1);source[offset+8]=255;
	offset=Append(LUMP_LIGHTGRID,8);for(i=0;i<6;i++)source[offset+i]=40+i;
	entityOffset=Append(LUMP_ENTITIES,sizeof(worldspawn)-1);memcpy(source+entityOffset,worldspawn,sizeof(worldspawn)-1);
	fitSize=sourceSize;memcpy(saved,source,sourceSize);
}
/* The same map with whole padding entities, then newlines, after the worldspawn. */
static void Pad(int extra) {
	static const char entity[]="{\n\"classname\" \"info_null\"\n}\n";
	int length=sizeof(worldspawn)-1+extra,i;
	memcpy(source,saved,fitSize);Lump(LUMP_ENTITIES,entityOffset,length);sourceSize=entityOffset+length;
	for(i=0;i+(int)sizeof(entity)-1<=extra;i+=sizeof(entity)-1)memcpy(source+entityOffset+sizeof(worldspawn)-1+i,entity,sizeof(entity)-1);
	memset(source+entityOffset+sizeof(worldspawn)-1+i,'\n',extra-i);
}
static void Valid(void) {
	dheader_t header;bspLightGrid_t grid;
	Check(!BSP_ValidateHeader(source,sourceSize,&header) && !R_ValidateBSPAllocations(&header) && !BSP_ValidateReferences(source,&header) && !BSP_ValidateTree(source,&header) && !R_ValidateBSPGeometry(source,&header) && !R_ValidateBSPLightGrid(source,&header,&grid) && grid.numPoints==1,"structurally valid map");
}

/* Everything a load leaves: tr, the world, the hunk marks and permanent bytes. */
typedef struct { trGlobals_t tr;world_t world;hunkUsed_t low,high;qboolean lowPermanent;byte *bytes;int length; } loadState_t;
static loadState_t fresh,recovered;
static int failures;
static void Snapshot(loadState_t *s) {
	free(s->bytes);memcpy(&s->tr,&tr,sizeof(tr));memcpy(&s->world,&s_worldData,sizeof(s_worldData));s->low=hunk_low;s->high=hunk_high;s->lowPermanent=hunk_permanent==&hunk_low;
	s->length=hunk_low.permanent+hunk_high.permanent;s->bytes=malloc(s->length);Check(s->bytes!=NULL,"snapshot");
	memcpy(s->bytes,s_hunkData,hunk_low.permanent);memcpy(s->bytes+hunk_low.permanent,s_hunkData+s_hunkTotal-hunk_high.permanent,hunk_high.permanent);
}
static int Same(const loadState_t *a,const loadState_t *b) {
	return !memcmp(&a->tr,&b->tr,sizeof(a->tr)) && !memcmp(&a->world,&b->world,sizeof(a->world)) && !memcmp(&a->low,&b->low,sizeof(a->low)) && !memcmp(&a->high,&b->high,sizeof(a->high)) && a->lowPermanent==b->lowPermanent && a->length==b->length && !memcmp(a->bytes,b->bytes,a->length);
}
/* Reads every patch grid of the world, its LOD errors too, so a grid the world
 * uses that was freed is an ASan report. */
static int Grids(void) {
	int i,j,count=0;volatile float sum=0;const srfGridMesh_t *grid;
	for(i=0;i<s_worldData.numsurfaces;i++) {
		grid=(const srfGridMesh_t *)s_worldData.surfaces[i].data;
		if(grid->surfaceType!=SF_GRID) continue;
		for(j=0;j<grid->width;j++)sum+=grid->widthLodError[j];
		for(j=0;j<grid->height;j++)sum+=grid->heightLodError[j];
		for(j=0;j<grid->width*grid->height;j++)sum+=grid->verts[j].xyz[0]+grid->verts[j].xyz[1]+grid->verts[j].st[0];
		count+=grid->width>1 && grid->height>1;
	}
	(void)sum;return count;
}
static void Fits(void) {
	int i;memcpy(source,saved,fitSize);sourceSize=fitSize;numEvents=0;RE_LoadWorldMap("maps/fits.bsp");
	Check(tr.worldMapLoaded && tr.world==&s_worldData && loadStack==failures && !heapLive,"the map that fits loads and returns its file and heap");
	Check(Grids()==1,"the world's patch grid is in use and readable");
	Check(s_worldData.numShaders==2 && s_worldData.numsurfaces==4 && s_worldData.numDecisionNodes==1 && s_worldData.numnodes==2 && s_worldData.numfogs==2 && s_worldData.nummarksurfaces==4 && s_worldData.numClusters==1 && s_worldData.lightGridData && !strcmp(s_worldData.entityString,worldspawn),"world counts");
	Check(s_worldData.surfaces[0].data && *s_worldData.surfaces[0].data==SF_FACE && *s_worldData.surfaces[1].data==SF_GRID && *s_worldData.surfaces[2].data==SF_TRIANGLES && *s_worldData.surfaces[3].data==SF_FLARE && s_worldData.surfaces[2].fogIndex==1,"world surfaces");
	Check(tr.numModels==4 && tr.models[1]->bmodel==s_worldData.bmodels && tr.numLightmaps==2 && tr.lightmaps[0] && tr.lightmaps[1] && tr.lightmaps[0]!=tr.lightmaps[1],"registered models and lightmaps");
	for(i=0;i<tr.numImages && strcmp(tr.images[i]->imgName,"textures/test.tga");i++) { }
	Check(i<tr.numImages && tr.images[i]->width==16,"the map's texture uploaded");
}

/* As CL_InitRef wires the renderer. */
static void Wire(void) {
	ri.Cmd_AddCommand=RendererCommand;ri.Cmd_RemoveCommand=Cmd_RemoveCommand;ri.Printf=CL_RefPrintf;ri.Error=Com_Error;ri.Milliseconds=RendererMilliseconds;
	ri.Malloc=RendererMalloc;ri.TryMalloc=RendererMalloc;ri.Free=RendererFree;ri.Hunk_Alloc=RendererHunk;ri.Hunk_AllocateTempMemory=RendererTemp;ri.Hunk_FreeTempMemory=Hunk_FreeTempMemory;
	ri.FS_ReadFile=MapRead;ri.FS_FreeFile=MapFree;ri.FS_ListFiles=NoFiles;ri.FS_FreeFileList=FreeNoFiles;ri.Cvar_Get=RendererCvar;ri.Cvar_Set=RendererCvarSet;
	re.Shutdown=RE_Shutdown;re.BeginRegistration=RE_BeginRegistration;re.RegisterShader=RE_RegisterShader;
}

int main(void) {
	static byte *arena;
	static loadState_t restarted;
	int i,j,total,booted,targets=0,covered[STEPS]={0},running=0,extra,low,high,holding=0,blocks=0,textures=0,bytes=0,freed;
	/* As CL_InitRef wires the renderer and Com_Init the client and server cvars. */
	Wire();com_cl_running=&clientRunning;com_sv_running=&serverRunning;
	/* As Com_InitHunkMemory: R_Init's back-end data and 1 MB more, cacheline aligned. */
	total=((int)(sizeof(backEndData_t)+MAX_POLYS*sizeof(srfPoly_t)+MAX_POLYVERTS*sizeof(polyVert_t))+(1<<20))&~31;
	arena=calloc(total+31,1);Check(arena!=NULL,"hunk");s_hunkData=(byte *)(((uintptr_t)arena+31)&~(uintptr_t)31);s_hunkTotal=total;Hunk_Clear();
	Build();Valid();Pad(4096);Valid();

	/* A fresh start, then the map that fits: the state every recovery must reach. */
	CL_StartHunkUsers();booted=s_hunkTotal-Hunk_MemoryRemaining();
	Check(tr.registered && !tr.worldMapLoaded && !tr.world && tr.numModels==1 && glimpInits==1 && restarts==1,"renderer started");
	recording=1;Fits();recording=0;Steps();Snapshot(&fresh);
	Check(numEvents>20 && events[0].step==STEP_FILE && events[0].temporary,"recorded load events");

	/* vid_restart after the load, as CL_Vid_Restart_f with no local server: the
	 * renderer and its window go, the hunk is cleared, and they start again.
	 * Wire stands in for CL_InitRef. */
	freed=heapFrees;closing=1;CL_ShutdownRef();closing=0;
	cls.rendererStarted=cls.uiStarted=cls.cgameStarted=cls.soundRegistered=qfalse;Hunk_Clear();Wire();CL_StartHunkUsers();
	Check(glimpShutdowns==1 && glimpInits==2 && tr.registered && !tr.worldMapLoaded && s_hunkTotal-Hunk_MemoryRemaining()==booted,"vid_restart restarts the renderer and its window");
	Check(heapFrees==freed && !heapLive,"vid_restart after a load frees no renderer heap");
	Fits();Snapshot(&restarted);Check(Same(&fresh,&restarted),"map after a vid_restart loads exactly as after a fresh start");

	for(i=0;i<numEvents;running=running>events[i].need?running:events[i].need,i++) {
		/* Only an event that needs more than every one before it can fail first. */
		if(events[i].need<=running || events[i].step==STEP_FILE) continue;
		/* Padding the entities by n bytes adds n to every need, the file being n
		 * longer, and from the entity copy on the copy's growth in 32-byte units. */
		for(low=0,high=total;low<high;) {
			extra=(low+high)/2&~3;
			if(events[i].need+extra+(events[i].step>=STEP_ENTITIES?Hunk_AllocationSize(sizeof(worldspawn)+extra)-Hunk_AllocationSize(sizeof(worldspawn)):0)>total) high=extra; else low=extra+4;
		}
		extra=low;
		for(j=0;j<i;j++)Check(events[j].need+extra+(events[j].step>=STEP_ENTITIES?Hunk_AllocationSize(sizeof(worldspawn)+extra)-Hunk_AllocationSize(sizeof(worldspawn)):0)<=total,"earlier allocations still fit");

		/* A map change, as CL_DownloadsComplete makes, then the map that does not fit. */
		freed=heapFrees;CL_FlushMemory();Check(!tr.worldMapLoaded && s_hunkTotal-Hunk_MemoryRemaining()==booted,"map change restarts the renderer");
		Check(heapFrees==freed && !heapLive,"a map change after a load frees no renderer heap");
		/* Alternately with a local server, as in a single player game, and connected to another. */
		Pad(extra);Valid();numEvents=0;drops=0;expectDrop=qtrue;j=flushes;serverRunning.integer=targets&1;
		if(!setjmp(abortframe)) { RE_LoadWorldMap("maps/too-big.bsp");Check(0,"map larger than the hunk loaded"); }
		expectDrop=qfalse;failures++;
		Check(drops==1 && dropEvent==i+1,"the predicted allocation is the first to run out");
		Check(dropTemporary==events[i].temporary && !strcmp(dropMessage,dropTemporary?va("Server crashed: Hunk_AllocateTempMemory: failed on %i\n",((dropSize+3)&~3)+(int)sizeof(hunkHeader_t)):va("Server crashed: Hunk_Alloc failed on %i\n",Hunk_AllocationSize(dropSize))),"ERR_DROP from the hunk allocator");
		Check(dropLoaded && !dropWorld,"failure inside R_Load*: worldMapLoaded set and tr.world NULL");
		/* The ERR_DROP path ran CL_FlushMemory: the renderer and the hunk are as at the start. */
		Check(flushes==j+1 && serverRunning.integer==0 && tr.registered && !tr.worldMapLoaded && !tr.world && tr.numModels==1 && s_hunkTotal-Hunk_MemoryRemaining()==booted && hunk_temp->temp==hunk_temp->permanent,"ERR_DROP path restarted the renderer and cleared the hunk");
		/* #599: what the failed load held in the zone, patch grids not yet moved
		 * to the hunk and a texture R_FindImageFile had not freed, is freed on the
		 * ERR_DROP path, and nothing else is. */
		Check(!heapLive,"the ERR_DROP path frees every renderer zone block the failed load held");
		Check(heapFrees==dropFrees+dropHeap,"the ERR_DROP path frees no other renderer heap");
		holding+=dropHeap>0;blocks+=dropHeap;textures+=dropTextures;bytes+=dropBytes;

		/* With no other flush, the map that fits must load as after the fresh start. */
		Fits();Snapshot(&recovered);
		Check(Same(&fresh,&recovered),"map after the ERR_DROP loads exactly as after a fresh start");
		covered[events[i].step]++;targets++;
	}
	for(i=STEP_SHADERS;i<STEPS;i++) { if(!covered[i])fprintf(stderr,"no failure in %s\n",stepNames[i]);Check(covered[i]>0,"a failure in every R_Load* step"); }
	/* The sweep reaches both kinds of zone block a failed load can hold. */
	Check(textures>0 && blocks>textures,"failures that hold a decoded texture and patch grids");

	/* A quit after the last load, as CL_Shutdown shuts the renderer down. */
	freed=heapFrees;closing=1;CL_ShutdownRef();closing=0;
	Check(glimpShutdowns==2 && heapFrees==freed && !heapLive,"a quit after a load frees no renderer heap");
	printf("BSP renderer hunk exhaustion: %d first-failing allocations across %d R_Load* steps recover through the real ERR_DROP path to a fresh load (issue #45)\n",targets,STEPS-1);
	printf("%d of them held %d renderer zone blocks at the ERR_DROP (%d bytes, %d decoded textures, the rest patch grids), and the ERR_DROP path freed every one (issue #599)\n",holding,blocks,bytes,textures);
	free(fresh.bytes);free(recovered.bytes);free(restarted.bytes);free(arena);return 0;
}
