//
// OGL_Compat.c
//
// Fixed-function OpenGL emulation on top of OpenGL ES 3.0 / Desktop GL 3.3 Core.
//
// Otto Matic's renderer was written against OpenGL 1.x: immediate mode,
// client-side vertex arrays, matrix stacks, per-vertex lighting, linear fog,
// alpha test, and two texture units with sphere-map texgen and
// GL_COMBINE/GL_ADD. This file tracks that state exactly as the legacy API
// defines it and draws with a pair of shader programs (one with the alpha
// test compiled in, one without so that opaque draws keep early-z on tiled
// mobile GPUs). Real GL state that still exists in modern profiles (blending,
// culling, depth, color masks, textures) is passed straight through.
//

#define OGLC_IMPLEMENTATION 1
#include "ogl_gl.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

/****************************/
/*    GL LOADER             */
/****************************/

#if OTTO_USE_GL_LOADER

#define OGLC_GL_PROC_LIST(X)                                                    \
	X(PFNGLACTIVETEXTUREPROC,				glActiveTexture)                    \
	X(PFNGLGENBUFFERSPROC,					glGenBuffers)                       \
	X(PFNGLDELETEBUFFERSPROC,				glDeleteBuffers)                    \
	X(PFNGLBINDBUFFERPROC,					glBindBuffer)                       \
	X(PFNGLBUFFERDATAPROC,					glBufferData)                       \
	X(PFNGLBUFFERSUBDATAPROC,				glBufferSubData)                    \
	X(PFNGLGENVERTEXARRAYSPROC,				glGenVertexArrays)                  \
	X(PFNGLDELETEVERTEXARRAYSPROC,			glDeleteVertexArrays)               \
	X(PFNGLBINDVERTEXARRAYPROC,				glBindVertexArray)                  \
	X(PFNGLENABLEVERTEXATTRIBARRAYPROC,		glEnableVertexAttribArray)          \
	X(PFNGLDISABLEVERTEXATTRIBARRAYPROC,	glDisableVertexAttribArray)         \
	X(PFNGLVERTEXATTRIBPOINTERPROC,			glVertexAttribPointer)              \
	X(PFNGLVERTEXATTRIB4FVPROC,				glVertexAttrib4fv)                  \
	X(PFNGLCREATESHADERPROC,				glCreateShader)                     \
	X(PFNGLDELETESHADERPROC,				glDeleteShader)                     \
	X(PFNGLSHADERSOURCEPROC,				glShaderSource)                     \
	X(PFNGLCOMPILESHADERPROC,				glCompileShader)                    \
	X(PFNGLGETSHADERIVPROC,					glGetShaderiv)                      \
	X(PFNGLGETSHADERINFOLOGPROC,			glGetShaderInfoLog)                 \
	X(PFNGLCREATEPROGRAMPROC,				glCreateProgram)                    \
	X(PFNGLDELETEPROGRAMPROC,				glDeleteProgram)                    \
	X(PFNGLATTACHSHADERPROC,				glAttachShader)                     \
	X(PFNGLLINKPROGRAMPROC,					glLinkProgram)                      \
	X(PFNGLUSEPROGRAMPROC,					glUseProgram)                       \
	X(PFNGLGETPROGRAMIVPROC,				glGetProgramiv)                     \
	X(PFNGLGETPROGRAMINFOLOGPROC,			glGetProgramInfoLog)                \
	X(PFNGLGETUNIFORMLOCATIONPROC,			glGetUniformLocation)               \
	X(PFNGLUNIFORM1IPROC,					glUniform1i)                        \
	X(PFNGLUNIFORM2IPROC,					glUniform2i)                        \
	X(PFNGLUNIFORM1FPROC,					glUniform1f)                        \
	X(PFNGLUNIFORM3FVPROC,					glUniform3fv)                       \
	X(PFNGLUNIFORM4FVPROC,					glUniform4fv)                       \
	X(PFNGLUNIFORMMATRIX3FVPROC,			glUniformMatrix3fv)                 \
	X(PFNGLUNIFORMMATRIX4FVPROC,			glUniformMatrix4fv)

#define OGLC_DEFINE_PROC(type, name) static type oglc_##name = NULL;
OGLC_GL_PROC_LIST(OGLC_DEFINE_PROC)
#undef OGLC_DEFINE_PROC

#define glActiveTexture				oglc_glActiveTexture
#define glGenBuffers				oglc_glGenBuffers
#define glDeleteBuffers				oglc_glDeleteBuffers
#define glBindBuffer				oglc_glBindBuffer
#define glBufferData				oglc_glBufferData
#define glBufferSubData				oglc_glBufferSubData
#define glGenVertexArrays			oglc_glGenVertexArrays
#define glDeleteVertexArrays		oglc_glDeleteVertexArrays
#define glBindVertexArray			oglc_glBindVertexArray
#define glEnableVertexAttribArray	oglc_glEnableVertexAttribArray
#define glDisableVertexAttribArray	oglc_glDisableVertexAttribArray
#define glVertexAttribPointer		oglc_glVertexAttribPointer
#define glVertexAttrib4fv			oglc_glVertexAttrib4fv
#define glCreateShader				oglc_glCreateShader
#define glDeleteShader				oglc_glDeleteShader
#define glShaderSource				oglc_glShaderSource
#define glCompileShader				oglc_glCompileShader
#define glGetShaderiv				oglc_glGetShaderiv
#define glGetShaderInfoLog			oglc_glGetShaderInfoLog
#define glCreateProgram				oglc_glCreateProgram
#define glDeleteProgram				oglc_glDeleteProgram
#define glAttachShader				oglc_glAttachShader
#define glLinkProgram				oglc_glLinkProgram
#define glUseProgram				oglc_glUseProgram
#define glGetProgramiv				oglc_glGetProgramiv
#define glGetProgramInfoLog			oglc_glGetProgramInfoLog
#define glGetUniformLocation		oglc_glGetUniformLocation
#define glUniform1i					oglc_glUniform1i
#define glUniform2i					oglc_glUniform2i
#define glUniform1f					oglc_glUniform1f
#define glUniform3fv				oglc_glUniform3fv
#define glUniform4fv				oglc_glUniform4fv
#define glUniformMatrix3fv			oglc_glUniformMatrix3fv
#define glUniformMatrix4fv			oglc_glUniformMatrix4fv

