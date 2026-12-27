/* The GL names tr_init.c, tr_image.c and tr_shader.c use, so the renderer's
   startup and shutdown build without GL headers. The test defines the qgl
   pointers that tr_init.c does not. */
#ifndef Q3_RENDERER_INIT_GL_STUB_H
#define Q3_RENDERER_INIT_GL_STUB_H
#define __QGL_H__
#define APIENTRY
typedef unsigned int GLuint,GLenum,GLbitfield;
typedef int GLint,GLsizei;
typedef unsigned char GLubyte,GLboolean;
typedef float GLfloat,GLclampf;
typedef double GLclampd;
#define GL_ZERO 0
#define GL_ONE 1
#define GL_NO_ERROR 0
#define GL_TRUE 1
#define GL_ADD 0x0104
#define GL_LEQUAL 0x0203
#define GL_SRC_COLOR 0x0300
#define GL_ONE_MINUS_SRC_COLOR 0x0301
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_DST_ALPHA 0x0304
#define GL_ONE_MINUS_DST_ALPHA 0x0305
#define GL_DST_COLOR 0x0306
#define GL_ONE_MINUS_DST_COLOR 0x0307
#define GL_SRC_ALPHA_SATURATE 0x0308
#define GL_FRONT 0x0404
#define GL_BACK 0x0405
#define GL_FRONT_AND_BACK 0x0408
#define GL_INVALID_ENUM 0x0500
#define GL_INVALID_VALUE 0x0501
#define GL_INVALID_OPERATION 0x0502
#define GL_STACK_OVERFLOW 0x0503
#define GL_STACK_UNDERFLOW 0x0504
#define GL_OUT_OF_MEMORY 0x0505
#define GL_CULL_FACE 0x0b44
#define GL_DEPTH_TEST 0x0b71
#define GL_BLEND 0x0be2
#define GL_SCISSOR_TEST 0x0c11
#define GL_MAX_TEXTURE_SIZE 0x0d33
#define GL_TEXTURE_2D 0x0de1
#define GL_TEXTURE_BORDER_COLOR 0x1004
#define GL_UNSIGNED_BYTE 0x1401
#define GL_RGB 0x1907
#define GL_RGBA 0x1908
#define GL_FILL 0x1b02
#define GL_SMOOTH 0x1d01
#define GL_MODULATE 0x2100
#define GL_DECAL 0x2101
#define GL_NEAREST 0x2600
#define GL_LINEAR 0x2601
#define GL_NEAREST_MIPMAP_NEAREST 0x2700
#define GL_LINEAR_MIPMAP_NEAREST 0x2701
#define GL_NEAREST_MIPMAP_LINEAR 0x2702
#define GL_LINEAR_MIPMAP_LINEAR 0x2703
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_CLAMP 0x2900
#define GL_REPEAT 0x2901
#define GL_RGB5 0x8050
#define GL_RGB8 0x8051
#define GL_RGBA4 0x8056
#define GL_RGBA8 0x8058
#define GL_VERTEX_ARRAY 0x8074
#define GL_RGB4_S3TC 0x83a1
#define GL_MAX_ACTIVE_TEXTURES_ARB 0x84e2
extern void (*qglMultiTexCoord2fARB)(GLenum,GLfloat,GLfloat);
extern void (*qglActiveTextureARB)(GLenum);
extern void (*qglClientActiveTextureARB)(GLenum);
extern void (*qglLockArraysEXT)(GLint,GLint);
extern void (*qglUnlockArraysEXT)(void);
extern void (*qglBindTexture)(GLenum,GLuint);
extern void (*qglClearDepth)(GLclampd);
extern void (*qglColor4f)(GLfloat,GLfloat,GLfloat,GLfloat);
extern void (*qglCullFace)(GLenum);
extern void (*qglDeleteTextures)(GLsizei,const GLuint *);
extern void (*qglDepthFunc)(GLenum);
extern void (*qglDepthMask)(GLboolean);
extern void (*qglDisable)(GLenum);
extern void (*qglEnable)(GLenum);
extern void (*qglEnableClientState)(GLenum);
extern GLenum (*qglGetError)(void);
extern void (*qglGetIntegerv)(GLenum,GLint *);
extern void (*qglPolygonMode)(GLenum,GLenum);
extern void (*qglReadPixels)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void *);
extern void (*qglShadeModel)(GLenum);
extern void (*qglTexImage2D)(GLenum,GLint,GLint,GLsizei,GLsizei,GLint,GLenum,GLenum,const void *);
extern void (*qglTexParameterf)(GLenum,GLenum,GLfloat);
extern void (*qglTexParameterfv)(GLenum,GLenum,const GLfloat *);
#endif
