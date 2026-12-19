/* OpenGL 3.3 core functions, from the context through SDL_GL_GetProcAddress (gl_load.c): no OpenGL library is linked, so
 * the program starts where there is none. Types and constants come from SDL's headers. Include this, not SDL_opengl.h. */
#ifndef PWR_GL_LOAD_H
#define PWR_GL_LOAD_H
#include <SDL_opengl.h>

/* X(return type, name, (parameters)) */
#define NL_GL_FUNCS(X) \
    X(const GLubyte *, glGetString, (GLenum name)) \
    X(const GLubyte *, glGetStringi, (GLenum name, GLuint index)) \
    X(void, glGetIntegerv, (GLenum pname, GLint *data)) \
    X(GLenum, glGetError, (void)) \
    X(void, glViewport, (GLint x, GLint y, GLsizei w, GLsizei h)) \
    X(void, glScissor, (GLint x, GLint y, GLsizei w, GLsizei h)) \
    X(void, glEnable, (GLenum cap)) \
    X(void, glDisable, (GLenum cap)) \
    X(void, glBlendFunc, (GLenum s, GLenum d)) \
    X(void, glBlendFuncSeparate, (GLenum sc, GLenum dc, GLenum sa, GLenum da)) \
    X(void, glBlendEquationSeparate, (GLenum c, GLenum a)) \
    X(void, glBlendColor, (GLfloat r, GLfloat g, GLfloat b, GLfloat a)) \
    X(void, glColorMask, (GLboolean r, GLboolean g, GLboolean b, GLboolean a)) \
    X(void, glDepthMask, (GLboolean flag)) \
    X(void, glDepthFunc, (GLenum func)) \
    X(void, glStencilFunc, (GLenum func, GLint ref, GLuint mask)) \
    X(void, glStencilOp, (GLenum sfail, GLenum dpfail, GLenum dppass)) \
    X(void, glStencilMask, (GLuint mask)) \
    X(void, glCullFace, (GLenum mode)) \
    X(void, glFrontFace, (GLenum mode)) \
    X(void, glClearColor, (GLfloat r, GLfloat g, GLfloat b, GLfloat a)) \
    X(void, glClearDepth, (GLdouble d)) \
    X(void, glClearStencil, (GLint s)) \
    X(void, glClear, (GLbitfield mask)) \
    X(void, glClearBufferfv, (GLenum buffer, GLint drawbuffer, const GLfloat *value)) \
    X(void, glClearBufferfi, (GLenum buffer, GLint drawbuffer, GLfloat depth, GLint stencil)) \
    X(void, glFinish, (void)) \
    X(void, glFlush, (void)) \
    X(void, glPixelStorei, (GLenum pname, GLint param)) \
    X(void, glReadPixels, (GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, void *pixels)) \
    X(void, glReadBuffer, (GLenum src)) \
    X(void, glDrawBuffer, (GLenum buf)) \
    X(void, glDrawArrays, (GLenum mode, GLint first, GLsizei count)) \
    X(void, glDrawElements, (GLenum mode, GLsizei count, GLenum type, const void *indices)) \
    X(void, glDrawElementsBaseVertex, (GLenum mode, GLsizei count, GLenum type, const void *indices, GLint basevertex)) \
    /* textures */ \
    X(void, glGenTextures, (GLsizei n, GLuint *textures)) \
    X(void, glDeleteTextures, (GLsizei n, const GLuint *textures)) \
    X(void, glBindTexture, (GLenum target, GLuint texture)) \
    X(void, glActiveTexture, (GLenum texture)) \
    X(void, glTexImage2D, (GLenum target, GLint level, GLint internalformat, GLsizei w, GLsizei h, GLint border, GLenum format, GLenum type, const void *pixels)) \
    X(void, glTexSubImage2D, (GLenum target, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, const void *pixels)) \
    X(void, glTexParameteri, (GLenum target, GLenum pname, GLint param)) \
    X(void, glTexParameterf, (GLenum target, GLenum pname, GLfloat param)) \
    X(void, glTexParameterfv, (GLenum target, GLenum pname, const GLfloat *params)) \
    X(void, glTexBuffer, (GLenum target, GLenum internalformat, GLuint buffer)) \
    X(void, glGenerateMipmap, (GLenum target)) \
    X(void, glCopyTexSubImage2D, (GLenum target, GLint level, GLint x, GLint y, GLint sx, GLint sy, GLsizei w, GLsizei h)) \
    X(void, glGenSamplers, (GLsizei n, GLuint *samplers)) \
    X(void, glDeleteSamplers, (GLsizei n, const GLuint *samplers)) \
    X(void, glBindSampler, (GLuint unit, GLuint sampler)) \
    X(void, glSamplerParameteri, (GLuint sampler, GLenum pname, GLint param)) \
    X(void, glSamplerParameterf, (GLuint sampler, GLenum pname, GLfloat param)) \
    /* framebuffers */ \
    X(void, glGenFramebuffers, (GLsizei n, GLuint *framebuffers)) \
    X(void, glDeleteFramebuffers, (GLsizei n, const GLuint *framebuffers)) \
    X(void, glBindFramebuffer, (GLenum target, GLuint framebuffer)) \
    X(void, glFramebufferTexture2D, (GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level)) \
    X(GLenum, glCheckFramebufferStatus, (GLenum target)) \
    X(void, glBlitFramebuffer, (GLint sx0, GLint sy0, GLint sx1, GLint sy1, GLint dx0, GLint dy0, GLint dx1, GLint dy1, GLbitfield mask, GLenum filter)) \
    X(void, glDrawBuffers, (GLsizei n, const GLenum *bufs)) \
    /* buffers, vertex arrays */ \
    X(void, glGenBuffers, (GLsizei n, GLuint *buffers)) \
    X(void, glDeleteBuffers, (GLsizei n, const GLuint *buffers)) \
    X(void, glBindBuffer, (GLenum target, GLuint buffer)) \
    X(void, glBindBufferBase, (GLenum target, GLuint index, GLuint buffer)) \
    X(void, glBindBufferRange, (GLenum target, GLuint index, GLuint buffer, GLintptr offset, GLsizeiptr size)) \
    X(void, glBufferData, (GLenum target, GLsizeiptr size, const void *data, GLenum usage)) \
    X(void, glBufferSubData, (GLenum target, GLintptr offset, GLsizeiptr size, const void *data)) \
    X(void *, glMapBufferRange, (GLenum target, GLintptr offset, GLsizeiptr length, GLbitfield access)) \
    X(GLboolean, glUnmapBuffer, (GLenum target)) \
    X(void, glGenVertexArrays, (GLsizei n, GLuint *arrays)) \
    X(void, glDeleteVertexArrays, (GLsizei n, const GLuint *arrays)) \
    X(void, glBindVertexArray, (GLuint array)) \
    X(void, glEnableVertexAttribArray, (GLuint index)) \
    X(void, glDisableVertexAttribArray, (GLuint index)) \
    X(void, glVertexAttribPointer, (GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void *pointer)) \
    X(void, glVertexAttribIPointer, (GLuint index, GLint size, GLenum type, GLsizei stride, const void *pointer)) \
    /* shaders */ \
    X(GLuint, glCreateShader, (GLenum type)) \
    X(void, glShaderSource, (GLuint shader, GLsizei count, const GLchar *const *string, const GLint *length)) \
    X(void, glCompileShader, (GLuint shader)) \
    X(void, glGetShaderiv, (GLuint shader, GLenum pname, GLint *params)) \
    X(void, glGetShaderInfoLog, (GLuint shader, GLsizei size, GLsizei *length, GLchar *log)) \
    X(void, glDeleteShader, (GLuint shader)) \
    X(GLuint, glCreateProgram, (void)) \
    X(void, glAttachShader, (GLuint program, GLuint shader)) \
    X(void, glBindAttribLocation, (GLuint program, GLuint index, const GLchar *name)) \
    X(void, glLinkProgram, (GLuint program)) \
    X(void, glGetProgramiv, (GLuint program, GLenum pname, GLint *params)) \
    X(void, glGetProgramInfoLog, (GLuint program, GLsizei size, GLsizei *length, GLchar *log)) \
    X(void, glDeleteProgram, (GLuint program)) \
    X(void, glUseProgram, (GLuint program)) \
    X(GLint, glGetUniformLocation, (GLuint program, const GLchar *name)) \
    X(GLuint, glGetUniformBlockIndex, (GLuint program, const GLchar *name)) \
    X(void, glUniformBlockBinding, (GLuint program, GLuint index, GLuint binding)) \
    X(void, glUniform1i, (GLint location, GLint v)) \
    X(void, glUniform4fv, (GLint location, GLsizei count, const GLfloat *v)) \
    /* sync */ \
    X(GLsync, glFenceSync, (GLenum condition, GLbitfield flags)) \
    X(GLenum, glClientWaitSync, (GLsync sync, GLbitfield flags, GLuint64 timeout)) \
    X(void, glWaitSync, (GLsync sync, GLbitfield flags, GLuint64 timeout)) \
    X(void, glDeleteSync, (GLsync sync)) \
    /* timer queries (core 3.3) */ \
    X(void, glGenQueries, (GLsizei n, GLuint *ids)) \
    X(void, glDeleteQueries, (GLsizei n, const GLuint *ids)) \
    X(void, glBeginQuery, (GLenum target, GLuint id)) \
    X(void, glEndQuery, (GLenum target)) \
    X(void, glGetQueryObjectiv, (GLuint id, GLenum pname, GLint *params)) \
    X(void, glGetQueryObjectui64v, (GLuint id, GLenum pname, GLuint64 *params))