static bool LoadGLFunctions(void)
{
	bool ok = true;

#define OGLC_LOAD_PROC(type, name)															\
	do {																					\
		SDL_FunctionPointer proc = SDL_GL_GetProcAddress(#name);							\
		if (!proc)																			\
		{																					\
			SDL_LogError(SDL_LOG_CATEGORY_RENDER, "OGLC: missing OpenGL symbol %s", #name);	\
			ok = false;																		\
		}																					\
		oglc_##name = (type) proc;															\
	} while (0);

	OGLC_GL_PROC_LIST(OGLC_LOAD_PROC)
#undef OGLC_LOAD_PROC

	return ok;
}

#else

static bool LoadGLFunctions(void) { return true; }

#endif

/****************************/
/*    CONSTANTS             */
/****************************/

#define MAX_LIGHTS				8
#define MAX_UNITS				2
#define MODELVIEW_STACK_DEPTH	32
#define PROJECTION_STACK_DEPTH	4
#define TEXTURE_STACK_DEPTH		4

#define INITIAL_STREAM_VBO_BYTES	(4u * 1024u * 1024u)
#define INITIAL_STREAM_EBO_BYTES	(1u * 1024u * 1024u)

enum
{
	kAttrib_Position	= 0,
	kAttrib_Normal		= 1,
	kAttrib_Color		= 2,
	kAttrib_TexCoord0	= 3,
	kAttrib_TexCoord1	= 4,
	kNumAttribs
};

enum
{
	kProgram_Opaque,
	kProgram_AlphaTest,
	kNumPrograms
};

enum
{
	kEnv_Modulate	= 0,
	kEnv_Replace	= 1,
	kEnv_Decal		= 2,
	kEnv_Blend		= 3,
	kEnv_Add		= 4,
	kEnv_Combine	= 5,
};

enum
{
	kCombine_Replace	= 0,
	kCombine_Modulate	= 1,
	kCombine_Add		= 2,
	kCombine_AddSigned	= 3,
	kCombine_Subtract	= 4,
};

enum
{
	kTexGen_None		= 0,
	kTexGen_ObjectLinear= 1,
	kTexGen_EyeLinear	= 2,
	kTexGen_SphereMap	= 3,
};

enum
{
	kColorMaterial_None				= 0,
	kColorMaterial_AmbientAndDiffuse= 1,
	kColorMaterial_Ambient			= 2,
	kColorMaterial_Diffuse			= 3,
	kColorMaterial_Emission			= 4,
};

// Uniform slots
enum
{
	kU_ModelView,
	kU_Projection,
	kU_NormalMatrix,
	kU_TexMatrix0,
	kU_TexMatrix1,
	kU_Lighting,
	kU_Normalize,
	kU_NeedNormal,
	kU_ColorMaterial,
	kU_MatAmbient,
	kU_MatDiffuse,
	kU_MatEmission,
	kU_AmbientLight,
	kU_NumLights,
	kU_TexGen0,
	kU_TexGen1,
	kU_TexPlaneS0,
	kU_TexPlaneT0,
	kU_TexPlaneS1,
	kU_TexPlaneT1,
	kU_TexEnable0,
	kU_TexEnable1,
	kU_TexEnv0,
	kU_TexEnv1,
	kU_TexCombine0,
	kU_TexCombine1,
	kU_EnvColor0,
	kU_EnvColor1,
	kU_FogMode,
	kU_FogParams,
	kU_FogColor,
	kU_AlphaFunc,
	kU_AlphaRef,
	kU_Sampler0,
	kU_Sampler1,
	kNumUniforms
};

static const char* const kUniformNames[kNumUniforms] =
{
	[kU_ModelView]		= "uModelView",
	[kU_Projection]		= "uProjection",
	[kU_NormalMatrix]	= "uNormalMatrix",
	[kU_TexMatrix0]		= "uTexMatrix0",
	[kU_TexMatrix1]		= "uTexMatrix1",
	[kU_Lighting]		= "uLighting",
	[kU_Normalize]		= "uNormalize",
	[kU_NeedNormal]		= "uNeedNormal",
	[kU_ColorMaterial]	= "uColorMaterial",
	[kU_MatAmbient]		= "uMatAmbient",
	[kU_MatDiffuse]		= "uMatDiffuse",
	[kU_MatEmission]	= "uMatEmission",
	[kU_AmbientLight]	= "uAmbientLight",
	[kU_NumLights]		= "uNumLights",
	[kU_TexGen0]		= "uTexGen0",
	[kU_TexGen1]		= "uTexGen1",
	[kU_TexPlaneS0]		= "uTexPlaneS0",
	[kU_TexPlaneT0]		= "uTexPlaneT0",
	[kU_TexPlaneS1]		= "uTexPlaneS1",
	[kU_TexPlaneT1]		= "uTexPlaneT1",
	[kU_TexEnable0]		= "uTexEnable0",
	[kU_TexEnable1]		= "uTexEnable1",
	[kU_TexEnv0]		= "uTexEnv0",
	[kU_TexEnv1]		= "uTexEnv1",
	[kU_TexCombine0]	= "uTexCombine0",
	[kU_TexCombine1]	= "uTexCombine1",
	[kU_EnvColor0]		= "uEnvColor0",
	[kU_EnvColor1]		= "uEnvColor1",
	[kU_FogMode]		= "uFogMode",
	[kU_FogParams]		= "uFogParams",
	[kU_FogColor]		= "uFogColor",
	[kU_AlphaFunc]		= "uAlphaFunc",
	[kU_AlphaRef]		= "uAlphaRef",
	[kU_Sampler0]		= "uSampler0",
	[kU_Sampler1]		= "uSampler1",
};

/****************************/
/*    TYPES                 */
/****************************/

typedef struct
{
	GLfloat m[16];						// column-major, as OpenGL expects
} Mat4;

typedef struct
{
	bool			enabled;
	GLint			size;
	GLenum			type;
	GLsizei			stride;
	const void*		ptr;
} ClientArray;

typedef struct
{
	bool			enabled;
	GLfloat			ambient[4];
	GLfloat			diffuse[4];
	GLfloat			positionEye[4];		// transformed by the modelview at specification time
} Light;

typedef struct
{
	bool			tex2D;
	bool			genEnabled[2];		// S, T
	GLenum			genMode[2];
	GLfloat			objectPlane[2][4];
	GLfloat			eyePlane[2][4];		// already multiplied by the inverse modelview
	GLenum			envMode;
	GLenum			combineRGB;
	GLenum			combineAlpha;
	GLfloat			envColor[4];
	GLuint			boundTexture;
	Mat4			matrixStack[TEXTURE_STACK_DEPTH];
	int				matrixTop;
	ClientArray		texCoordArray;
	GLfloat			currentTexCoord[4];
} TexUnit;

typedef struct
{
	GLfloat			pos[4];
	GLfloat			normal[3];
	GLfloat			color[4];
	GLfloat			tex0[4];
} ImmediateVertex;

typedef union
{
	GLint			i[4];
	GLfloat			f[16];
} UniformValue;

typedef struct
{
	GLuint			program;
	GLint			loc[kNumUniforms];
	GLint			locLightDir;
	GLint			locLightDiffuse;
	bool			valid[kNumUniforms];
	UniformValue	cache[kNumUniforms];
	uint32_t		lightSerial;		// serial of the light arrays last uploaded
} Program;

/****************************/
/*    STATE                 */
/****************************/

static bool			gInitialized = false;

static Mat4			gModelViewStack[MODELVIEW_STACK_DEPTH];
static int			gModelViewTop = 0;
static Mat4			gProjectionStack[PROJECTION_STACK_DEPTH];
static int			gProjectionTop = 0;
static GLenum		gMatrixMode = GL_MODELVIEW;
static uint32_t		gModelViewSerial = 1;

static GLfloat		gNormalMatrix[9];
static uint32_t		gNormalMatrixSerial = 0;

static TexUnit		gUnits[MAX_UNITS];
static int			gActiveUnit = 0;
static int			gClientActiveUnit = 0;

static ClientArray	gVertexArray;
static ClientArray	gNormalArray;
static ClientArray	gColorArray;

static GLfloat		gCurrentColor[4] = {1,1,1,1};
static GLfloat		gCurrentNormal[3] = {0,0,1};

static bool			gLighting = false;
static bool			gNormalize = false;
static bool			gRescaleNormal = false;
static bool			gColorMaterialEnabled = false;
static GLenum		gColorMaterialMode = GL_AMBIENT_AND_DIFFUSE;
static GLfloat		gMatAmbient[4]	= {0.2f, 0.2f, 0.2f, 1.0f};
static GLfloat		gMatDiffuse[4]	= {0.8f, 0.8f, 0.8f, 1.0f};
static GLfloat		gMatEmission[4]	= {0.0f, 0.0f, 0.0f, 1.0f};
static GLfloat		gSceneAmbient[4]= {0.2f, 0.2f, 0.2f, 1.0f};
static Light		gLights[MAX_LIGHTS];
static uint32_t		gLightSerial = 1;

static int			gPackedNumLights = 0;
static GLfloat		gPackedLightDir[MAX_LIGHTS * 3];
static GLfloat		gPackedLightDiffuse[MAX_LIGHTS * 3];
static GLfloat		gPackedAmbient[3];
static uint32_t		gPackedLightSerial = 0;

static bool			gFog = false;
static GLenum		gFogMode = GL_EXP;
static GLfloat		gFogDensity = 1.0f;
static GLfloat		gFogStart = 0.0f;
static GLfloat		gFogEnd = 1.0f;
static GLfloat		gFogColor[4] = {0,0,0,0};

static bool			gAlphaTest = false;
static GLenum		gAlphaFunc = GL_ALWAYS;
static GLfloat		gAlphaRef = 0.0f;

static bool			gBlend = false;
static bool			gCullFace = false;
static bool			gDepthTest = false;
static bool			gScissorTest = false;
static bool			gStencilTest = false;
static bool			gDither = true;
static bool			gPolygonOffsetFill = false;
static bool			gMultisample = true;
static GLenum		gBlendSrc = GL_ONE;
static GLenum		gBlendDst = GL_ZERO;
static GLboolean	gDepthMask = GL_TRUE;
static GLboolean	gColorMaskState[4] = {GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE};
static GLenum		gPolygonMode = GL_FILL;

// Immediate mode
static bool				gInBeginEnd = false;
static GLenum			gImmediateMode = GL_TRIANGLES;
static ImmediateVertex*	gImmediateVerts = NULL;
static size_t			gImmediateCount = 0;
static size_t			gImmediateCapacity = 0;

// Scratch index buffer
static GLuint*			gScratchIndices = NULL;
static size_t			gScratchIndexCapacity = 0;

// Opaque-texture tracking
static uint8_t*			gTextureOpaque = NULL;
static size_t			gTextureOpaqueCapacity = 0;

// GPU objects
static Program			gPrograms[kNumPrograms];
static int				gBoundProgram = -1;
static GLuint			gVAO = 0;
static GLuint			gStreamVBO = 0;
static GLuint			gStreamEBO = 0;
static size_t			gStreamVBOCapacity = 0;
static size_t			gStreamVBOOffset = 0;
static size_t			gStreamEBOCapacity = 0;
static size_t			gStreamEBOOffset = 0;
static bool				gAttribArrayEnabled[kNumAttribs];
static GLfloat			gAttribCurrent[kNumAttribs][4];
static bool				gAttribCurrentValid[kNumAttribs];

/****************************/
/*    SHADERS               */
/****************************/

#if OTTO_GLES3
	#define OGLC_SHADER_HEADER "#version 300 es\nprecision highp float;\nprecision highp int;\n"
#else
	#define OGLC_SHADER_HEADER "#version 330 core\n"
#endif

static const char* const kVertexShaderBody =
	"layout(location = 0) in vec4 aPosition;\n"
	"layout(location = 1) in vec3 aNormal;\n"
	"layout(location = 2) in vec4 aColor;\n"
	"layout(location = 3) in vec4 aTexCoord0;\n"
	"layout(location = 4) in vec4 aTexCoord1;\n"
	"uniform mat4 uModelView;\n"
	"uniform mat4 uProjection;\n"
	"uniform mat3 uNormalMatrix;\n"
	"uniform mat4 uTexMatrix0;\n"
	"uniform mat4 uTexMatrix1;\n"
	"uniform int uLighting;\n"
	"uniform int uNormalize;\n"
	"uniform int uNeedNormal;\n"
	"uniform int uColorMaterial;\n"
	"uniform vec4 uMatAmbient;\n"
	"uniform vec4 uMatDiffuse;\n"
	"uniform vec4 uMatEmission;\n"
	"uniform vec3 uAmbientLight;\n"
	"uniform int uNumLights;\n"
	"uniform vec3 uLightDir[8];\n"
	"uniform vec3 uLightDiffuse[8];\n"
	"uniform ivec2 uTexGen0;\n"
	"uniform ivec2 uTexGen1;\n"
	"uniform vec4 uTexPlaneS0;\n"
	"uniform vec4 uTexPlaneT0;\n"
	"uniform vec4 uTexPlaneS1;\n"
	"uniform vec4 uTexPlaneT1;\n"
	"out vec4 vColor;\n"
	"out vec2 vTexCoord0;\n"
	"out vec2 vTexCoord1;\n"
	"out float vFogCoord;\n"
	"vec2 SphereMap(vec3 eyePos, vec3 n) {\n"
	"  vec3 u = normalize(eyePos);\n"
	"  vec3 r = u - 2.0 * n * dot(n, u);\n"
	"  float m = 2.0 * sqrt(r.x * r.x + r.y * r.y + (r.z + 1.0) * (r.z + 1.0));\n"
	"  m = max(m, 1e-6);\n"
	"  return vec2(r.x / m + 0.5, r.y / m + 0.5);\n"
	"}\n"
	"float GenCoord(int mode, vec4 plane, vec4 obj, vec4 eye, float sphere, float original) {\n"
	"  if (mode == 1) return dot(plane, obj);\n"
	"  if (mode == 2) return dot(plane, eye);\n"
	"  if (mode == 3) return sphere;\n"
	"  return original;\n"
	"}\n"
	"vec4 GenTexCoord(ivec2 mode, vec4 planeS, vec4 planeT, vec4 tc, vec4 eye, vec3 n) {\n"
	"  if (mode.x == 0 && mode.y == 0) return tc;\n"
	"  vec2 sphere = (mode.x == 3 || mode.y == 3) ? SphereMap(eye.xyz, n) : vec2(0.0);\n"
	"  tc.x = GenCoord(mode.x, planeS, aPosition, eye, sphere.x, tc.x);\n"
	"  tc.y = GenCoord(mode.y, planeT, aPosition, eye, sphere.y, tc.y);\n"
	"  return tc;\n"
	"}\n"
	"void main() {\n"
	"  vec4 eye = uModelView * aPosition;\n"
	"  gl_Position = uProjection * eye;\n"
	"  vec3 n = vec3(0.0, 0.0, 1.0);\n"
	"  if (uNeedNormal != 0) {\n"
	"    n = uNormalMatrix * aNormal;\n"
	"    if (uNormalize != 0) {\n"
	"      float lenSq = dot(n, n);\n"
	"      if (lenSq > 0.0) n *= inversesqrt(lenSq);\n"
	"    }\n"
	"  }\n"
	"  vec4 color = aColor;\n"
	"  if (uLighting != 0) {\n"
	"    vec4 amb = (uColorMaterial == 1 || uColorMaterial == 2) ? aColor : uMatAmbient;\n"
	"    vec4 dif = (uColorMaterial == 1 || uColorMaterial == 3) ? aColor : uMatDiffuse;\n"
	"    vec3 emi = (uColorMaterial == 4) ? aColor.rgb : uMatEmission.rgb;\n"
	"    vec3 sum = emi + uAmbientLight * amb.rgb;\n"
	"    for (int i = 0; i < 8; i++) {\n"
	"      if (i >= uNumLights) break;\n"
	"      sum += max(dot(n, uLightDir[i]), 0.0) * uLightDiffuse[i] * dif.rgb;\n"
	"    }\n"
	"    color = vec4(sum, dif.a);\n"
	"  }\n"
	"  vColor = clamp(color, 0.0, 1.0);\n"
	"  vec4 tc0 = GenTexCoord(uTexGen0, uTexPlaneS0, uTexPlaneT0, aTexCoord0, eye, n);\n"
	"  vec4 tc1 = GenTexCoord(uTexGen1, uTexPlaneS1, uTexPlaneT1, aTexCoord1, eye, n);\n"
	"  vTexCoord0 = (uTexMatrix0 * tc0).xy;\n"
	"  vTexCoord1 = (uTexMatrix1 * tc1).xy;\n"
	"  vFogCoord = abs(eye.z);\n"
	"}\n";

// Compiled with OGLC_ALPHA_TEST defined to 0 and to 1.
static const char* const kFragmentShaderBody =
	"in vec4 vColor;\n"
	"in vec2 vTexCoord0;\n"
	"in vec2 vTexCoord1;\n"
	"in float vFogCoord;\n"
	"uniform sampler2D uSampler0;\n"
	"uniform sampler2D uSampler1;\n"
	"uniform int uTexEnable0;\n"
	"uniform int uTexEnable1;\n"
	"uniform int uTexEnv0;\n"
	"uniform int uTexEnv1;\n"
	"uniform ivec2 uTexCombine0;\n"
	"uniform ivec2 uTexCombine1;\n"
	"uniform vec4 uEnvColor0;\n"
	"uniform vec4 uEnvColor1;\n"
	"uniform int uFogMode;\n"
	"uniform vec3 uFogParams;\n"
	"uniform vec3 uFogColor;\n"
	"#if OGLC_ALPHA_TEST\n"
	"uniform int uAlphaFunc;\n"
	"uniform float uAlphaRef;\n"
	"#endif\n"
	"out vec4 oFragColor;\n"
	"vec3 CombineRGB(int op, vec3 t, vec3 p) {\n"
	"  if (op == 0) return t;\n"
	"  if (op == 2) return t + p;\n"
	"  if (op == 3) return t + p - 0.5;\n"
	"  if (op == 4) return t - p;\n"
	"  return t * p;\n"
	"}\n"
	"float CombineA(int op, float t, float p) {\n"
	"  if (op == 0) return t;\n"
	"  if (op == 2) return t + p;\n"
	"  if (op == 3) return t + p - 0.5;\n"
	"  if (op == 4) return t - p;\n"
	"  return t * p;\n"
	"}\n"
	"vec4 TexEnv(int mode, ivec2 comb, vec4 p, vec4 t, vec4 env) {\n"
	"  if (mode == 0) return p * t;\n"
	"  if (mode == 1) return t;\n"
	"  if (mode == 2) return vec4(mix(p.rgb, t.rgb, t.a), p.a);\n"
	"  if (mode == 3) return vec4(mix(p.rgb, env.rgb, t.rgb), p.a * t.a);\n"
	"  if (mode == 4) return vec4(min(p.rgb + t.rgb, vec3(1.0)), p.a * t.a);\n"
	"  return clamp(vec4(CombineRGB(comb.x, t.rgb, p.rgb), CombineA(comb.y, t.a, p.a)), 0.0, 1.0);\n"
	"}\n"
	"void main() {\n"
	"  vec4 c = vColor;\n"
	"  if (uTexEnable0 != 0) c = TexEnv(uTexEnv0, uTexCombine0, c, texture(uSampler0, vTexCoord0), uEnvColor0);\n"
	"  if (uTexEnable1 != 0) c = TexEnv(uTexEnv1, uTexCombine1, c, texture(uSampler1, vTexCoord1), uEnvColor1);\n"
	"#if OGLC_ALPHA_TEST\n"
	"  float a8 = floor(c.a * 255.0 + 0.5);\n"
	"  float r8 = floor(clamp(uAlphaRef, 0.0, 1.0) * 255.0 + 0.5);\n"
	"  bool pass = true;\n"
	"  if (uAlphaFunc == 0) pass = false;\n"
	"  else if (uAlphaFunc == 1) pass = a8 < r8;\n"
	"  else if (uAlphaFunc == 2) pass = a8 == r8;\n"
	"  else if (uAlphaFunc == 3) pass = a8 <= r8;\n"
	"  else if (uAlphaFunc == 4) pass = a8 > r8;\n"
	"  else if (uAlphaFunc == 5) pass = a8 != r8;\n"
	"  else if (uAlphaFunc == 6) pass = a8 >= r8;\n"
	"  if (!pass) discard;\n"
	"#endif\n"
	"  if (uFogMode != 0) {\n"
	"    float f;\n"
	"    if (uFogMode == 1) f = (uFogParams.x - vFogCoord) * uFogParams.y;\n"
	"    else if (uFogMode == 2) f = exp(-uFogParams.z * vFogCoord);\n"
	"    else { float d = uFogParams.z * vFogCoord; f = exp(-d * d); }\n"
	"    c.rgb = mix(uFogColor, c.rgb, clamp(f, 0.0, 1.0));\n"
	"  }\n"
	"  oFragColor = c;\n"
	"}\n";

/****************************/
/*    MATRIX MATH           */
/****************************/

static void Mat4_Identity(Mat4* m)
{
	SDL_memset(m, 0, sizeof(*m));
	m->m[0] = m->m[5] = m->m[10] = m->m[15] = 1.0f;
}

static void Mat4_Multiply(const GLfloat* a, const GLfloat* b, GLfloat* out)		// out = a * b
{
	GLfloat r[16];
	for (int col = 0; col < 4; col++)
	{
		for (int row = 0; row < 4; row++)
		{
			r[col*4 + row] =
				a[0*4 + row] * b[col*4 + 0] +
				a[1*4 + row] * b[col*4 + 1] +
				a[2*4 + row] * b[col*4 + 2] +
				a[3*4 + row] * b[col*4 + 3];
		}
	}
	SDL_memcpy(out, r, sizeof(r));
}

static void Mat4_TransformVec4(const GLfloat* m, const GLfloat* v, GLfloat* out)
{
	GLfloat r[4];
	for (int row = 0; row < 4; row++)
	{
		r[row] = m[0*4+row]*v[0] + m[1*4+row]*v[1] + m[2*4+row]*v[2] + m[3*4+row]*v[3];
	}
	SDL_memcpy(out, r, sizeof(r));
}

static bool Mat4_Invert(const GLfloat* m, GLfloat* out)
{
	GLfloat inv[16];

	inv[0] = m[5]*m[10]*m[15] - m[5]*m[11]*m[14] - m[9]*m[6]*m[15] + m[9]*m[7]*m[14] + m[13]*m[6]*m[11] - m[13]*m[7]*m[10];
	inv[4] = -m[4]*m[10]*m[15] + m[4]*m[11]*m[14] + m[8]*m[6]*m[15] - m[8]*m[7]*m[14] - m[12]*m[6]*m[11] + m[12]*m[7]*m[10];
	inv[8] = m[4]*m[9]*m[15] - m[4]*m[11]*m[13] - m[8]*m[5]*m[15] + m[8]*m[7]*m[13] + m[12]*m[5]*m[11] - m[12]*m[7]*m[9];
	inv[12] = -m[4]*m[9]*m[14] + m[4]*m[10]*m[13] + m[8]*m[5]*m[14] - m[8]*m[6]*m[13] - m[12]*m[5]*m[10] + m[12]*m[6]*m[9];
	inv[1] = -m[1]*m[10]*m[15] + m[1]*m[11]*m[14] + m[9]*m[2]*m[15] - m[9]*m[3]*m[14] - m[13]*m[2]*m[11] + m[13]*m[3]*m[10];
	inv[5] = m[0]*m[10]*m[15] - m[0]*m[11]*m[14] - m[8]*m[2]*m[15] + m[8]*m[3]*m[14] + m[12]*m[2]*m[11] - m[12]*m[3]*m[10];
	inv[9] = -m[0]*m[9]*m[15] + m[0]*m[11]*m[13] + m[8]*m[1]*m[15] - m[8]*m[3]*m[13] - m[12]*m[1]*m[11] + m[12]*m[3]*m[9];
	inv[13] = m[0]*m[9]*m[14] - m[0]*m[10]*m[13] - m[8]*m[1]*m[14] + m[8]*m[2]*m[13] + m[12]*m[1]*m[10] - m[12]*m[2]*m[9];
	inv[2] = m[1]*m[6]*m[15] - m[1]*m[7]*m[14] - m[5]*m[2]*m[15] + m[5]*m[3]*m[14] + m[13]*m[2]*m[7] - m[13]*m[3]*m[6];
	inv[6] = -m[0]*m[6]*m[15] + m[0]*m[7]*m[14] + m[4]*m[2]*m[15] - m[4]*m[3]*m[14] - m[12]*m[2]*m[7] + m[12]*m[3]*m[6];
	inv[10] = m[0]*m[5]*m[15] - m[0]*m[7]*m[13] - m[4]*m[1]*m[15] + m[4]*m[3]*m[13] + m[12]*m[1]*m[7] - m[12]*m[3]*m[5];
	inv[14] = -m[0]*m[5]*m[14] + m[0]*m[6]*m[13] + m[4]*m[1]*m[14] - m[4]*m[2]*m[13] - m[12]*m[1]*m[6] + m[12]*m[2]*m[5];
	inv[3] = -m[1]*m[6]*m[11] + m[1]*m[7]*m[10] + m[5]*m[2]*m[11] - m[5]*m[3]*m[10] - m[9]*m[2]*m[7] + m[9]*m[3]*m[6];
	inv[7] = m[0]*m[6]*m[11] - m[0]*m[7]*m[10] - m[4]*m[2]*m[11] + m[4]*m[3]*m[10] + m[8]*m[2]*m[7] - m[8]*m[3]*m[6];
	inv[11] = -m[0]*m[5]*m[11] + m[0]*m[7]*m[9] + m[4]*m[1]*m[11] - m[4]*m[3]*m[9] - m[8]*m[1]*m[7] + m[8]*m[3]*m[5];
	inv[15] = m[0]*m[5]*m[10] - m[0]*m[6]*m[9] - m[4]*m[1]*m[10] + m[4]*m[2]*m[9] + m[8]*m[1]*m[6] - m[8]*m[2]*m[5];

	double det = (double)m[0]*inv[0] + (double)m[1]*inv[4] + (double)m[2]*inv[8] + (double)m[3]*inv[12];
	if (det == 0.0)
		return false;

	float invDet = (float)(1.0 / det);
	for (int i = 0; i < 16; i++)
		out[i] = inv[i] * invDet;
	return true;
}

static void ComputeNormalMatrix(const GLfloat* mv, GLfloat* out)
{
	// Inverse transpose of the upper-left 3x3 (column-major in and out).
	float a = mv[0], b = mv[4], c = mv[8];
	float d = mv[1], e = mv[5], f = mv[9];
	float g = mv[2], h = mv[6], i = mv[10];

	float A =  (e*i - f*h);
	float B = -(d*i - f*g);
	float C =  (d*h - e*g);
	float D = -(b*i - c*h);
	float E =  (a*i - c*g);
	float F = -(a*h - b*g);
	float G =  (b*f - c*e);
	float H = -(a*f - c*d);
	float I =  (a*e - b*d);

	float det = a*A + b*B + c*C;
	if (fabsf(det) < 1e-20f)
	{
		// Degenerate (e.g. zero scale): fall back to the plain 3x3.
		out[0] = a; out[1] = d; out[2] = g;
		out[3] = b; out[4] = e; out[5] = h;
		out[6] = c; out[7] = f; out[8] = i;
		return;
	}
	float invDet = 1.0f / det;

	// inverse = (1/det) * adjugate; adjugate = cofactor^T.
	// inverse-transpose = (1/det) * cofactor matrix.
	// Cofactor matrix (row-major):
	//   [A B C]
	//   [D E F]
	//   [G H I]
	// Stored column-major:
	out[0] = A * invDet;	out[1] = D * invDet;	out[2] = G * invDet;
	out[3] = B * invDet;	out[4] = E * invDet;	out[5] = H * invDet;
	out[6] = C * invDet;	out[7] = F * invDet;	out[8] = I * invDet;
}

static Mat4* CurrentMatrix(void)
{
	switch (gMatrixMode)
	{
		case GL_PROJECTION:
			return &gProjectionStack[gProjectionTop];

		case GL_TEXTURE:
		{
			TexUnit* unit = &gUnits[gActiveUnit];
			return &unit->matrixStack[unit->matrixTop];
		}

		case GL_MODELVIEW:
		default:
			return &gModelViewStack[gModelViewTop];
	}
}

static void MatrixChanged(void)
{
	if (gMatrixMode == GL_MODELVIEW)
		gModelViewSerial++;
}

/****************************/
/*    HELPERS               */
/****************************/

static int EnvModeCode(GLenum mode)
{
	switch (mode)
	{
		case GL_REPLACE:	return kEnv_Replace;
		case GL_DECAL:		return kEnv_Decal;
		case GL_BLEND:		return kEnv_Blend;
		case GL_ADD:		return kEnv_Add;
		case GL_COMBINE:	return kEnv_Combine;
		case GL_MODULATE:
		default:			return kEnv_Modulate;
	}
}

static int CombineCode(GLenum op)
{
	switch (op)
	{
		case GL_REPLACE:		return kCombine_Replace;
		case GL_ADD:			return kCombine_Add;
		case GL_ADD_SIGNED:		return kCombine_AddSigned;
		case GL_SUBTRACT:		return kCombine_Subtract;
		case GL_MODULATE:
		default:				return kCombine_Modulate;
	}
}

static int TexGenCode(const TexUnit* unit, int coord)
{
	if (!unit->genEnabled[coord])
		return kTexGen_None;

	switch (unit->genMode[coord])
	{
		case GL_OBJECT_LINEAR:	return kTexGen_ObjectLinear;
		case GL_EYE_LINEAR:		return kTexGen_EyeLinear;
		case GL_SPHERE_MAP:		return kTexGen_SphereMap;
		default:				return kTexGen_None;
	}
}

static bool IsTextureOpaque(GLuint name)
{
	return name != 0 && (size_t)name < gTextureOpaqueCapacity && gTextureOpaque[name] != 0;
}

static bool UnitActive(int u)
{
	return gUnits[u].tex2D && gUnits[u].boundTexture != 0;
}

static void EnsureImmediateCapacity(size_t needed)
{
	if (needed <= gImmediateCapacity)
		return;

	size_t newCap = gImmediateCapacity ? gImmediateCapacity : 256;
	while (newCap < needed)
		newCap *= 2;

	ImmediateVertex* grown = (ImmediateVertex*) SDL_realloc(gImmediateVerts, newCap * sizeof(ImmediateVertex));
	if (!grown)
	{
		SDL_LogError(SDL_LOG_CATEGORY_RENDER, "OGLC: out of memory for immediate-mode vertices");
		return;
	}
	gImmediateVerts = grown;
	gImmediateCapacity = newCap;
}

static GLuint* EnsureScratchIndices(size_t needed)
{
	if (needed > gScratchIndexCapacity)
	{
		size_t newCap = gScratchIndexCapacity ? gScratchIndexCapacity : 1024;
		while (newCap < needed)
			newCap *= 2;

		GLuint* grown = (GLuint*) SDL_realloc(gScratchIndices, newCap * sizeof(GLuint));
		if (!grown)
		{
			SDL_LogError(SDL_LOG_CATEGORY_RENDER, "OGLC: out of memory for indices");
			return NULL;
		}
		gScratchIndices = grown;
		gScratchIndexCapacity = newCap;
	}
	return gScratchIndices;
}

/****************************/
/*    GPU RESOURCES         */
/****************************/

static GLuint CompileShader(GLenum type, const char* const* sources, GLsizei numSources, const char* label)
{
	GLuint shader = glCreateShader(type);
	if (!shader)
	{
		SDL_LogError(SDL_LOG_CATEGORY_RENDER, "OGLC: glCreateShader failed (%s)", label);
		return 0;
	}

	glShaderSource(shader, numSources, (const GLchar* const*) sources, NULL);
	glCompileShader(shader);

	GLint compiled = GL_FALSE;
	glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
	if (!compiled)
	{
		char infoLog[2048];
		GLsizei len = 0;
		glGetShaderInfoLog(shader, (GLsizei) sizeof(infoLog) - 1, &len, infoLog);
		if (len < 0) len = 0;
		if (len >= (GLsizei) sizeof(infoLog)) len = (GLsizei) sizeof(infoLog) - 1;
		infoLog[len] = '\0';
		SDL_LogError(SDL_LOG_CATEGORY_RENDER, "OGLC: shader compile error (%s): %s", label, infoLog);
		glDeleteShader(shader);
		return 0;
	}

	return shader;
}

static bool BuildProgram(Program* prog, GLuint vs, const char* alphaDefine, const char* label)
{
	const char* fsSources[3] = { OGLC_SHADER_HEADER, alphaDefine, kFragmentShaderBody };
	GLuint fs = CompileShader(GL_FRAGMENT_SHADER, fsSources, 3, label);
	if (!fs)
		return false;

	GLuint p = glCreateProgram();
	glAttachShader(p, vs);
	glAttachShader(p, fs);
	glLinkProgram(p);
	glDeleteShader(fs);

	GLint linked = GL_FALSE;
	glGetProgramiv(p, GL_LINK_STATUS, &linked);
	if (!linked)
	{
		char infoLog[2048];
		GLsizei len = 0;
		glGetProgramInfoLog(p, (GLsizei) sizeof(infoLog) - 1, &len, infoLog);
		if (len < 0) len = 0;
		if (len >= (GLsizei) sizeof(infoLog)) len = (GLsizei) sizeof(infoLog) - 1;
		infoLog[len] = '\0';
		SDL_LogError(SDL_LOG_CATEGORY_RENDER, "OGLC: program link error (%s): %s", label, infoLog);
		glDeleteProgram(p);
		return false;
	}

	SDL_memset(prog, 0, sizeof(*prog));
	prog->program = p;
	for (int i = 0; i < kNumUniforms; i++)
	{
		prog->loc[i] = glGetUniformLocation(p, kUniformNames[i]);
	}
	prog->locLightDir = glGetUniformLocation(p, "uLightDir");
	prog->locLightDiffuse = glGetUniformLocation(p, "uLightDiffuse");

	glUseProgram(p);
	if (prog->loc[kU_Sampler0] >= 0) glUniform1i(prog->loc[kU_Sampler0], 0);
	if (prog->loc[kU_Sampler1] >= 0) glUniform1i(prog->loc[kU_Sampler1], 1);

	return true;
}

static void ResetDefaultState(void)
{
	for (int i = 0; i < MODELVIEW_STACK_DEPTH; i++)	Mat4_Identity(&gModelViewStack[i]);
	for (int i = 0; i < PROJECTION_STACK_DEPTH; i++)	Mat4_Identity(&gProjectionStack[i]);
	gModelViewTop = 0;
	gProjectionTop = 0;
	gMatrixMode = GL_MODELVIEW;
	gModelViewSerial++;

	SDL_memset(gUnits, 0, sizeof(gUnits));
	for (int u = 0; u < MAX_UNITS; u++)
	{
		TexUnit* unit = &gUnits[u];
		for (int i = 0; i < TEXTURE_STACK_DEPTH; i++)
			Mat4_Identity(&unit->matrixStack[i]);
		unit->genMode[0] = unit->genMode[1] = GL_EYE_LINEAR;
		unit->objectPlane[0][0] = 1.0f;
		unit->objectPlane[1][1] = 1.0f;
		unit->eyePlane[0][0] = 1.0f;
		unit->eyePlane[1][1] = 1.0f;
		unit->envMode = GL_MODULATE;
		unit->combineRGB = GL_MODULATE;
		unit->combineAlpha = GL_MODULATE;
		unit->currentTexCoord[3] = 1.0f;
	}
	gActiveUnit = 0;
	gClientActiveUnit = 0;

	SDL_memset(&gVertexArray, 0, sizeof(gVertexArray));
	SDL_memset(&gNormalArray, 0, sizeof(gNormalArray));
	SDL_memset(&gColorArray, 0, sizeof(gColorArray));

	gCurrentColor[0] = gCurrentColor[1] = gCurrentColor[2] = gCurrentColor[3] = 1.0f;
	gCurrentNormal[0] = 0; gCurrentNormal[1] = 0; gCurrentNormal[2] = 1;

	gLighting = false;
	gNormalize = false;
	gRescaleNormal = false;
	gColorMaterialEnabled = false;
	gColorMaterialMode = GL_AMBIENT_AND_DIFFUSE;

	SDL_memset(gLights, 0, sizeof(gLights));
	for (int i = 0; i < MAX_LIGHTS; i++)
	{
		gLights[i].ambient[3] = 1.0f;
		gLights[i].diffuse[3] = 1.0f;
		gLights[i].positionEye[2] = 1.0f;
	}
	gLights[0].diffuse[0] = gLights[0].diffuse[1] = gLights[0].diffuse[2] = 1.0f;
	gLightSerial++;

	gFog = false;
	gFogMode = GL_EXP;
	gFogDensity = 1.0f;
	gFogStart = 0.0f;
	gFogEnd = 1.0f;
	SDL_memset(gFogColor, 0, sizeof(gFogColor));

	gAlphaTest = false;
	gAlphaFunc = GL_ALWAYS;
	gAlphaRef = 0.0f;

	gBlend = false;
	gCullFace = false;
	gDepthTest = false;
	gScissorTest = false;
	gStencilTest = false;
	gDither = true;
	gPolygonOffsetFill = false;
	gMultisample = true;
	gBlendSrc = GL_ONE;
	gBlendDst = GL_ZERO;
	gDepthMask = GL_TRUE;
	gColorMaskState[0] = gColorMaskState[1] = gColorMaskState[2] = gColorMaskState[3] = GL_TRUE;
	gPolygonMode = GL_FILL;

	gInBeginEnd = false;
	gImmediateCount = 0;
}

bool OGLC_Init(void)
{
	if (gInitialized)
		OGLC_Shutdown();

	if (!LoadGLFunctions())
		return false;

	ResetDefaultState();

	const char* vsSources[2] = { OGLC_SHADER_HEADER, kVertexShaderBody };
	GLuint vs = CompileShader(GL_VERTEX_SHADER, vsSources, 2, "vertex");
	if (!vs)
		return false;

	bool ok = BuildProgram(&gPrograms[kProgram_Opaque], vs, "#define OGLC_ALPHA_TEST 0\n", "opaque")
			&& BuildProgram(&gPrograms[kProgram_AlphaTest], vs, "#define OGLC_ALPHA_TEST 1\n", "alpha test");
	glDeleteShader(vs);
	if (!ok)
		return false;

	glUseProgram(gPrograms[kProgram_Opaque].program);
	gBoundProgram = kProgram_Opaque;

	glGenVertexArrays(1, &gVAO);
	glBindVertexArray(gVAO);

	glGenBuffers(1, &gStreamVBO);
	glGenBuffers(1, &gStreamEBO);

	gStreamVBOCapacity = INITIAL_STREAM_VBO_BYTES;
	gStreamEBOCapacity = INITIAL_STREAM_EBO_BYTES;
	gStreamVBOOffset = 0;
	gStreamEBOOffset = 0;

	glBindBuffer(GL_ARRAY_BUFFER, gStreamVBO);
	glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr) gStreamVBOCapacity, NULL, GL_STREAM_DRAW);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gStreamEBO);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr) gStreamEBOCapacity, NULL, GL_STREAM_DRAW);

	for (int i = 0; i < kNumAttribs; i++)
	{
		gAttribArrayEnabled[i] = false;
		gAttribCurrentValid[i] = false;
		glDisableVertexAttribArray((GLuint) i);
	}

	glActiveTexture(GL_TEXTURE0);

	gInitialized = true;
	return true;
}

