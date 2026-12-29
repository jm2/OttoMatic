//
// ogl_gl.h
//
// Cross-platform OpenGL header for Otto Matic.
//
// The game renders through OpenGL ES 3.0 (Android, iOS, tvOS, and the
// OTTO_USE_GLES3 Linux test build) or Desktop OpenGL 3.3 Core
// (Windows, Linux; 4.1 Core on macOS). None of those profiles offer the
// fixed-function pipeline that the original engine was written against,
// so the legacy entry points the game calls (glBegin, glLightfv, glFogf,
// glTexEnvi, client-side arrays, matrix stacks, ...) are routed to a small
// emulation layer in OGL_Compat.c that tracks the fixed-function state and
// draws with shaders.
//
// Game code keeps calling the familiar GL 1.x names; this header maps them
// to the OGLC_ implementations.
//

#pragma once

#include <SDL3/SDL.h>

#if defined(__ANDROID__) || defined(__IOS__) || defined(__TVOS__) || defined(OTTO_USE_GLES3)
	#define OTTO_GLES3 1
#else
	#define OTTO_GLES3 0
#endif

#if OTTO_GLES3
	#define OTTO_USE_GL_LOADER 0
	#if defined(OTTO_IOS_ANGLE)
		#include <GLES3/gl3.h>
	#elif defined(__IOS__) || defined(__TVOS__)
		#define GLES_SILENCE_DEPRECATION 1
		#include <OpenGLES/ES3/gl.h>
	#else
		#include <GLES3/gl3.h>
	#endif
#elif defined(__APPLE__)
	#define OTTO_USE_GL_LOADER 0
	#define GL_SILENCE_DEPRECATION 1
	#include <OpenGL/gl3.h>
#else
	#define OTTO_USE_GL_LOADER 1
	#include <SDL3/SDL_opengl.h>
#endif

/****************************/
/*    LEGACY ENUMS          */
/****************************/
//
// Exact Khronos values for the fixed-function enums that the game passes to
// the emulation layer (and that appear in on-disk BG3D/sprite headers).
// Core and ES headers omit them.
//

#ifndef GL_QUADS
#define GL_QUADS							0x0007
#endif
#ifndef GL_QUAD_STRIP
#define GL_QUAD_STRIP						0x0008
#endif
#ifndef GL_POLYGON
#define GL_POLYGON							0x0009
#endif

#ifndef GL_CURRENT_COLOR
#define GL_CURRENT_COLOR					0x0B00
#endif
#ifndef GL_CURRENT_NORMAL
#define GL_CURRENT_NORMAL					0x0B02
#endif
#ifndef GL_CURRENT_TEXTURE_COORDS
#define GL_CURRENT_TEXTURE_COORDS			0x0B03
#endif

