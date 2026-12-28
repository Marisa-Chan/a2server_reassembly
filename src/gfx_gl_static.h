#ifndef GFX_GL_STATIC_H
#define GFX_GL_STATIC_H

#include "SDL3/SDL_opengl.h"

typedef void (APIENTRY *PFNGLACTIVETEXTUREPROC)(GLenum texture);
typedef void (APIENTRY *PFNGLBINDTEXTUREPROC_T)(GLenum target, GLuint texture);
typedef void (APIENTRY *PFNGLBLENDFUNCPROC_T)(GLenum sfactor, GLenum dfactor);
typedef void (APIENTRY *PFNGLDELETETEXTURESPROC_T)(GLsizei n, const GLuint* textures);
typedef void (APIENTRY *PFNGLDISABLEPROC_T)(GLenum cap);
typedef void (APIENTRY *PFNGLDRAWARRAYSINSTANCEDBASEINSTANCEPROC_T)(GLenum mode, GLint first, GLsizei count, GLsizei primcount, GLuint baseinstance);
typedef void (APIENTRY *PFNGLDRAWARRAYSINSTANCEDPROC_T)(GLenum mode, GLint first, GLsizei count, GLsizei primcount);
typedef void (APIENTRY *PFNGLDRAWARRAYSPROC_T)(GLenum mode, GLint first, GLsizei count);
typedef void (APIENTRY *PFNGLENABLEPROC_T)(GLenum cap);
typedef void (APIENTRY *PFNGLGENTEXTURESPROC_T)(GLsizei n, GLuint* textures);
typedef void (APIENTRY *PFNGLPIXELSTOREIPROC_T)(GLenum, GLint);
typedef void (APIENTRY *PFNGLREADPIXELSPROC_T)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*);
typedef void (APIENTRY *PFNGLTEXIMAGE2DPROC_T)(GLenum target, GLint level, GLint internalformat,
                                                    GLsizei width, GLsizei height, GLint border,
                                                    GLenum format, GLenum type, const void* pixels);
typedef void (APIENTRY *PFNGLTEXPARAMETERIPROC_T)(GLenum target, GLenum pname, GLint param);
typedef void (APIENTRY *PFNGLTEXSUBIMAGE2DPROC_T)(GLenum target, GLint level, GLint xoffset,
                                                      GLint yoffset, GLsizei width, GLsizei height,
                                                      GLenum format, GLenum type, const void* pixels);
typedef void (APIENTRY *PFNGLVERTEXATTRIBDIVISORPROC_T)(GLuint index, GLuint divisor);

namespace OpenGL3 {
extern PFNGLACTIVETEXTUREPROC glActiveTexture_;
extern PFNGLATTACHSHADERPROC glAttachShader_;
extern PFNGLBINDBUFFERPROC glBindBuffer_;
extern PFNGLBINDFRAMEBUFFERPROC glBindFramebuffer_;
extern PFNGLBINDTEXTUREPROC_T glBindTexture_;
extern PFNGLBINDVERTEXARRAYPROC glBindVertexArray_;
extern PFNGLBLENDFUNCPROC_T glBlendFunc_;
extern PFNGLBUFFERDATAPROC glBufferData_;
extern PFNGLBUFFERSUBDATAPROC glBufferSubData_;
extern PFNGLCHECKFRAMEBUFFERSTATUSPROC glCheckFramebufferStatus_;
extern PFNGLCOMPILESHADERPROC glCompileShader_;
extern PFNGLCREATEPROGRAMPROC glCreateProgram_;
extern PFNGLCREATESHADERPROC glCreateShader_;
extern PFNGLDELETEBUFFERSPROC glDeleteBuffers_;
extern PFNGLDELETEFRAMEBUFFERSPROC glDeleteFramebuffers_;
extern PFNGLDELETEPROGRAMPROC glDeleteProgram_;
extern PFNGLDELETESHADERPROC glDeleteShader_;
extern PFNGLDELETETEXTURESPROC_T glDeleteTextures_;
extern PFNGLDELETEVERTEXARRAYSPROC glDeleteVertexArrays_;
extern PFNGLDISABLEPROC_T glDisable_;
extern PFNGLDRAWARRAYSINSTANCEDBASEINSTANCEPROC_T glDrawArraysInstancedBaseInstance_;
extern PFNGLDRAWARRAYSINSTANCEDPROC_T glDrawArraysInstanced_;
extern PFNGLDRAWARRAYSPROC_T glDrawArrays_;
extern PFNGLENABLEVERTEXATTRIBARRAYPROC glEnableVertexAttribArray_;
extern PFNGLENABLEPROC_T glEnable_;
extern PFNGLFRAMEBUFFERTEXTURE2DPROC glFramebufferTexture2D_;
extern PFNGLGENBUFFERSPROC glGenBuffers_;
extern PFNGLGENFRAMEBUFFERSPROC glGenFramebuffers_;
extern PFNGLGENTEXTURESPROC_T glGenTextures_;
extern PFNGLGENVERTEXARRAYSPROC glGenVertexArrays_;
extern PFNGLGETPROGRAMINFOLOGPROC glGetProgramInfoLog_;
extern PFNGLGETPROGRAMIVPROC glGetProgramiv_;
extern PFNGLGETSHADERINFOLOGPROC glGetShaderInfoLog_;
extern PFNGLGETSHADERIVPROC glGetShaderiv_;
extern PFNGLGETUNIFORMLOCATIONPROC glGetUniformLocation_;
extern PFNGLLINKPROGRAMPROC glLinkProgram_;
extern PFNGLPIXELSTOREIPROC_T glPixelStorei_;
extern PFNGLREADPIXELSPROC_T glReadPixels_;
extern PFNGLSHADERSOURCEPROC glShaderSource_;
extern PFNGLTEXIMAGE2DPROC_T glTexImage2D_;
extern PFNGLTEXPARAMETERIPROC_T glTexParameteri_;
extern PFNGLTEXSUBIMAGE2DPROC_T glTexSubImage2D_;
extern PFNGLUNIFORM1FPROC glUniform1f_;
extern PFNGLUNIFORM1IPROC glUniform1i_;
extern PFNGLUNIFORM2FPROC glUniform2f_;
extern PFNGLUNIFORM3FPROC glUniform3f_;
extern PFNGLUNIFORM4FPROC glUniform4f_;
extern PFNGLUSEPROGRAMPROC glUseProgram_;
extern PFNGLVERTEXATTRIBDIVISORPROC_T glVertexAttribDivisor_;
extern PFNGLVERTEXATTRIBPOINTERPROC glVertexAttribPointer_;
}

#endif