void OGLC_Shutdown(void)
{
	if (!gInitialized)
		return;

	glUseProgram(0);
	for (int i = 0; i < kNumPrograms; i++)
	{
		if (gPrograms[i].program)
			glDeleteProgram(gPrograms[i].program);
		SDL_memset(&gPrograms[i], 0, sizeof(gPrograms[i]));
	}
	gBoundProgram = -1;

	if (gStreamVBO) glDeleteBuffers(1, &gStreamVBO);
	if (gStreamEBO) glDeleteBuffers(1, &gStreamEBO);
	if (gVAO) glDeleteVertexArrays(1, &gVAO);
	gStreamVBO = gStreamEBO = gVAO = 0;
	gStreamVBOCapacity = gStreamEBOCapacity = 0;
	gStreamVBOOffset = gStreamEBOOffset = 0;

	SDL_free(gTextureOpaque);
	gTextureOpaque = NULL;
	gTextureOpaqueCapacity = 0;

	gInitialized = false;
}

const char* OGLC_GetProfileName(void)
{
#if OTTO_GLES3
	return "OpenGL ES 3.0";
#elif defined(__APPLE__)
	return "OpenGL 4.1 Core";
#else
	return "OpenGL 3.3 Core";
#endif
}

void OGLC_SetTextureOpaque(GLuint name, bool opaque)
{
	if (name == 0)
		return;

	if ((size_t) name >= gTextureOpaqueCapacity)
	{
		if (!opaque)
			return;		// unknown names already read as not opaque

		size_t newCap = gTextureOpaqueCapacity ? gTextureOpaqueCapacity : 256;
		while (newCap <= (size_t) name)
			newCap *= 2;

		uint8_t* grown = (uint8_t*) SDL_realloc(gTextureOpaque, newCap);
		if (!grown)
			return;
		SDL_memset(grown + gTextureOpaqueCapacity, 0, newCap - gTextureOpaqueCapacity);
		gTextureOpaque = grown;
		gTextureOpaqueCapacity = newCap;
	}

	gTextureOpaque[name] = opaque ? 1 : 0;
}

