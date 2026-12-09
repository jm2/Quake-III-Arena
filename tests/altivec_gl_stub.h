/* The GL names that tr_shade.c and tr_surface.c use, without a GL library. For
 * one source file: it defines the functions too, to be set where called. */
#ifndef Q3_ALTIVEC_GL_STUB_H
#define Q3_ALTIVEC_GL_STUB_H
#define __QGL_H__
typedef unsigned int GLuint,GLenum;
typedef int GLint,GLsizei;
typedef float GLfloat;
typedef unsigned char GLubyte;
#define APIENTRY
#define GL_LINES 0x0001
#define GL_TRIANGLES 0x0004
#define GL_TRIANGLE_STRIP 0x0005
#define GL_FRONT_AND_BACK 0x0408
#define GL_ADD 0x0104
#define GL_TEXTURE_2D 0x0de1
#define GL_UNSIGNED_BYTE 0x1401
#define GL_UNSIGNED_INT 0x1405
#define GL_FLOAT 0x1406
#define GL_FILL 0x1b02
#define GL_FLAT 0x1d00
#define GL_SMOOTH 0x1d01
#define GL_REPLACE 0x1e01
#define GL_MODULATE 0x2100
#define GL_CLAMP 0x2900
#define GL_REPEAT 0x2901
#define GL_POLYGON_OFFSET_FILL 0x8037
#define GL_COLOR_ARRAY 0x8076
#define GL_TEXTURE_COORD_ARRAY 0x8078
void (*qglArrayElement)(GLint);
void (*qglBegin)(GLenum);
void (*qglCallList)(GLuint);
void (*qglColor3f)(GLfloat,GLfloat,GLfloat);
void (*qglColor4ubv)(const GLubyte *);
void (*qglColorPointer)(GLint,GLenum,GLsizei,const void *);
void (*qglDepthRange)(double,double);
void (*qglDisable)(GLenum);
void (*qglDisableClientState)(GLenum);
void (*qglDrawElements)(GLenum,GLsizei,GLenum,const void *);
void (*qglEnable)(GLenum);
void (*qglEnableClientState)(GLenum);
void (*qglEnd)(void);
void (*qglLineWidth)(GLfloat);
void (*qglLockArraysEXT)(GLint,GLint);
void (*qglMultiTexCoord2fARB)(GLenum,GLfloat,GLfloat);
void (*qglPolygonMode)(GLenum,GLenum);
void (*qglPolygonOffset)(GLfloat,GLfloat);
void (*qglShadeModel)(GLenum);
void (*qglTexCoord2fv)(const GLfloat *);
void (*qglTexCoordPointer)(GLint,GLenum,GLsizei,const void *);
void (*qglUnlockArraysEXT)(void);
void (*qglVertex3f)(GLfloat,GLfloat,GLfloat);
void (*qglVertex3fv)(const GLfloat *);
void (*qglVertexPointer)(GLint,GLenum,GLsizei,const void *);
#endif