#ifndef GL_LIGHTING
#define GL_LIGHTING							0x0B50
#endif
#ifndef GL_LIGHT_MODEL_LOCAL_VIEWER
#define GL_LIGHT_MODEL_LOCAL_VIEWER			0x0B51
#endif
#ifndef GL_LIGHT_MODEL_TWO_SIDE
#define GL_LIGHT_MODEL_TWO_SIDE				0x0B52
#endif
#ifndef GL_LIGHT_MODEL_AMBIENT
#define GL_LIGHT_MODEL_AMBIENT				0x0B53
#endif
#ifndef GL_SHADE_MODEL
#define GL_SHADE_MODEL						0x0B54
#endif
#ifndef GL_COLOR_MATERIAL
#define GL_COLOR_MATERIAL					0x0B57
#endif
#ifndef GL_EXP
#define GL_EXP								0x0800
#endif
#ifndef GL_EXP2
#define GL_EXP2								0x0801
#endif
#ifndef GL_FOG
#define GL_FOG								0x0B60
#endif
#ifndef GL_FOG_INDEX
#define GL_FOG_INDEX						0x0B61
#endif
#ifndef GL_FOG_DENSITY
#define GL_FOG_DENSITY						0x0B62
#endif
#ifndef GL_FOG_START
#define GL_FOG_START						0x0B63
#endif
#ifndef GL_FOG_END
#define GL_FOG_END							0x0B64
#endif
#ifndef GL_FOG_MODE
#define GL_FOG_MODE							0x0B65
#endif
#ifndef GL_FOG_COLOR
#define GL_FOG_COLOR						0x0B66
#endif
#ifndef GL_NORMALIZE
#define GL_NORMALIZE						0x0BA1
#endif
#ifndef GL_MATRIX_MODE
#define GL_MATRIX_MODE						0x0BA0
#endif
#ifndef GL_MODELVIEW_MATRIX
#define GL_MODELVIEW_MATRIX					0x0BA6
#endif
#ifndef GL_PROJECTION_MATRIX
#define GL_PROJECTION_MATRIX				0x0BA7
#endif
#ifndef GL_TEXTURE_MATRIX
#define GL_TEXTURE_MATRIX					0x0BA8
#endif
#ifndef GL_ALPHA_TEST
#define GL_ALPHA_TEST						0x0BC0
#endif
#ifndef GL_ALPHA_TEST_FUNC
#define GL_ALPHA_TEST_FUNC					0x0BC1
#endif
#ifndef GL_ALPHA_TEST_REF
#define GL_ALPHA_TEST_REF					0x0BC2
#endif
#ifndef GL_BLEND_DST
#define GL_BLEND_DST						0x0BE0
#endif
#ifndef GL_BLEND_SRC
#define GL_BLEND_SRC						0x0BE1
#endif
#ifndef GL_PERSPECTIVE_CORRECTION_HINT
#define GL_PERSPECTIVE_CORRECTION_HINT		0x0C50
#endif
#ifndef GL_POINT_SMOOTH_HINT
#define GL_POINT_SMOOTH_HINT				0x0C51
#endif
#ifndef GL_FOG_HINT
#define GL_FOG_HINT							0x0C54
#endif
#ifndef GL_TEXTURE_GEN_S
#define GL_TEXTURE_GEN_S					0x0C60
#endif
#ifndef GL_TEXTURE_GEN_T
#define GL_TEXTURE_GEN_T					0x0C61
#endif
#ifndef GL_TEXTURE_GEN_R
#define GL_TEXTURE_GEN_R					0x0C62
#endif
#ifndef GL_TEXTURE_GEN_Q
#define GL_TEXTURE_GEN_Q					0x0C63
#endif

#ifndef GL_AMBIENT
#define GL_AMBIENT							0x1200
#endif
#ifndef GL_DIFFUSE
#define GL_DIFFUSE							0x1201
#endif
#ifndef GL_SPECULAR
#define GL_SPECULAR							0x1202
#endif
#ifndef GL_POSITION
#define GL_POSITION							0x1203
#endif
#ifndef GL_SPOT_DIRECTION
#define GL_SPOT_DIRECTION					0x1204
#endif
#ifndef GL_EMISSION
#define GL_EMISSION							0x1600
#endif
#ifndef GL_SHININESS
#define GL_SHININESS						0x1601
#endif
#ifndef GL_AMBIENT_AND_DIFFUSE
#define GL_AMBIENT_AND_DIFFUSE				0x1602
#endif

#ifndef GL_MODELVIEW
#define GL_MODELVIEW						0x1700
#endif
#ifndef GL_PROJECTION
#define GL_PROJECTION						0x1701
#endif
#ifndef GL_TEXTURE
#define GL_TEXTURE							0x1702
#endif

#ifndef GL_POINT
#define GL_POINT							0x1B00
#endif
#ifndef GL_LINE
#define GL_LINE								0x1B01
#endif
#ifndef GL_FILL
#define GL_FILL								0x1B02
#endif
#ifndef GL_FLAT
#define GL_FLAT								0x1D00
#endif
#ifndef GL_SMOOTH
#define GL_SMOOTH							0x1D01
#endif