/****************************/
/*    UNIFORM CACHE         */
/****************************/

static void U1i(Program* p, int slot, GLint v)
{
	if (p->loc[slot] < 0) return;
	if (p->valid[slot] && p->cache[slot].i[0] == v) return;
	glUniform1i(p->loc[slot], v);
	p->cache[slot].i[0] = v;
	p->valid[slot] = true;
}

static void U2i(Program* p, int slot, GLint a, GLint b)
{
	if (p->loc[slot] < 0) return;
	if (p->valid[slot] && p->cache[slot].i[0] == a && p->cache[slot].i[1] == b) return;
	glUniform2i(p->loc[slot], a, b);
	p->cache[slot].i[0] = a;
	p->cache[slot].i[1] = b;
	p->valid[slot] = true;
}

static void U1f(Program* p, int slot, GLfloat v)
{
	if (p->loc[slot] < 0) return;
	if (p->valid[slot] && p->cache[slot].f[0] == v) return;
	glUniform1f(p->loc[slot], v);
	p->cache[slot].f[0] = v;
	p->valid[slot] = true;
}

static void U3f(Program* p, int slot, const GLfloat* v)
{
	if (p->loc[slot] < 0) return;
	if (p->valid[slot] && SDL_memcmp(p->cache[slot].f, v, 3 * sizeof(GLfloat)) == 0) return;
	glUniform3fv(p->loc[slot], 1, v);
	SDL_memcpy(p->cache[slot].f, v, 3 * sizeof(GLfloat));
	p->valid[slot] = true;
}

static void U4f(Program* p, int slot, const GLfloat* v)
{
	if (p->loc[slot] < 0) return;
	if (p->valid[slot] && SDL_memcmp(p->cache[slot].f, v, 4 * sizeof(GLfloat)) == 0) return;
	glUniform4fv(p->loc[slot], 1, v);
	SDL_memcpy(p->cache[slot].f, v, 4 * sizeof(GLfloat));
	p->valid[slot] = true;
}

static void UMat3(Program* p, int slot, const GLfloat* v)
{
	if (p->loc[slot] < 0) return;
	if (p->valid[slot] && SDL_memcmp(p->cache[slot].f, v, 9 * sizeof(GLfloat)) == 0) return;
	glUniformMatrix3fv(p->loc[slot], 1, GL_FALSE, v);
	SDL_memcpy(p->cache[slot].f, v, 9 * sizeof(GLfloat));
	p->valid[slot] = true;
}

static void UMat4(Program* p, int slot, const GLfloat* v)
{
	if (p->loc[slot] < 0) return;
	if (p->valid[slot] && SDL_memcmp(p->cache[slot].f, v, 16 * sizeof(GLfloat)) == 0) return;
	glUniformMatrix4fv(p->loc[slot], 1, GL_FALSE, v);
	SDL_memcpy(p->cache[slot].f, v, 16 * sizeof(GLfloat));
	p->valid[slot] = true;
}

/****************************/
/*    DRAW STATE            */
/****************************/

static void PackLights(void)
{
	if (gPackedLightSerial == gLightSerial)
		return;

	gPackedAmbient[0] = gSceneAmbient[0];
	gPackedAmbient[1] = gSceneAmbient[1];
	gPackedAmbient[2] = gSceneAmbient[2];

	int n = 0;
	for (int i = 0; i < MAX_LIGHTS; i++)
	{
		const Light* light = &gLights[i];
		if (!light->enabled)
			continue;

		gPackedAmbient[0] += light->ambient[0];
		gPackedAmbient[1] += light->ambient[1];
		gPackedAmbient[2] += light->ambient[2];

		float dx = light->positionEye[0];
		float dy = light->positionEye[1];
		float dz = light->positionEye[2];
		float len = sqrtf(dx*dx + dy*dy + dz*dz);
		if (len > 0.0f)
		{
			dx /= len; dy /= len; dz /= len;
		}

		gPackedLightDir[n*3 + 0] = dx;
		gPackedLightDir[n*3 + 1] = dy;
		gPackedLightDir[n*3 + 2] = dz;
		gPackedLightDiffuse[n*3 + 0] = light->diffuse[0];
		gPackedLightDiffuse[n*3 + 1] = light->diffuse[1];
		gPackedLightDiffuse[n*3 + 2] = light->diffuse[2];
		n++;
	}

	gPackedNumLights = n;
	gPackedLightSerial = gLightSerial;
}

// The alpha test compares 8-bit values, like the fixed-function hardware it emulates.
static int QuantizeAlpha(GLfloat alpha)
{
	return (int) floorf(SDL_clamp(alpha, 0.0f, 1.0f) * 255.0f + 0.5f);
}

static bool AlphaTestPasses(GLfloat alpha)
{
	int a8 = QuantizeAlpha(alpha);
	int r8 = QuantizeAlpha(gAlphaRef);

	switch (gAlphaFunc)
	{
		case GL_NEVER:		return false;
		case GL_LESS:		return a8 < r8;
		case GL_EQUAL:		return a8 == r8;
		case GL_LEQUAL:		return a8 <= r8;
		case GL_GREATER:	return a8 > r8;
		case GL_NOTEQUAL:	return a8 != r8;
		case GL_GEQUAL:		return a8 >= r8;
		case GL_ALWAYS:
		default:			return true;
	}
}