#define X(ret, name, args) typedef ret (APIENTRY *nl_pfn_##name) args; extern nl_pfn_##name nl_##name;
NL_GL_FUNCS(X)
#undef X
/* the calls below go through the table */
#define glGetString nl_glGetString
#define glGetStringi nl_glGetStringi
#define glGetIntegerv nl_glGetIntegerv
#define glGetError nl_glGetError
#define glViewport nl_glViewport
#define glScissor nl_glScissor
#define glEnable nl_glEnable
#define glDisable nl_glDisable
#define glBlendFunc nl_glBlendFunc
#define glBlendFuncSeparate nl_glBlendFuncSeparate
#define glBlendEquationSeparate nl_glBlendEquationSeparate
#define glBlendColor nl_glBlendColor
#define glColorMask nl_glColorMask
#define glDepthMask nl_glDepthMask
#define glDepthFunc nl_glDepthFunc
#define glStencilFunc nl_glStencilFunc
#define glStencilOp nl_glStencilOp
#define glStencilMask nl_glStencilMask
#define glCullFace nl_glCullFace
#define glFrontFace nl_glFrontFace
#define glClearColor nl_glClearColor
#define glClearDepth nl_glClearDepth
#define glClearStencil nl_glClearStencil
#define glClear nl_glClear
#define glClearBufferfv nl_glClearBufferfv
#define glClearBufferfi nl_glClearBufferfi
#define glFinish nl_glFinish
#define glFlush nl_glFlush
#define glPixelStorei nl_glPixelStorei
#define glReadPixels nl_glReadPixels
#define glReadBuffer nl_glReadBuffer
#define glDrawBuffer nl_glDrawBuffer
#define glDrawArrays nl_glDrawArrays
#define glDrawElements nl_glDrawElements
#define glDrawElementsBaseVertex nl_glDrawElementsBaseVertex
#define glGenTextures nl_glGenTextures
#define glDeleteTextures nl_glDeleteTextures
#define glBindTexture nl_glBindTexture
#define glActiveTexture nl_glActiveTexture
#define glTexImage2D nl_glTexImage2D
#define glTexSubImage2D nl_glTexSubImage2D
#define glTexParameteri nl_glTexParameteri
#define glTexParameterf nl_glTexParameterf
#define glTexParameterfv nl_glTexParameterfv
#define glTexBuffer nl_glTexBuffer
#define glGenerateMipmap nl_glGenerateMipmap
#define glCopyTexSubImage2D nl_glCopyTexSubImage2D
#define glGenSamplers nl_glGenSamplers
#define glDeleteSamplers nl_glDeleteSamplers
#define glBindSampler nl_glBindSampler
#define glSamplerParameteri nl_glSamplerParameteri
#define glSamplerParameterf nl_glSamplerParameterf
#define glGenFramebuffers nl_glGenFramebuffers
#define glDeleteFramebuffers nl_glDeleteFramebuffers
#define glBindFramebuffer nl_glBindFramebuffer
#define glFramebufferTexture2D nl_glFramebufferTexture2D
#define glCheckFramebufferStatus nl_glCheckFramebufferStatus
#define glBlitFramebuffer nl_glBlitFramebuffer
#define glDrawBuffers nl_glDrawBuffers
#define glGenBuffers nl_glGenBuffers
#define glDeleteBuffers nl_glDeleteBuffers
#define glBindBuffer nl_glBindBuffer
#define glBindBufferBase nl_glBindBufferBase
#define glBindBufferRange nl_glBindBufferRange
#define glBufferData nl_glBufferData
#define glBufferSubData nl_glBufferSubData
#define glMapBufferRange nl_glMapBufferRange
#define glUnmapBuffer nl_glUnmapBuffer
#define glGenVertexArrays nl_glGenVertexArrays
#define glDeleteVertexArrays nl_glDeleteVertexArrays
#define glBindVertexArray nl_glBindVertexArray
#define glEnableVertexAttribArray nl_glEnableVertexAttribArray
#define glDisableVertexAttribArray nl_glDisableVertexAttribArray
#define glVertexAttribPointer nl_glVertexAttribPointer
#define glVertexAttribIPointer nl_glVertexAttribIPointer
#define glCreateShader nl_glCreateShader
#define glShaderSource nl_glShaderSource
#define glCompileShader nl_glCompileShader
#define glGetShaderiv nl_glGetShaderiv
#define glGetShaderInfoLog nl_glGetShaderInfoLog
#define glDeleteShader nl_glDeleteShader
#define glCreateProgram nl_glCreateProgram
#define glAttachShader nl_glAttachShader
#define glBindAttribLocation nl_glBindAttribLocation
#define glLinkProgram nl_glLinkProgram
#define glGetProgramiv nl_glGetProgramiv
#define glGetProgramInfoLog nl_glGetProgramInfoLog
#define glDeleteProgram nl_glDeleteProgram
#define glUseProgram nl_glUseProgram
#define glGetUniformLocation nl_glGetUniformLocation
#define glGetUniformBlockIndex nl_glGetUniformBlockIndex
#define glUniformBlockBinding nl_glUniformBlockBinding
#define glUniform1i nl_glUniform1i
#define glUniform4fv nl_glUniform4fv
#define glFenceSync nl_glFenceSync
#define glClientWaitSync nl_glClientWaitSync
#define glWaitSync nl_glWaitSync
#define glDeleteSync nl_glDeleteSync
#define glGenQueries nl_glGenQueries
#define glDeleteQueries nl_glDeleteQueries
#define glBeginQuery nl_glBeginQuery
#define glEndQuery nl_glEndQuery
#define glGetQueryObjectiv nl_glGetQueryObjectiv
#define glGetQueryObjectui64v nl_glGetQueryObjectui64v

/* every function from the current context; 0 when one is missing (its name in *missing) */
int nl_gl_load(const char **missing);
/* the context's version (e.g. 33, 46) and whether it has an extension */
int nl_gl_version(void);
int nl_gl_has(const char *ext);
/* a program from vertex and fragment GLSL written for Vulkan (shaders/): their #version line is replaced by `header`
   (e.g. "#version 330 core"), VARYING(n) is defined empty (GLSL 3.30 matches varyings by name) and gl_VertexIndex is
   gl_VertexID. 0 on failure, logged with `name`. */
GLuint nl_gl_program(const char *name, const char *header, const char *vs, const char *fs);
/* the same in steps: one shader (header NULL: src as it is, its own #version line kept), and a program of two */
GLuint nl_gl_shader(const char *name, GLenum type, const char *header, const char *src);
GLuint nl_gl_link(const char *name, GLuint vs, GLuint fs);
#ifdef __SWITCH__
#include "nl_gl_lock.h"   /* its driver takes one thread at a time: each call under a lock */
#endif
#endif