#ifndef GL_S
#define GL_S								0x2000
#endif
#ifndef GL_T
#define GL_T								0x2001
#endif
#ifndef GL_R
#define GL_R								0x2002
#endif
#ifndef GL_Q
#define GL_Q								0x2003
#endif
#ifndef GL_MODULATE
#define GL_MODULATE							0x2100
#endif
#ifndef GL_DECAL
#define GL_DECAL							0x2101
#endif
#ifndef GL_TEXTURE_ENV_MODE
#define GL_TEXTURE_ENV_MODE					0x2200
#endif
#ifndef GL_TEXTURE_ENV_COLOR
#define GL_TEXTURE_ENV_COLOR				0x2201
#endif
#ifndef GL_TEXTURE_ENV
#define GL_TEXTURE_ENV						0x2300
#endif
#ifndef GL_EYE_LINEAR
#define GL_EYE_LINEAR						0x2400
#endif
#ifndef GL_OBJECT_LINEAR
#define GL_OBJECT_LINEAR					0x2401
#endif
#ifndef GL_SPHERE_MAP
#define GL_SPHERE_MAP						0x2402
#endif
#ifndef GL_TEXTURE_GEN_MODE
#define GL_TEXTURE_GEN_MODE					0x2500
#endif
#ifndef GL_OBJECT_PLANE
#define GL_OBJECT_PLANE						0x2501
#endif
#ifndef GL_EYE_PLANE
#define GL_EYE_PLANE						0x2502
#endif
#ifndef GL_CLAMP
#define GL_CLAMP							0x2900
#endif
#ifndef GL_ADD
#define GL_ADD								0x0104
#endif

#ifndef GL_LIGHT0
#define GL_LIGHT0							0x4000
#endif

#ifndef GL_RESCALE_NORMAL
#define GL_RESCALE_NORMAL					0x803A
#endif
#ifndef GL_VERTEX_ARRAY
#define GL_VERTEX_ARRAY						0x8074
#endif
#ifndef GL_NORMAL_ARRAY
#define GL_NORMAL_ARRAY						0x8075
#endif
#ifndef GL_COLOR_ARRAY
#define GL_COLOR_ARRAY						0x8076
#endif
#ifndef GL_TEXTURE_COORD_ARRAY
#define GL_TEXTURE_COORD_ARRAY				0x8078
#endif

#ifndef GL_BGR
#define GL_BGR								0x80E0
#endif
#ifndef GL_BGRA
#define GL_BGRA								0x80E1
#endif
#ifndef GL_BGRA_EXT
#define GL_BGRA_EXT							GL_BGRA
#endif
#ifndef GL_RGB5
#define GL_RGB5								0x8050
#endif
#ifndef GL_RGB5_A1
#define GL_RGB5_A1							0x8057
#endif
#ifndef GL_UNSIGNED_INT_8_8_8_8
#define GL_UNSIGNED_INT_8_8_8_8				0x8035
#endif
#ifndef GL_UNSIGNED_SHORT_1_5_5_5_REV
#define GL_UNSIGNED_SHORT_1_5_5_5_REV		0x8366
#endif
#ifndef GL_UNSIGNED_INT_8_8_8_8_REV
#define GL_UNSIGNED_INT_8_8_8_8_REV			0x8367
#endif

#ifndef GL_CLIENT_ACTIVE_TEXTURE
#define GL_CLIENT_ACTIVE_TEXTURE			0x84E1
#endif
#ifndef GL_TEXTURE0_ARB
#define GL_TEXTURE0_ARB						GL_TEXTURE0
#endif
#ifndef GL_TEXTURE1_ARB
#define GL_TEXTURE1_ARB						GL_TEXTURE1
#endif

#ifndef GL_COMBINE
#define GL_COMBINE							0x8570
#endif
#ifndef GL_COMBINE_RGB
#define GL_COMBINE_RGB						0x8571
#endif
#ifndef GL_COMBINE_ALPHA
#define GL_COMBINE_ALPHA					0x8572
#endif
#ifndef GL_ADD_SIGNED
#define GL_ADD_SIGNED						0x8574
#endif
#ifndef GL_INTERPOLATE
#define GL_INTERPOLATE						0x8575
#endif
#ifndef GL_SUBTRACT
#define GL_SUBTRACT							0x84E7
#endif
#ifndef GL_COMBINE_EXT
#define GL_COMBINE_EXT						GL_COMBINE
#endif
#ifndef GL_COMBINE_RGB_EXT
#define GL_COMBINE_RGB_EXT					GL_COMBINE_RGB
#endif
#ifndef GL_COMBINE_ALPHA_EXT
#define GL_COMBINE_ALPHA_EXT				GL_COMBINE_ALPHA
#endif

#ifndef GL_MULTISAMPLE
#define GL_MULTISAMPLE						0x809D
#endif