//
// Decide whether the alpha test can possibly reject a fragment of this draw.
// If every alpha source is known, the test is evaluated once on the CPU so
// the draw can use the discard-free shader.
//
// minVertexAlpha/maxVertexAlpha describe the per-vertex alpha (from the color
// array or immediate-mode colors); pass 1/1 when no per-vertex color is used.
//
static bool AlphaTestCanDiscard(GLfloat minVertexAlpha, GLfloat maxVertexAlpha, bool vertexAlphaKnown)
{
	if (!gAlphaTest || gAlphaFunc == GL_ALWAYS)
		return false;

	if (!vertexAlphaKnown)
		return true;

	// Lit geometry takes its alpha from the diffuse material (or the vertex color if tracked).
	GLfloat minA = minVertexAlpha;
	GLfloat maxA = maxVertexAlpha;
	if (gLighting && !(gColorMaterialEnabled &&
		(gColorMaterialMode == GL_AMBIENT_AND_DIFFUSE || gColorMaterialMode == GL_DIFFUSE)))
	{
		minA = maxA = gMatDiffuse[3];
	}

	for (int u = 0; u < MAX_UNITS; u++)
	{
		if (!UnitActive(u))
			continue;

		const TexUnit* unit = &gUnits[u];

		if (unit->envMode == GL_DECAL)						// keeps previous alpha
			continue;

		if (!IsTextureOpaque(unit->boundTexture))
			return true;

		if (unit->envMode == GL_REPLACE)					// alpha = texture alpha = 1
		{
			minA = maxA = 1.0f;
		}
		else if (unit->envMode == GL_COMBINE && unit->combineAlpha != GL_MODULATE)
		{
			if (unit->combineAlpha == GL_REPLACE)
				minA = maxA = 1.0f;
			else
				return true;								// unusual combiner: let the shader decide
		}
		// MODULATE/BLEND/ADD/COMBINE-MODULATE: alpha *= 1
	}

	// The alpha range is [minA, maxA]; every interpolated value lies inside it.
	switch (gAlphaFunc)
	{
		case GL_NOTEQUAL:
		{
			// Rejects exactly one value, which may lie strictly inside the range.
			int r8 = QuantizeAlpha(gAlphaRef);
			return r8 >= QuantizeAlpha(minA) && r8 <= QuantizeAlpha(maxA);
		}

		case GL_GREATER:
		case GL_GEQUAL:
			return !AlphaTestPasses(minA);

		case GL_LESS:
		case GL_LEQUAL:
			return !AlphaTestPasses(maxA);

		case GL_EQUAL:
			return !(AlphaTestPasses(minA) && AlphaTestPasses(maxA));

		default:
			return true;
	}
}

static void SetAttribArrayEnabled(int attrib, bool enabled)
{
	if (gAttribArrayEnabled[attrib] == enabled)
		return;
	if (enabled)
		glEnableVertexAttribArray((GLuint) attrib);
	else
		glDisableVertexAttribArray((GLuint) attrib);
	gAttribArrayEnabled[attrib] = enabled;

	// Desktop GL 3.3 leaves an attribute's current value undefined after a draw
	// that sourced it from an array, so the cached constant must be sent again.
	gAttribCurrentValid[attrib] = false;
}

static void SetAttribCurrent(int attrib, const GLfloat* v4)
{
	if (gAttribCurrentValid[attrib] && SDL_memcmp(gAttribCurrent[attrib], v4, 4 * sizeof(GLfloat)) == 0)
		return;
	glVertexAttrib4fv((GLuint) attrib, v4);
	SDL_memcpy(gAttribCurrent[attrib], v4, 4 * sizeof(GLfloat));
	gAttribCurrentValid[attrib] = true;
}

static void SetAttribFromState(int attrib)
{
	GLfloat v[4] = {0,0,0,1};

	switch (attrib)
	{
		case kAttrib_Normal:
			v[0] = gCurrentNormal[0]; v[1] = gCurrentNormal[1]; v[2] = gCurrentNormal[2]; v[3] = 0;
			break;
		case kAttrib_Color:
			SDL_memcpy(v, gCurrentColor, sizeof(v));
			break;
		case kAttrib_TexCoord0:
			SDL_memcpy(v, gUnits[0].currentTexCoord, sizeof(v));
			break;
		case kAttrib_TexCoord1:
			SDL_memcpy(v, gUnits[1].currentTexCoord, sizeof(v));
			break;
		default:
			break;
	}

	SetAttribCurrent(attrib, v);
}

#define STREAM_ALIGN 16u

// Makes room for `bytes` of uploads (each padded to STREAM_ALIGN) at the current
// offset, orphaning the buffer first if they won't fit. A draw that uploads several
// attributes reserves them all up front, because orphaning between those uploads
// would discard data that the draw still points to.
static void StreamReserve(GLenum target, size_t bytes)
{
	GLuint buffer		= (target == GL_ARRAY_BUFFER) ? gStreamVBO : gStreamEBO;
	size_t* offset		= (target == GL_ARRAY_BUFFER) ? &gStreamVBOOffset : &gStreamEBOOffset;
	size_t* capacity	= (target == GL_ARRAY_BUFFER) ? &gStreamVBOCapacity : &gStreamEBOCapacity;

	size_t aligned = (*offset + (STREAM_ALIGN - 1u)) & ~((size_t) STREAM_ALIGN - 1u);
	if (aligned + bytes <= *capacity)
		return;

	if (bytes > *capacity)
	{
		size_t newCap = *capacity ? *capacity : 65536u;
		while (newCap < bytes)
			newCap *= 2u;
		*capacity = newCap;
	}
	glBindBuffer(target, buffer);
	glBufferData(target, (GLsizeiptr) *capacity, NULL, GL_STREAM_DRAW);		// orphan
	*offset = 0;
}

static size_t StreamPaddedSize(size_t bytes)
{
	return (bytes + (STREAM_ALIGN - 1u)) & ~((size_t) STREAM_ALIGN - 1u);
}

static size_t StreamUpload(GLenum target, const void* data, size_t bytes)
{
	GLuint buffer		= (target == GL_ARRAY_BUFFER) ? gStreamVBO : gStreamEBO;
	size_t* offset		= (target == GL_ARRAY_BUFFER) ? &gStreamVBOOffset : &gStreamEBOOffset;

	StreamReserve(target, StreamPaddedSize(bytes));
	glBindBuffer(target, buffer);

	size_t aligned = (*offset + (STREAM_ALIGN - 1u)) & ~((size_t) STREAM_ALIGN - 1u);
	glBufferSubData(target, (GLintptr) aligned, (GLsizeiptr) bytes, data);
	*offset = aligned + bytes;
	return aligned;
}

static void UseProgramForDraw(bool canDiscard)
{
	int which = canDiscard ? kProgram_AlphaTest : kProgram_Opaque;
	if (gBoundProgram != which)
	{
		glUseProgram(gPrograms[which].program);
		gBoundProgram = which;
	}

	Program* p = &gPrograms[which];

	const bool unit0 = UnitActive(0);
	const bool unit1 = UnitActive(1);

	const int gen0S = unit0 ? TexGenCode(&gUnits[0], 0) : kTexGen_None;
	const int gen0T = unit0 ? TexGenCode(&gUnits[0], 1) : kTexGen_None;
	const int gen1S = unit1 ? TexGenCode(&gUnits[1], 0) : kTexGen_None;
	const int gen1T = unit1 ? TexGenCode(&gUnits[1], 1) : kTexGen_None;

	const bool needSphere = gen0S == kTexGen_SphereMap || gen0T == kTexGen_SphereMap
						|| gen1S == kTexGen_SphereMap || gen1T == kTexGen_SphereMap;
	const bool needNormal = gLighting || needSphere;

			/* MATRICES */

	UMat4(p, kU_ModelView, gModelViewStack[gModelViewTop].m);
	UMat4(p, kU_Projection, gProjectionStack[gProjectionTop].m);

	if (needNormal)
	{
		if (gNormalMatrixSerial != gModelViewSerial)
		{
			ComputeNormalMatrix(gModelViewStack[gModelViewTop].m, gNormalMatrix);
			gNormalMatrixSerial = gModelViewSerial;
		}
		UMat3(p, kU_NormalMatrix, gNormalMatrix);
	}
	U1i(p, kU_NeedNormal, needNormal ? 1 : 0);
	U1i(p, kU_Normalize, (gNormalize || gRescaleNormal) ? 1 : 0);

			/* LIGHTING */

	U1i(p, kU_Lighting, gLighting ? 1 : 0);
	if (gLighting)
	{
		int cm = kColorMaterial_None;
		if (gColorMaterialEnabled)
		{
			switch (gColorMaterialMode)
			{
				case GL_AMBIENT_AND_DIFFUSE:	cm = kColorMaterial_AmbientAndDiffuse; break;
				case GL_AMBIENT:				cm = kColorMaterial_Ambient; break;
				case GL_DIFFUSE:				cm = kColorMaterial_Diffuse; break;
				case GL_EMISSION:				cm = kColorMaterial_Emission; break;
				default:						cm = kColorMaterial_None; break;
			}
		}
		U1i(p, kU_ColorMaterial, cm);
		U4f(p, kU_MatAmbient, gMatAmbient);
		U4f(p, kU_MatDiffuse, gMatDiffuse);
		U4f(p, kU_MatEmission, gMatEmission);

		PackLights();
		U3f(p, kU_AmbientLight, gPackedAmbient);
		U1i(p, kU_NumLights, gPackedNumLights);
		if (p->lightSerial != gPackedLightSerial)
		{
			if (gPackedNumLights > 0)
			{
				glUniform3fv(p->locLightDir, gPackedNumLights, gPackedLightDir);
				glUniform3fv(p->locLightDiffuse, gPackedNumLights, gPackedLightDiffuse);
			}
			p->lightSerial = gPackedLightSerial;
		}
	}

			/* TEXTURE UNITS */

	U1i(p, kU_TexEnable0, unit0 ? 1 : 0);
	U1i(p, kU_TexEnable1, unit1 ? 1 : 0);

	U2i(p, kU_TexGen0, gen0S, gen0T);
	U2i(p, kU_TexGen1, gen1S, gen1T);

	if (unit0)
	{
		const TexUnit* unit = &gUnits[0];
		UMat4(p, kU_TexMatrix0, unit->matrixStack[unit->matrixTop].m);
		U1i(p, kU_TexEnv0, EnvModeCode(unit->envMode));
		if (unit->envMode == GL_COMBINE)
			U2i(p, kU_TexCombine0, CombineCode(unit->combineRGB), CombineCode(unit->combineAlpha));
		if (unit->envMode == GL_BLEND)
			U4f(p, kU_EnvColor0, unit->envColor);
		if (gen0S == kTexGen_ObjectLinear || gen0S == kTexGen_EyeLinear)
			U4f(p, kU_TexPlaneS0, gen0S == kTexGen_ObjectLinear ? unit->objectPlane[0] : unit->eyePlane[0]);
		if (gen0T == kTexGen_ObjectLinear || gen0T == kTexGen_EyeLinear)
			U4f(p, kU_TexPlaneT0, gen0T == kTexGen_ObjectLinear ? unit->objectPlane[1] : unit->eyePlane[1]);
	}

	if (unit1)
	{
		const TexUnit* unit = &gUnits[1];
		UMat4(p, kU_TexMatrix1, unit->matrixStack[unit->matrixTop].m);
		U1i(p, kU_TexEnv1, EnvModeCode(unit->envMode));
		if (unit->envMode == GL_COMBINE)
			U2i(p, kU_TexCombine1, CombineCode(unit->combineRGB), CombineCode(unit->combineAlpha));
		if (unit->envMode == GL_BLEND)
			U4f(p, kU_EnvColor1, unit->envColor);
		if (gen1S == kTexGen_ObjectLinear || gen1S == kTexGen_EyeLinear)
			U4f(p, kU_TexPlaneS1, gen1S == kTexGen_ObjectLinear ? unit->objectPlane[0] : unit->eyePlane[0]);
		if (gen1T == kTexGen_ObjectLinear || gen1T == kTexGen_EyeLinear)
			U4f(p, kU_TexPlaneT1, gen1T == kTexGen_ObjectLinear ? unit->objectPlane[1] : unit->eyePlane[1]);
	}

			/* FOG */

	int fogMode = 0;
	if (gFog)
	{
		switch (gFogMode)
		{
			case GL_LINEAR:	fogMode = 1; break;
			case GL_EXP:	fogMode = 2; break;
			case GL_EXP2:	fogMode = 3; break;
			default:		fogMode = 0; break;
		}
	}
	U1i(p, kU_FogMode, fogMode);
	if (fogMode)
	{
		GLfloat range = gFogEnd - gFogStart;
		GLfloat params[3] = { gFogEnd, (range != 0.0f) ? (1.0f / range) : 1e30f, gFogDensity };
		U3f(p, kU_FogParams, params);
		U3f(p, kU_FogColor, gFogColor);
	}

			/* ALPHA TEST */

	if (canDiscard)
	{
		U1i(p, kU_AlphaFunc, (GLint) (gAlphaFunc - GL_NEVER));
		U1f(p, kU_AlphaRef, gAlphaRef);
	}
}

// Component count, stride and streamed byte count of a client array.
static size_t ClientArrayLayout(const ClientArray* array, GLint defaultSize, size_t count, GLint* outSize, size_t* outStride)
{
	GLint size = array->size ? array->size : defaultSize;
	size_t compBytes;

	switch (array->type)
	{
		case GL_UNSIGNED_BYTE:
		case GL_BYTE:			compBytes = 1; break;
		case GL_SHORT:
		case GL_UNSIGNED_SHORT:	compBytes = 2; break;
		case GL_FLOAT:
		case GL_INT:
		case GL_UNSIGNED_INT:
		default:				compBytes = 4; break;
	}

	size_t elemBytes = compBytes * (size_t) size;
	size_t stride = array->stride ? (size_t) array->stride : elemBytes;
	if (outSize) *outSize = size;
	if (outStride) *outStride = stride;
	return (count - 1) * stride + elemBytes;
}

static size_t ClientArrayBytes(const ClientArray* array, GLint defaultSize, size_t count)
{
	return ClientArrayLayout(array, defaultSize, count, NULL, NULL);
}

static void UploadClientArray(int attrib, const ClientArray* array, GLint defaultSize, size_t first, size_t count, bool normalizedBytes)
{
	GLint size;
	size_t stride;
	size_t bytes = ClientArrayLayout(array, defaultSize, count, &size, &stride);

	const uint8_t* src = (const uint8_t*) array->ptr + first * stride;
	size_t offset = StreamUpload(GL_ARRAY_BUFFER, src, bytes);

	GLboolean normalized = (normalizedBytes && array->type != GL_FLOAT) ? GL_TRUE : GL_FALSE;
	glVertexAttribPointer((GLuint) attrib, size, array->type, normalized, (GLsizei) stride, (const void*) (uintptr_t) offset);
	SetAttribArrayEnabled(attrib, true);
}

static void ScanColorArrayAlpha(size_t first, size_t count, GLfloat* outMin, GLfloat* outMax, bool* outKnown)
{
	const ClientArray* array = &gColorArray;
	*outKnown = false;
	*outMin = 0.0f;
	*outMax = 1.0f;

	if (array->size != 4)
	{
		if (array->size == 3)
		{
			*outMin = *outMax = 1.0f;
			*outKnown = true;
		}
		return;
	}

	GLfloat minA = 1.0f, maxA = 0.0f;

	if (array->type == GL_UNSIGNED_BYTE)
	{
		size_t stride = array->stride ? (size_t) array->stride : 4;
		const uint8_t* p = (const uint8_t*) array->ptr + first * stride + 3;
		uint8_t lo = 255, hi = 0;
		for (size_t i = 0; i < count; i++, p += stride)
		{
			if (*p < lo) lo = *p;
			if (*p > hi) hi = *p;
		}
		minA = lo / 255.0f;
		maxA = hi / 255.0f;
	}
	else if (array->type == GL_FLOAT)
	{
		size_t stride = array->stride ? (size_t) array->stride : 16;
		const uint8_t* p = (const uint8_t*) array->ptr + first * stride + 12;
		for (size_t i = 0; i < count; i++, p += stride)
		{
			GLfloat a;
			SDL_memcpy(&a, p, sizeof(a));
			a = SDL_clamp(a, 0.0f, 1.0f);
			if (a < minA) minA = a;
			if (a > maxA) maxA = a;
		}
	}
	else
	{
		return;
	}

	*outMin = minA;
	*outMax = maxA;
	*outKnown = true;
}

static bool AlphaTestMayMatter(void)
{
	return gAlphaTest && gAlphaFunc != GL_ALWAYS;
}

static GLenum NativeMode(GLenum mode)
{
	switch (mode)
	{
		case GL_POLYGON:	return GL_TRIANGLE_FAN;
		case GL_QUAD_STRIP:	return GL_TRIANGLE_STRIP;
		default:			return mode;
	}
}

static void ApplyPolygonMode(void)
{
#if !OTTO_GLES3
	static GLenum applied = GL_FILL;
	if (applied != gPolygonMode)
	{
		glPolygonMode(GL_FRONT_AND_BACK, gPolygonMode);
		applied = gPolygonMode;
	}
#endif
}

//
// Common path for glDrawElements/glDrawArrays with client-side arrays.
// 'indices' are 32-bit, already expanded from quads if necessary.
//
static void DrawClientArrays(GLenum mode, const GLuint* indices, size_t indexCount, size_t first, size_t vertexCount)
{
	if (!gInitialized || !gVertexArray.enabled || !gVertexArray.ptr || vertexCount == 0)
		return;

	glBindVertexArray(gVAO);

	ClientArray normals = gNormalArray;
	normals.size = 3;
	const bool useNormals = gNormalArray.enabled && gNormalArray.ptr;
	const bool useColors = gColorArray.enabled && gColorArray.ptr;

			/* RESERVE STREAM SPACE FOR EVERY ATTRIBUTE OF THIS DRAW */

	size_t streamBytes = StreamPaddedSize(ClientArrayBytes(&gVertexArray, 4, vertexCount));
	if (useNormals)
		streamBytes += StreamPaddedSize(ClientArrayBytes(&normals, 3, vertexCount));
	if (useColors)
		streamBytes += StreamPaddedSize(ClientArrayBytes(&gColorArray, 4, vertexCount));
	for (int u = 0; u < MAX_UNITS; u++)
	{
		const ClientArray* tc = &gUnits[u].texCoordArray;
		if (UnitActive(u) && tc->enabled && tc->ptr)
			streamBytes += StreamPaddedSize(ClientArrayBytes(tc, 4, vertexCount));
	}
	StreamReserve(GL_ARRAY_BUFFER, streamBytes);

			/* POSITIONS */

	UploadClientArray(kAttrib_Position, &gVertexArray, 4, first, vertexCount, false);

			/* NORMALS */

	if (useNormals)
	{
		UploadClientArray(kAttrib_Normal, &normals, 3, first, vertexCount, true);
	}
	else
	{
		SetAttribArrayEnabled(kAttrib_Normal, false);
		SetAttribFromState(kAttrib_Normal);
	}

			/* COLORS */

	GLfloat minA = gCurrentColor[3], maxA = gCurrentColor[3];
	bool alphaKnown = true;

	if (useColors)
	{
		UploadClientArray(kAttrib_Color, &gColorArray, 4, first, vertexCount, true);
		if (AlphaTestMayMatter())
			ScanColorArrayAlpha(first, vertexCount, &minA, &maxA, &alphaKnown);
	}
	else
	{
		SetAttribArrayEnabled(kAttrib_Color, false);
		SetAttribFromState(kAttrib_Color);
	}

			/* TEXTURE COORDINATES */

	for (int u = 0; u < MAX_UNITS; u++)
	{
		int attrib = kAttrib_TexCoord0 + u;
		const ClientArray* tc = &gUnits[u].texCoordArray;
		if (UnitActive(u) && tc->enabled && tc->ptr)
		{
			UploadClientArray(attrib, tc, 4, first, vertexCount, false);
		}
		else
		{
			SetAttribArrayEnabled(attrib, false);
			SetAttribFromState(attrib);
		}
	}

			/* PROGRAM & UNIFORMS */

	UseProgramForDraw(AlphaTestCanDiscard(minA, maxA, alphaKnown));
	ApplyPolygonMode();

			/* DRAW */

	if (indices)
	{
		size_t offset = StreamUpload(GL_ELEMENT_ARRAY_BUFFER, indices, indexCount * sizeof(GLuint));
		glDrawElements(NativeMode(mode), (GLsizei) indexCount, GL_UNSIGNED_INT, (const void*) (uintptr_t) offset);
	}
	else
	{
		glDrawArrays(NativeMode(mode), 0, (GLsizei) vertexCount);
	}
}

// Turns a GL_QUADS index list into triangles. Returns the new count.
static size_t ExpandQuads(const GLuint* src, size_t count, GLuint* dst)
{
	size_t numQuads = count / 4;
	for (size_t q = 0; q < numQuads; q++)
	{
		GLuint a = src[q*4+0], b = src[q*4+1], c = src[q*4+2], d = src[q*4+3];
		*dst++ = a; *dst++ = b; *dst++ = c;
		*dst++ = a; *dst++ = c; *dst++ = d;
	}
	return numQuads * 6;
}

/****************************/
/*    IMMEDIATE MODE        */
/****************************/

void OGLC_Begin(GLenum mode)
{
	gInBeginEnd = true;
	gImmediateMode = mode;
	gImmediateCount = 0;
}

static void EmitVertex(GLfloat x, GLfloat y, GLfloat z, GLfloat w)
{
	if (!gInBeginEnd)
		return;

	EnsureImmediateCapacity(gImmediateCount + 1);
	if (gImmediateCount >= gImmediateCapacity)
		return;

	ImmediateVertex* v = &gImmediateVerts[gImmediateCount++];
	v->pos[0] = x; v->pos[1] = y; v->pos[2] = z; v->pos[3] = w;
	v->normal[0] = gCurrentNormal[0]; v->normal[1] = gCurrentNormal[1]; v->normal[2] = gCurrentNormal[2];
	SDL_memcpy(v->color, gCurrentColor, sizeof(v->color));
	SDL_memcpy(v->tex0, gUnits[0].currentTexCoord, sizeof(v->tex0));
}

void OGLC_Vertex2f(GLfloat x, GLfloat y)				{ EmitVertex(x, y, 0, 1); }
void OGLC_Vertex3f(GLfloat x, GLfloat y, GLfloat z)		{ EmitVertex(x, y, z, 1); }
void OGLC_Vertex3fv(const GLfloat* v)					{ EmitVertex(v[0], v[1], v[2], 1); }

void OGLC_TexCoord2f(GLfloat s, GLfloat t)
{
	GLfloat* tc = gUnits[0].currentTexCoord;
	tc[0] = s; tc[1] = t; tc[2] = 0; tc[3] = 1;
}

void OGLC_TexCoord2fv(const GLfloat* v)					{ OGLC_TexCoord2f(v[0], v[1]); }

void OGLC_Normal3f(GLfloat x, GLfloat y, GLfloat z)
{
	gCurrentNormal[0] = x; gCurrentNormal[1] = y; gCurrentNormal[2] = z;
}

void OGLC_Normal3fv(const GLfloat* v)					{ OGLC_Normal3f(v[0], v[1], v[2]); }

void OGLC_Color4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a)
{
	gCurrentColor[0] = r; gCurrentColor[1] = g; gCurrentColor[2] = b; gCurrentColor[3] = a;
}

void OGLC_Color3f(GLfloat r, GLfloat g, GLfloat b)		{ OGLC_Color4f(r, g, b, 1.0f); }
void OGLC_Color4fv(const GLfloat* v)					{ OGLC_Color4f(v[0], v[1], v[2], v[3]); }

void OGLC_End(void)
{
	if (!gInBeginEnd)
		return;
	gInBeginEnd = false;

	size_t count = gImmediateCount;
	gImmediateCount = 0;

	if (!gInitialized || count == 0)
		return;

	GLenum mode = gImmediateMode;
	const GLuint* indices = NULL;
	size_t indexCount = 0;

	if (mode == GL_QUADS)
	{
		count -= count % 4;
		if (count == 0)
			return;

		GLuint* idx = EnsureScratchIndices(count / 4 * 6);
		if (!idx)
			return;
		for (size_t q = 0; q < count / 4; q++)
		{
			GLuint base = (GLuint) (q * 4);
			idx[q*6+0] = base;   idx[q*6+1] = base+1; idx[q*6+2] = base+2;
			idx[q*6+3] = base;   idx[q*6+4] = base+2; idx[q*6+5] = base+3;
		}
		indices = idx;
		indexCount = count / 4 * 6;
		mode = GL_TRIANGLES;
	}

	glBindVertexArray(gVAO);

	size_t vboOffset = StreamUpload(GL_ARRAY_BUFFER, gImmediateVerts, count * sizeof(ImmediateVertex));
	const GLsizei stride = (GLsizei) sizeof(ImmediateVertex);

	glVertexAttribPointer(kAttrib_Position, 4, GL_FLOAT, GL_FALSE, stride, (const void*) (uintptr_t) (vboOffset + offsetof(ImmediateVertex, pos)));
	SetAttribArrayEnabled(kAttrib_Position, true);
	glVertexAttribPointer(kAttrib_Normal, 3, GL_FLOAT, GL_FALSE, stride, (const void*) (uintptr_t) (vboOffset + offsetof(ImmediateVertex, normal)));
	SetAttribArrayEnabled(kAttrib_Normal, true);
	glVertexAttribPointer(kAttrib_Color, 4, GL_FLOAT, GL_FALSE, stride, (const void*) (uintptr_t) (vboOffset + offsetof(ImmediateVertex, color)));
	SetAttribArrayEnabled(kAttrib_Color, true);
	glVertexAttribPointer(kAttrib_TexCoord0, 4, GL_FLOAT, GL_FALSE, stride, (const void*) (uintptr_t) (vboOffset + offsetof(ImmediateVertex, tex0)));
	SetAttribArrayEnabled(kAttrib_TexCoord0, true);
	SetAttribArrayEnabled(kAttrib_TexCoord1, false);
	SetAttribFromState(kAttrib_TexCoord1);

			/* ALPHA RANGE */

	GLfloat minA = 1.0f, maxA = 0.0f;
	for (size_t i = 0; i < count; i++)
	{
		GLfloat a = SDL_clamp(gImmediateVerts[i].color[3], 0.0f, 1.0f);
		if (a < minA) minA = a;
		if (a > maxA) maxA = a;
	}

	UseProgramForDraw(AlphaTestCanDiscard(minA, maxA, true));
	ApplyPolygonMode();

	if (indices)
	{
		size_t eboOffset = StreamUpload(GL_ELEMENT_ARRAY_BUFFER, indices, indexCount * sizeof(GLuint));
		glDrawElements(mode, (GLsizei) indexCount, GL_UNSIGNED_INT, (const void*) (uintptr_t) eboOffset);
	}
	else
	{
		glDrawArrays(NativeMode(mode), 0, (GLsizei) count);
	}
}

/****************************/
/*    MATRICES              */
/****************************/