/****************************/
/*    EMULATION LAYER       */
/****************************/

#ifdef __cplusplus
extern "C" {
#endif

bool OGLC_Init(void);										// call once a context is current
void OGLC_Shutdown(void);									// call before the context is destroyed
void OGLC_SetTextureOpaque(GLuint textureName, bool opaque);	// lets the opaque shader skip alpha tests
const char* OGLC_GetProfileName(void);

void OGLC_Begin(GLenum mode);
void OGLC_End(void);
void OGLC_Vertex2f(GLfloat x, GLfloat y);
void OGLC_Vertex3f(GLfloat x, GLfloat y, GLfloat z);
void OGLC_Vertex3fv(const GLfloat* v);
void OGLC_TexCoord2f(GLfloat s, GLfloat t);
void OGLC_TexCoord2fv(const GLfloat* v);
void OGLC_Normal3f(GLfloat x, GLfloat y, GLfloat z);
void OGLC_Normal3fv(const GLfloat* v);
void OGLC_Color3f(GLfloat r, GLfloat g, GLfloat b);
void OGLC_Color4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a);
void OGLC_Color4fv(const GLfloat* v);

void OGLC_MatrixMode(GLenum mode);
void OGLC_LoadIdentity(void);
void OGLC_LoadMatrixf(const GLfloat* m);
void OGLC_MultMatrixf(const GLfloat* m);
void OGLC_PushMatrix(void);
void OGLC_PopMatrix(void);
void OGLC_Translatef(GLfloat x, GLfloat y, GLfloat z);
void OGLC_Rotatef(GLfloat angle, GLfloat x, GLfloat y, GLfloat z);
void OGLC_Scalef(GLfloat x, GLfloat y, GLfloat z);
void OGLC_Ortho(double left, double right, double bottom, double top, double zNear, double zFar);
void OGLC_Frustum(double left, double right, double bottom, double top, double zNear, double zFar);

void OGLC_Enable(GLenum cap);
void OGLC_Disable(GLenum cap);
GLboolean OGLC_IsEnabled(GLenum cap);
void OGLC_EnableClientState(GLenum array);
void OGLC_DisableClientState(GLenum array);
void OGLC_VertexPointer(GLint size, GLenum type, GLsizei stride, const void* ptr);
void OGLC_NormalPointer(GLenum type, GLsizei stride, const void* ptr);
void OGLC_ColorPointer(GLint size, GLenum type, GLsizei stride, const void* ptr);
void OGLC_TexCoordPointer(GLint size, GLenum type, GLsizei stride, const void* ptr);
void OGLC_DrawElements(GLenum mode, GLsizei count, GLenum type, const void* indices);
void OGLC_DrawArrays(GLenum mode, GLint first, GLsizei count);
void OGLC_LockArrays(GLint first, GLsizei count);
void OGLC_UnlockArrays(void);

void OGLC_ActiveTexture(GLenum texture);
void OGLC_ClientActiveTexture(GLenum texture);
void OGLC_BindTexture(GLenum target, GLuint texture);
void OGLC_DeleteTextures(GLsizei n, const GLuint* textures);
void OGLC_TexParameteri(GLenum target, GLenum pname, GLint param);
void OGLC_TexParameterf(GLenum target, GLenum pname, GLfloat param);
void OGLC_TexEnvi(GLenum target, GLenum pname, GLint param);
void OGLC_TexEnvfv(GLenum target, GLenum pname, const GLfloat* params);
void OGLC_TexGeni(GLenum coord, GLenum pname, GLint param);
void OGLC_TexGenfv(GLenum coord, GLenum pname, const GLfloat* params);

void OGLC_Lightfv(GLenum light, GLenum pname, const GLfloat* params);
void OGLC_LightModelfv(GLenum pname, const GLfloat* params);
void OGLC_Materialfv(GLenum face, GLenum pname, const GLfloat* params);
void OGLC_ColorMaterial(GLenum face, GLenum mode);
void OGLC_ShadeModel(GLenum mode);
void OGLC_AlphaFunc(GLenum func, GLfloat ref);
void OGLC_Fogf(GLenum pname, GLfloat param);
void OGLC_Fogi(GLenum pname, GLint param);
void OGLC_Fogfv(GLenum pname, const GLfloat* params);
void OGLC_Hint(GLenum target, GLenum mode);
void OGLC_LineWidth(GLfloat width);
void OGLC_PolygonMode(GLenum face, GLenum mode);
void OGLC_BlendFunc(GLenum sfactor, GLenum dfactor);
void OGLC_DepthMask(GLboolean flag);
void OGLC_ColorMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a);