void OGLC_MatrixMode(GLenum mode)
{
	gMatrixMode = mode;
}

void OGLC_LoadIdentity(void)
{
	Mat4_Identity(CurrentMatrix());
	MatrixChanged();
}

void OGLC_LoadMatrixf(const GLfloat* m)
{
	SDL_memcpy(CurrentMatrix()->m, m, 16 * sizeof(GLfloat));
	MatrixChanged();
}

void OGLC_MultMatrixf(const GLfloat* m)
{
	Mat4* cur = CurrentMatrix();
	Mat4_Multiply(cur->m, m, cur->m);
	MatrixChanged();
}

void OGLC_PushMatrix(void)
{
	switch (gMatrixMode)
	{
		case GL_PROJECTION:
			if (gProjectionTop + 1 >= PROJECTION_STACK_DEPTH)
			{
				SDL_LogError(SDL_LOG_CATEGORY_RENDER, "OGLC: projection stack overflow");
				return;
			}
			gProjectionStack[gProjectionTop + 1] = gProjectionStack[gProjectionTop];
			gProjectionTop++;
			break;

		case GL_TEXTURE:
		{
			TexUnit* unit = &gUnits[gActiveUnit];
			if (unit->matrixTop + 1 >= TEXTURE_STACK_DEPTH)
			{
				SDL_LogError(SDL_LOG_CATEGORY_RENDER, "OGLC: texture stack overflow");
				return;
			}
			unit->matrixStack[unit->matrixTop + 1] = unit->matrixStack[unit->matrixTop];
			unit->matrixTop++;
			break;
		}

		case GL_MODELVIEW:
		default:
			if (gModelViewTop + 1 >= MODELVIEW_STACK_DEPTH)
			{
				SDL_LogError(SDL_LOG_CATEGORY_RENDER, "OGLC: modelview stack overflow");
				return;
			}
			gModelViewStack[gModelViewTop + 1] = gModelViewStack[gModelViewTop];
			gModelViewTop++;
			break;
	}
}

void OGLC_PopMatrix(void)
{
	switch (gMatrixMode)
	{
		case GL_PROJECTION:
			if (gProjectionTop > 0)
				gProjectionTop--;
			break;

		case GL_TEXTURE:
		{
			TexUnit* unit = &gUnits[gActiveUnit];
			if (unit->matrixTop > 0)
				unit->matrixTop--;
			break;
		}

		case GL_MODELVIEW:
		default:
			if (gModelViewTop > 0)
			{
				gModelViewTop--;
				gModelViewSerial++;
			}
			break;
	}
}

void OGLC_Translatef(GLfloat x, GLfloat y, GLfloat z)
{
	Mat4 t;
	Mat4_Identity(&t);
	t.m[12] = x;
	t.m[13] = y;
	t.m[14] = z;
	OGLC_MultMatrixf(t.m);
}

void OGLC_Scalef(GLfloat x, GLfloat y, GLfloat z)
{
	Mat4 s;
	Mat4_Identity(&s);
	s.m[0] = x;
	s.m[5] = y;
	s.m[10] = z;
	OGLC_MultMatrixf(s.m);
}

void OGLC_Rotatef(GLfloat angle, GLfloat x, GLfloat y, GLfloat z)
{
	float len = sqrtf(x*x + y*y + z*z);
	if (len == 0.0f)
		return;
	x /= len; y /= len; z /= len;

	float rad = angle * (float) (SDL_PI_D / 180.0);
	float c = cosf(rad);
	float s = sinf(rad);
	float ic = 1.0f - c;

	Mat4 r;
	Mat4_Identity(&r);
	r.m[0] = x*x*ic + c;
	r.m[1] = y*x*ic + z*s;
	r.m[2] = x*z*ic - y*s;
	r.m[4] = x*y*ic - z*s;
	r.m[5] = y*y*ic + c;
	r.m[6] = y*z*ic + x*s;
	r.m[8] = x*z*ic + y*s;
	r.m[9] = y*z*ic - x*s;
	r.m[10] = z*z*ic + c;
	OGLC_MultMatrixf(r.m);
}

void OGLC_Ortho(double l, double r, double b, double t, double n, double f)
{
	if (r == l || t == b || f == n)
		return;

	Mat4 o;
	Mat4_Identity(&o);
	o.m[0] = (float) (2.0 / (r - l));
	o.m[5] = (float) (2.0 / (t - b));
	o.m[10] = (float) (-2.0 / (f - n));
	o.m[12] = (float) (-(r + l) / (r - l));
	o.m[13] = (float) (-(t + b) / (t - b));
	o.m[14] = (float) (-(f + n) / (f - n));
	OGLC_MultMatrixf(o.m);
}

void OGLC_Frustum(double l, double r, double b, double t, double n, double f)
{
	if (r == l || t == b || f == n)
		return;

	Mat4 p;
	SDL_memset(&p, 0, sizeof(p));
	p.m[0] = (float) (2.0 * n / (r - l));
	p.m[5] = (float) (2.0 * n / (t - b));
	p.m[8] = (float) ((r + l) / (r - l));
	p.m[9] = (float) ((t + b) / (t - b));
	p.m[10] = (float) (-(f + n) / (f - n));
	p.m[11] = -1.0f;
	p.m[14] = (float) (-2.0 * f * n / (f - n));
	OGLC_MultMatrixf(p.m);
}

/****************************/
/*    CAPABILITIES          */
/****************************/

static bool* PassThroughCap(GLenum cap)
{
	switch (cap)
	{
		case GL_BLEND:					return &gBlend;
		case GL_CULL_FACE:				return &gCullFace;
		case GL_DEPTH_TEST:				return &gDepthTest;
		case GL_SCISSOR_TEST:			return &gScissorTest;
		case GL_STENCIL_TEST:			return &gStencilTest;
		case GL_DITHER:					return &gDither;
		case GL_POLYGON_OFFSET_FILL:	return &gPolygonOffsetFill;
#if !OTTO_GLES3
		case GL_MULTISAMPLE:			return &gMultisample;
#endif
		default:						return NULL;
	}
}

static bool* ShadowCap(GLenum cap)
{
	if (cap >= GL_LIGHT0 && cap < GL_LIGHT0 + MAX_LIGHTS)
		return &gLights[cap - GL_LIGHT0].enabled;

	switch (cap)
	{
		case GL_LIGHTING:			return &gLighting;
		case GL_FOG:				return &gFog;
		case GL_ALPHA_TEST:			return &gAlphaTest;
		case GL_NORMALIZE:			return &gNormalize;
		case GL_RESCALE_NORMAL:		return &gRescaleNormal;
		case GL_COLOR_MATERIAL:		return &gColorMaterialEnabled;
		case GL_TEXTURE_2D:			return &gUnits[gActiveUnit].tex2D;
		case GL_TEXTURE_GEN_S:		return &gUnits[gActiveUnit].genEnabled[0];
		case GL_TEXTURE_GEN_T:		return &gUnits[gActiveUnit].genEnabled[1];
		default:					return NULL;
	}
}

static void SetCap(GLenum cap, bool enabled)
{
	bool* pass = PassThroughCap(cap);
	if (pass)
	{
		if (*pass != enabled || !gInitialized)
		{
			if (enabled)
				glEnable(cap);
			else
				glDisable(cap);
			*pass = enabled;
		}
		return;
	}

	bool* shadow = ShadowCap(cap);
	if (shadow)
	{
		*shadow = enabled;
		if (cap >= GL_LIGHT0 && cap < GL_LIGHT0 + MAX_LIGHTS)
			gLightSerial++;
		return;
	}

	// GL_TEXTURE_GEN_R/Q, GL_LINE_SMOOTH, GL_POINT_SMOOTH and the like
	// have no effect on this renderer.
}

void OGLC_Enable(GLenum cap)	{ SetCap(cap, true); }
void OGLC_Disable(GLenum cap)	{ SetCap(cap, false); }

GLboolean OGLC_IsEnabled(GLenum cap)
{
	bool* pass = PassThroughCap(cap);
	if (pass)
		return *pass ? GL_TRUE : GL_FALSE;

	bool* shadow = ShadowCap(cap);
	if (shadow)
		return *shadow ? GL_TRUE : GL_FALSE;

	switch (cap)
	{
		case GL_VERTEX_ARRAY:			return gVertexArray.enabled;
		case GL_NORMAL_ARRAY:			return gNormalArray.enabled;
		case GL_COLOR_ARRAY:			return gColorArray.enabled;
		case GL_TEXTURE_COORD_ARRAY:	return gUnits[gClientActiveUnit].texCoordArray.enabled;
		default:						return GL_FALSE;
	}
}

/****************************/
/*    CLIENT ARRAYS         */
/****************************/

static ClientArray* ClientArrayFor(GLenum array)
{
	switch (array)
	{
		case GL_VERTEX_ARRAY:			return &gVertexArray;
		case GL_NORMAL_ARRAY:			return &gNormalArray;
		case GL_COLOR_ARRAY:			return &gColorArray;
		case GL_TEXTURE_COORD_ARRAY:	return &gUnits[gClientActiveUnit].texCoordArray;
		default:						return NULL;
	}
}

void OGLC_EnableClientState(GLenum array)
{
	ClientArray* a = ClientArrayFor(array);
	if (a) a->enabled = true;
}

void OGLC_DisableClientState(GLenum array)
{
	ClientArray* a = ClientArrayFor(array);
	if (a) a->enabled = false;
}

void OGLC_VertexPointer(GLint size, GLenum type, GLsizei stride, const void* ptr)
{
	gVertexArray.size = size;
	gVertexArray.type = type;
	gVertexArray.stride = stride;
	gVertexArray.ptr = ptr;
}

void OGLC_NormalPointer(GLenum type, GLsizei stride, const void* ptr)
{
	gNormalArray.size = 3;
	gNormalArray.type = type;
	gNormalArray.stride = stride;
	gNormalArray.ptr = ptr;
}

void OGLC_ColorPointer(GLint size, GLenum type, GLsizei stride, const void* ptr)
{
	gColorArray.size = size;
	gColorArray.type = type;
	gColorArray.stride = stride;
	gColorArray.ptr = ptr;
}

void OGLC_TexCoordPointer(GLint size, GLenum type, GLsizei stride, const void* ptr)
{
	ClientArray* a = &gUnits[gClientActiveUnit].texCoordArray;
	a->size = size;
	a->type = type;
	a->stride = stride;
	a->ptr = ptr;
}

void OGLC_DrawElements(GLenum mode, GLsizei count, GLenum type, const void* indices)
{
	if (count <= 0 || !indices)
		return;

			/* FIND THE INDEX RANGE & CONVERT TO 32-BIT */

	size_t n = (size_t) count;
	size_t expanded = (mode == GL_QUADS) ? (n / 4 * 6) : n;
	GLuint* out = EnsureScratchIndices(n + expanded);		// first n: rebased copy; rest: quads expansion
	if (!out)
		return;

	GLuint lo = 0xFFFFFFFFu, hi = 0;

	switch (type)
	{
		case GL_UNSIGNED_INT:
		{
			const GLuint* src = (const GLuint*) indices;
			for (size_t i = 0; i < n; i++)
			{
				GLuint v = src[i];
				if (v < lo) lo = v;
				if (v > hi) hi = v;
			}
			for (size_t i = 0; i < n; i++)
				out[i] = src[i] - lo;
			break;
		}

		case GL_UNSIGNED_SHORT:
		{
			const GLushort* src = (const GLushort*) indices;
			for (size_t i = 0; i < n; i++)
			{
				GLuint v = src[i];
				if (v < lo) lo = v;
				if (v > hi) hi = v;
			}
			for (size_t i = 0; i < n; i++)
				out[i] = (GLuint) src[i] - lo;
			break;
		}

		case GL_UNSIGNED_BYTE:
		{
			const GLubyte* src = (const GLubyte*) indices;
			for (size_t i = 0; i < n; i++)
			{
				GLuint v = src[i];
				if (v < lo) lo = v;
				if (v > hi) hi = v;
			}
			for (size_t i = 0; i < n; i++)
				out[i] = (GLuint) src[i] - lo;
			break;
		}

		default:
			return;
	}

	const GLuint* drawIndices = out;
	size_t drawCount = n;

	if (mode == GL_QUADS)
	{
		drawCount = ExpandQuads(out, n, out + n);
		drawIndices = out + n;
		mode = GL_TRIANGLES;
	}

	DrawClientArrays(mode, drawIndices, drawCount, lo, (size_t) (hi - lo) + 1);
}

void OGLC_DrawArrays(GLenum mode, GLint first, GLsizei count)
{
	if (count <= 0 || first < 0)
		return;

	if (mode == GL_QUADS)
	{
		size_t n = (size_t) count - ((size_t) count % 4);
		if (n == 0)
			return;
		GLuint* idx = EnsureScratchIndices(n / 4 * 6);
		if (!idx)
			return;
		for (size_t q = 0; q < n / 4; q++)
		{
			GLuint base = (GLuint) (q * 4);
			idx[q*6+0] = base;   idx[q*6+1] = base+1; idx[q*6+2] = base+2;
			idx[q*6+3] = base;   idx[q*6+4] = base+2; idx[q*6+5] = base+3;
		}
		DrawClientArrays(GL_TRIANGLES, idx, n / 4 * 6, (size_t) first, n);
		return;
	}

	DrawClientArrays(mode, NULL, 0, (size_t) first, (size_t) count);
}

void OGLC_LockArrays(GLint first, GLsizei count)	{ (void) first; (void) count; }
void OGLC_UnlockArrays(void)						{ }

/****************************/
/*    TEXTURES              */
/****************************/

void OGLC_ActiveTexture(GLenum texture)
{
	int unit = (int) (texture - GL_TEXTURE0);
	if (unit < 0 || unit >= MAX_UNITS)
		return;
	if (unit != gActiveUnit || !gInitialized)
		glActiveTexture(texture);
	gActiveUnit = unit;
}

void OGLC_ClientActiveTexture(GLenum texture)
{
	int unit = (int) (texture - GL_TEXTURE0);
	if (unit < 0 || unit >= MAX_UNITS)
		return;
	gClientActiveUnit = unit;
}

void OGLC_BindTexture(GLenum target, GLuint texture)
{
	glBindTexture(target, texture);
	if (target == GL_TEXTURE_2D)
		gUnits[gActiveUnit].boundTexture = texture;
}

void OGLC_DeleteTextures(GLsizei n, const GLuint* textures)
{
	if (n <= 0 || !textures)
		return;

	for (GLsizei i = 0; i < n; i++)
	{
		GLuint name = textures[i];
		if ((size_t) name < gTextureOpaqueCapacity)
			gTextureOpaque[name] = 0;
		for (int u = 0; u < MAX_UNITS; u++)
		{
			if (gUnits[u].boundTexture == name)
				gUnits[u].boundTexture = 0;
		}
	}

	glDeleteTextures(n, textures);
}

static GLint FixTexParam(GLenum pname, GLint param)
{
	if ((pname == GL_TEXTURE_WRAP_S || pname == GL_TEXTURE_WRAP_T) && param == GL_CLAMP)
		return GL_CLAMP_TO_EDGE;
	return param;
}

void OGLC_TexParameteri(GLenum target, GLenum pname, GLint param)
{
	glTexParameteri(target, pname, FixTexParam(pname, param));
}

void OGLC_TexParameterf(GLenum target, GLenum pname, GLfloat param)
{
	switch (pname)
	{
		case GL_TEXTURE_WRAP_S:
		case GL_TEXTURE_WRAP_T:
		case GL_TEXTURE_MIN_FILTER:
		case GL_TEXTURE_MAG_FILTER:
			glTexParameteri(target, pname, FixTexParam(pname, (GLint) param));
			break;

		default:
			glTexParameterf(target, pname, param);
			break;
	}
}

void OGLC_TexEnvi(GLenum target, GLenum pname, GLint param)
{
	if (target != GL_TEXTURE_ENV)
		return;

	TexUnit* unit = &gUnits[gActiveUnit];
	switch (pname)
	{
		case GL_TEXTURE_ENV_MODE:	unit->envMode = (GLenum) param; break;
		case GL_COMBINE_RGB:		unit->combineRGB = (GLenum) param; break;
		case GL_COMBINE_ALPHA:		unit->combineAlpha = (GLenum) param; break;
		default:					break;
	}
}

void OGLC_TexEnvfv(GLenum target, GLenum pname, const GLfloat* params)
{
	if (target != GL_TEXTURE_ENV || !params)
		return;

	if (pname == GL_TEXTURE_ENV_COLOR)
		SDL_memcpy(gUnits[gActiveUnit].envColor, params, 4 * sizeof(GLfloat));
	else
		OGLC_TexEnvi(target, pname, (GLint) params[0]);
}

void OGLC_TexGeni(GLenum coord, GLenum pname, GLint param)
{
	if (pname != GL_TEXTURE_GEN_MODE)
		return;
	if (coord == GL_S)
		gUnits[gActiveUnit].genMode[0] = (GLenum) param;
	else if (coord == GL_T)
		gUnits[gActiveUnit].genMode[1] = (GLenum) param;
}

void OGLC_TexGenfv(GLenum coord, GLenum pname, const GLfloat* params)
{
	int c = (coord == GL_S) ? 0 : (coord == GL_T) ? 1 : -1;
	if (c < 0 || !params)
		return;

	TexUnit* unit = &gUnits[gActiveUnit];

	switch (pname)
	{
		case GL_TEXTURE_GEN_MODE:
			unit->genMode[c] = (GLenum) params[0];
			break;

		case GL_OBJECT_PLANE:
			SDL_memcpy(unit->objectPlane[c], params, 4 * sizeof(GLfloat));
			break;

		case GL_EYE_PLANE:
		{
			// Eye planes are transformed by the inverse of the modelview at specification time.
			GLfloat inv[16];
			const GLfloat* mv = gModelViewStack[gModelViewTop].m;
			if (Mat4_Invert(mv, inv))
			{
				// plane' = plane * inverse(MV)  (row vector times matrix)
				for (int col = 0; col < 4; col++)
				{
					unit->eyePlane[c][col] =
						params[0] * inv[col*4 + 0] +
						params[1] * inv[col*4 + 1] +
						params[2] * inv[col*4 + 2] +
						params[3] * inv[col*4 + 3];
				}
			}
			else
			{
				SDL_memcpy(unit->eyePlane[c], params, 4 * sizeof(GLfloat));
			}
			break;
		}

		default:
			break;
	}
}

/****************************/
/*    LIGHTING & MATERIAL   */
/****************************/

void OGLC_Lightfv(GLenum lightEnum, GLenum pname, const GLfloat* params)
{
	if (lightEnum < GL_LIGHT0 || lightEnum >= GL_LIGHT0 + MAX_LIGHTS || !params)
		return;

	Light* light = &gLights[lightEnum - GL_LIGHT0];

	switch (pname)
	{
		case GL_AMBIENT:
			SDL_memcpy(light->ambient, params, 4 * sizeof(GLfloat));
			break;

		case GL_DIFFUSE:
			SDL_memcpy(light->diffuse, params, 4 * sizeof(GLfloat));
			break;

		case GL_POSITION:
			Mat4_TransformVec4(gModelViewStack[gModelViewTop].m, params, light->positionEye);
			break;

		default:
			// Specular, spot and attenuation terms are unused by the game.
			break;
	}

	gLightSerial++;
}

void OGLC_LightModelfv(GLenum pname, const GLfloat* params)
{
	if (pname == GL_LIGHT_MODEL_AMBIENT && params)
	{
		SDL_memcpy(gSceneAmbient, params, 4 * sizeof(GLfloat));
		gLightSerial++;
	}
}

void OGLC_Materialfv(GLenum face, GLenum pname, const GLfloat* params)
{
	(void) face;
	if (!params)
		return;

	switch (pname)
	{
		case GL_AMBIENT:
			SDL_memcpy(gMatAmbient, params, 4 * sizeof(GLfloat));
			break;

		case GL_DIFFUSE:
			SDL_memcpy(gMatDiffuse, params, 4 * sizeof(GLfloat));
			break;

		case GL_AMBIENT_AND_DIFFUSE:
			SDL_memcpy(gMatAmbient, params, 4 * sizeof(GLfloat));
			SDL_memcpy(gMatDiffuse, params, 4 * sizeof(GLfloat));
			break;

		case GL_EMISSION:
			SDL_memcpy(gMatEmission, params, 4 * sizeof(GLfloat));
			break;

		default:
			break;
	}
}

void OGLC_ColorMaterial(GLenum face, GLenum mode)
{
	(void) face;
	gColorMaterialMode = mode;
}

void OGLC_ShadeModel(GLenum mode)
{
	(void) mode;		// smooth shading only
}

void OGLC_AlphaFunc(GLenum func, GLfloat ref)
{
	gAlphaFunc = func;
	gAlphaRef = ref;
}

void OGLC_Fogf(GLenum pname, GLfloat param)
{
	switch (pname)
	{
		case GL_FOG_MODE:		gFogMode = (GLenum) param; break;
		case GL_FOG_DENSITY:	gFogDensity = param; break;
		case GL_FOG_START:		gFogStart = param; break;
		case GL_FOG_END:		gFogEnd = param; break;
		default:				break;
	}
}

void OGLC_Fogi(GLenum pname, GLint param)
{
	if (pname == GL_FOG_MODE)
		gFogMode = (GLenum) param;
	else
		OGLC_Fogf(pname, (GLfloat) param);
}

void OGLC_Fogfv(GLenum pname, const GLfloat* params)
{
	if (!params)
		return;
	if (pname == GL_FOG_COLOR)
		SDL_memcpy(gFogColor, params, 4 * sizeof(GLfloat));
	else
		OGLC_Fogf(pname, params[0]);
}

/****************************/
/*    MISC STATE            */
/****************************/

void OGLC_Hint(GLenum target, GLenum mode)
{
	(void) target;
	(void) mode;
}

void OGLC_LineWidth(GLfloat width)
{
	// Wide lines are not portable to core/ES profiles (the game only uses
	// lines for debug overlays), so all lines are drawn 1 pixel wide.
	(void) width;
}

void OGLC_PolygonMode(GLenum face, GLenum mode)
{
	(void) face;
	gPolygonMode = (mode == GL_LINE) ? GL_LINE : GL_FILL;
}

void OGLC_BlendFunc(GLenum sfactor, GLenum dfactor)
{
	if (gBlendSrc == sfactor && gBlendDst == dfactor && gInitialized)
		return;
	glBlendFunc(sfactor, dfactor);
	gBlendSrc = sfactor;
	gBlendDst = dfactor;
}

void OGLC_DepthMask(GLboolean flag)
{
	flag = flag ? GL_TRUE : GL_FALSE;
	if (gDepthMask == flag && gInitialized)
		return;
	glDepthMask(flag);
	gDepthMask = flag;
}

void OGLC_ColorMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a)
{
	glColorMask(r, g, b, a);
	gColorMaskState[0] = r;
	gColorMaskState[1] = g;
	gColorMaskState[2] = b;
	gColorMaskState[3] = a;
}

/****************************/
/*    QUERIES               */
/****************************/

void OGLC_GetFloatv(GLenum pname, GLfloat* data)
{
	if (!data)
		return;

	switch (pname)
	{
		case GL_MODELVIEW_MATRIX:
			SDL_memcpy(data, gModelViewStack[gModelViewTop].m, 16 * sizeof(GLfloat));
			return;

		case GL_PROJECTION_MATRIX:
			SDL_memcpy(data, gProjectionStack[gProjectionTop].m, 16 * sizeof(GLfloat));
			return;

		case GL_TEXTURE_MATRIX:
		{
			const TexUnit* unit = &gUnits[gActiveUnit];
			SDL_memcpy(data, unit->matrixStack[unit->matrixTop].m, 16 * sizeof(GLfloat));
			return;
		}

		case GL_CURRENT_COLOR:
			SDL_memcpy(data, gCurrentColor, 4 * sizeof(GLfloat));
			return;

		case GL_CURRENT_NORMAL:
			SDL_memcpy(data, gCurrentNormal, 3 * sizeof(GLfloat));
			return;

		case GL_CURRENT_TEXTURE_COORDS:
			SDL_memcpy(data, gUnits[gActiveUnit].currentTexCoord, 4 * sizeof(GLfloat));
			return;

		case GL_FOG_COLOR:
			SDL_memcpy(data, gFogColor, 4 * sizeof(GLfloat));
			return;

		case GL_FOG_START:			*data = gFogStart; return;
		case GL_FOG_END:			*data = gFogEnd; return;
		case GL_FOG_DENSITY:		*data = gFogDensity; return;
		case GL_ALPHA_TEST_REF:		*data = gAlphaRef; return;

		case GL_LIGHT_MODEL_AMBIENT:
			SDL_memcpy(data, gSceneAmbient, 4 * sizeof(GLfloat));
			return;

		default:
			glGetFloatv(pname, data);
			return;
	}
}

void OGLC_GetIntegerv(GLenum pname, GLint* data)
{
	if (!data)
		return;

	switch (pname)
	{
		case GL_BLEND_SRC:
		case GL_BLEND_SRC_RGB:
		case GL_BLEND_SRC_ALPHA:
			*data = (GLint) gBlendSrc;
			return;

		case GL_BLEND_DST:
		case GL_BLEND_DST_RGB:
		case GL_BLEND_DST_ALPHA:
			*data = (GLint) gBlendDst;
			return;

		case GL_MATRIX_MODE:			*data = (GLint) gMatrixMode; return;
		case GL_ACTIVE_TEXTURE:			*data = (GLint) (GL_TEXTURE0 + gActiveUnit); return;
		case GL_CLIENT_ACTIVE_TEXTURE:	*data = (GLint) (GL_TEXTURE0 + gClientActiveUnit); return;
		case GL_ALPHA_TEST_FUNC:		*data = (GLint) gAlphaFunc; return;
		case GL_FOG_MODE:				*data = (GLint) gFogMode; return;
		case GL_TEXTURE_BINDING_2D:		*data = (GLint) gUnits[gActiveUnit].boundTexture; return;
		case GL_DEPTH_WRITEMASK:		*data = gDepthMask ? 1 : 0; return;

		default:
			glGetIntegerv(pname, data);
			return;
	}
}

void OGLC_GetBooleanv(GLenum pname, GLboolean* data)
{
	if (!data)
		return;

	switch (pname)
	{
		case GL_DEPTH_WRITEMASK:
			*data = gDepthMask;
			return;

		case GL_COLOR_WRITEMASK:
			SDL_memcpy(data, gColorMaskState, 4 * sizeof(GLboolean));
			return;

		default:
		{
			GLboolean b = OGLC_IsEnabled(pname);
			if (PassThroughCap(pname) || ShadowCap(pname))
				*data = b;
			else
				glGetBooleanv(pname, data);
			return;
		}
	}
}