void OGLC_GetFloatv(GLenum pname, GLfloat* data);
void OGLC_GetIntegerv(GLenum pname, GLint* data);
void OGLC_GetBooleanv(GLenum pname, GLboolean* data);

#ifdef __cplusplus
}
#endif

#ifndef OGLC_IMPLEMENTATION

#define glBegin						OGLC_Begin
#define glEnd						OGLC_End
#define glVertex2f					OGLC_Vertex2f
#define glVertex3f					OGLC_Vertex3f
#define glVertex3fv					OGLC_Vertex3fv
#define glTexCoord2f				OGLC_TexCoord2f
#define glTexCoord2fv				OGLC_TexCoord2fv
#define glNormal3f					OGLC_Normal3f
#define glNormal3fv					OGLC_Normal3fv
#define glColor3f					OGLC_Color3f
#define glColor4f					OGLC_Color4f
#define glColor4fv					OGLC_Color4fv

#define glMatrixMode				OGLC_MatrixMode
#define glLoadIdentity				OGLC_LoadIdentity
#define glLoadMatrixf				OGLC_LoadMatrixf
#define glMultMatrixf				OGLC_MultMatrixf
#define glPushMatrix				OGLC_PushMatrix
#define glPopMatrix					OGLC_PopMatrix
#define glTranslatef				OGLC_Translatef
#define glRotatef					OGLC_Rotatef
#define glScalef					OGLC_Scalef
#define glOrtho						OGLC_Ortho
#define glFrustum					OGLC_Frustum

#define glEnable					OGLC_Enable
#define glDisable					OGLC_Disable
#define glIsEnabled					OGLC_IsEnabled
#define glEnableClientState			OGLC_EnableClientState
#define glDisableClientState		OGLC_DisableClientState
#define glVertexPointer				OGLC_VertexPointer
#define glNormalPointer				OGLC_NormalPointer
#define glColorPointer				OGLC_ColorPointer
#define glTexCoordPointer			OGLC_TexCoordPointer
#define glDrawElements				OGLC_DrawElements
#define glDrawArrays				OGLC_DrawArrays
#define glLockArraysEXT				OGLC_LockArrays
#define glUnlockArraysEXT			OGLC_UnlockArrays

#define glActiveTexture				OGLC_ActiveTexture
#define glActiveTextureARB			OGLC_ActiveTexture
#define glClientActiveTexture		OGLC_ClientActiveTexture
#define glClientActiveTextureARB	OGLC_ClientActiveTexture
#define glBindTexture				OGLC_BindTexture
#define glDeleteTextures			OGLC_DeleteTextures
#define glTexParameteri				OGLC_TexParameteri
#define glTexParameterf				OGLC_TexParameterf
#define glTexEnvi					OGLC_TexEnvi
#define glTexEnvfv					OGLC_TexEnvfv
#define glTexGeni					OGLC_TexGeni
#define glTexGenfv					OGLC_TexGenfv

#define glLightfv					OGLC_Lightfv
#define glLightModelfv				OGLC_LightModelfv
#define glMaterialfv				OGLC_Materialfv
#define glColorMaterial				OGLC_ColorMaterial
#define glShadeModel				OGLC_ShadeModel
#define glAlphaFunc					OGLC_AlphaFunc
#define glFogf						OGLC_Fogf
#define glFogi						OGLC_Fogi
#define glFogfv						OGLC_Fogfv
#define glHint						OGLC_Hint
#define glLineWidth					OGLC_LineWidth
#define glPolygonMode				OGLC_PolygonMode
#define glBlendFunc					OGLC_BlendFunc
#define glDepthMask					OGLC_DepthMask
#define glColorMask					OGLC_ColorMask

#define glGetFloatv					OGLC_GetFloatv
#define glGetIntegerv				OGLC_GetIntegerv
#define glGetBooleanv				OGLC_GetBooleanv

#endif // OGLC_IMPLEMENTATION
