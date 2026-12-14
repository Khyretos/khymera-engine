#pragma once

// The OpenGL 3.3 core / OpenGL ES 3.0 functions the GL backend calls
// (docs/plans/rhi.md, R2), loaded at run time from whatever made the context
// (SDL, EGL), so the engine links no GL library. Only what both GL 3.3 and
// GLES 3.0 have, plus a few optional ones checked before use.

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace khy::rhi::gl {

using GLenum = unsigned int;
using GLboolean = unsigned char;
using GLbitfield = unsigned int;
using GLint = int;
using GLuint = unsigned int;
using GLsizei = int;
using GLfloat = float;
using GLchar = char;
using GLubyte = unsigned char;
using GLintptr = std::ptrdiff_t;
using GLsizeiptr = std::ptrdiff_t;

// The constants used (values from the Khronos registry, the same in GL and GLES).
inline constexpr GLenum kNoError = 0, kZero = 0, kOne = 1, kFalse = 0, kTrue = 1;
inline constexpr GLenum kPoints = 0x0000, kLines = 0x0001, kTriangles = 0x0004, kTriangleStrip = 0x0005;
inline constexpr GLenum kNever = 0x0200, kLess = 0x0201, kEqual = 0x0202, kLequal = 0x0203, kGreater = 0x0204, kNotEqual = 0x0205,
                        kGequal = 0x0206, kAlways = 0x0207;
inline constexpr GLenum kSrcColor = 0x0300, kOneMinusSrcColor = 0x0301, kSrcAlpha = 0x0302, kOneMinusSrcAlpha = 0x0303, kDstColor = 0x0306,
                        kOneMinusDstColor = 0x0307;
inline constexpr GLenum kFront = 0x0404, kBack = 0x0405, kCw = 0x0900, kCcw = 0x0901;
inline constexpr GLenum kCullFace = 0x0B44, kDepthTest = 0x0B71, kStencilTest = 0x0B90, kBlend = 0x0BE2, kScissorTest = 0x0C11,
                        kPolygonOffsetFill = 0x8037, kFramebufferSrgb = 0x8DB9;
inline constexpr GLenum kKeep = 0x1E00, kReplace = 0x1E01, kIncr = 0x1E02, kDecr = 0x1E03;
inline constexpr GLenum kVendor = 0x1F00, kRenderer = 0x1F01, kVersion = 0x1F02, kExtensions = 0x1F03, kNumExtensions = 0x821D;
inline constexpr GLenum kUnsignedByte = 0x1401, kUnsignedShort = 0x1403, kUnsignedInt = 0x1405, kFloat = 0x1406, kHalfFloat = 0x140B;
inline constexpr GLenum kRgba = 0x1908, kRgba8 = 0x8058, kSrgb8Alpha8 = 0x8C43, kRgba16f = 0x881A, kDepthComponent = 0x1902,
                        kDepth24Stencil8 = 0x88F0, kDepthStencil = 0x84F9, kUnsignedInt248 = 0x84FA;
inline constexpr GLenum kBptcUnorm = 0x8E8C, kBptcSrgb = 0x8E8D; // GL_COMPRESSED_RGBA_BPTC_UNORM / SRGB_ALPHA_BPTC_UNORM
inline constexpr GLenum kAstc4x4 = 0x93B0, kAstc6x6 = 0x93B4, kAstc4x4Srgb = 0x93D0, kAstc6x6Srgb = 0x93D4;
inline constexpr GLenum kTexture2d = 0x0DE1, kTexture0 = 0x84C0;
inline constexpr GLenum kTextureMagFilter = 0x2800, kTextureMinFilter = 0x2801, kTextureWrapS = 0x2802, kTextureWrapT = 0x2803,
                        kTextureMaxLevel = 0x813D, kTextureMaxAnisotropy = 0x84FE, kMaxTextureMaxAnisotropy = 0x84FF;
inline constexpr GLenum kNearest = 0x2600, kLinear = 0x2601, kNearestMipmapNearest = 0x2700, kLinearMipmapNearest = 0x2701,
                        kNearestMipmapLinear = 0x2702, kLinearMipmapLinear = 0x2703, kRepeat = 0x2901, kClampToEdge = 0x812F;
inline constexpr GLenum kUnpackAlignment = 0x0CF5, kPackAlignment = 0x0D05;
inline constexpr GLenum kArrayBuffer = 0x8892, kElementArrayBuffer = 0x8893, kUniformBuffer = 0x8A11, kCopyWriteBuffer = 0x8F37,
                        kShaderStorageBuffer = 0x90D2;
inline constexpr GLenum kStaticDraw = 0x88E4, kDynamicDraw = 0x88E8;
inline constexpr GLenum kFragmentShader = 0x8B30, kVertexShader = 0x8B31, kCompileStatus = 0x8B81, kLinkStatus = 0x8B82, kInfoLogLength = 0x8B84;
inline constexpr GLuint kInvalidIndex = 0xFFFFFFFFu;
inline constexpr GLenum kUniformBlockDataSize = 0x8A40;
inline constexpr GLenum kFramebuffer = 0x8D40, kReadFramebuffer = 0x8CA8, kDrawFramebuffer = 0x8CA9, kRenderbuffer = 0x8D41,
                        kColorAttachment0 = 0x8CE0, kDepthAttachment = 0x8D00, kDepthStencilAttachment = 0x821A,
                        kFramebufferComplete = 0x8CD5;
inline constexpr GLenum kNone = 0, kDepthComponent24 = 0x81A6, kTextureCompareMode = 0x884C, kTextureCompareFunc = 0x884D,
                        kCompareRefToTexture = 0x884E;
inline constexpr GLbitfield kColorBufferBit = 0x4000, kDepthBufferBit = 0x0100, kStencilBufferBit = 0x0400;
inline constexpr GLenum kMaxTextureImageUnits = 0x8872, kMaxUniformBufferBindings = 0x8A2F, kUniformBufferOffsetAlignment = 0x8A34;

// Each entry: return type, name, parameters. GL_FN(ret, name, params).
#define KHY_GL_FUNCTIONS(GL_FN)                                                                                          \
    GL_FN(GLenum, GetError, ())                                                                                          \
    GL_FN(const GLubyte*, GetString, (GLenum name))                                                                      \
    GL_FN(const GLubyte*, GetStringi, (GLenum name, GLuint index))                                                       \
    GL_FN(void, GetIntegerv, (GLenum pname, GLint * data))                                                               \
    GL_FN(void, GetFloatv, (GLenum pname, GLfloat * data))                                                               \
    GL_FN(void, Enable, (GLenum cap))                                                                                    \
    GL_FN(void, Disable, (GLenum cap))                                                                                   \
    GL_FN(void, CullFace, (GLenum mode))                                                                                 \
    GL_FN(void, FrontFace, (GLenum mode))                                                                                \
    GL_FN(void, DepthMask, (GLboolean flag))                                                                             \
    GL_FN(void, DepthFunc, (GLenum func))                                                                                \
    GL_FN(void, BlendFuncSeparate, (GLenum sfactorRGB, GLenum dfactorRGB, GLenum sfactorAlpha, GLenum dfactorAlpha))     \
    GL_FN(void, ColorMask, (GLboolean r, GLboolean g, GLboolean b, GLboolean a))                                         \
    GL_FN(void, StencilFunc, (GLenum func, GLint ref, GLuint mask))                                                      \
    GL_FN(void, StencilOp, (GLenum fail, GLenum zfail, GLenum zpass))                                                    \
    GL_FN(void, StencilMask, (GLuint mask))                                                                              \
    GL_FN(void, PolygonOffset, (GLfloat factor, GLfloat units))                                                          \
    GL_FN(void, Viewport, (GLint x, GLint y, GLsizei width, GLsizei height))                                             \
    GL_FN(void, Scissor, (GLint x, GLint y, GLsizei width, GLsizei height))                                              \
    GL_FN(void, Clear, (GLbitfield mask))                                                                                \
    GL_FN(void, ClearColor, (GLfloat r, GLfloat g, GLfloat b, GLfloat a))                                                \
    GL_FN(void, ClearStencil, (GLint s))                                                                                 \
    GL_FN(void, GenBuffers, (GLsizei n, GLuint * buffers))                                                               \
    GL_FN(void, DeleteBuffers, (GLsizei n, const GLuint* buffers))                                                       \
    GL_FN(void, BindBuffer, (GLenum target, GLuint buffer))                                                              \
    GL_FN(void, BufferData, (GLenum target, GLsizeiptr size, const void* data, GLenum usage))                            \
    GL_FN(void, BufferSubData, (GLenum target, GLintptr offset, GLsizeiptr size, const void* data))                      \
    GL_FN(void, BindBufferRange, (GLenum target, GLuint index, GLuint buffer, GLintptr offset, GLsizeiptr size))         \
    GL_FN(void, GenVertexArrays, (GLsizei n, GLuint * arrays))                                                           \
    GL_FN(void, DeleteVertexArrays, (GLsizei n, const GLuint* arrays))                                                   \
    GL_FN(void, BindVertexArray, (GLuint array))                                                                         \
    GL_FN(void, EnableVertexAttribArray, (GLuint index))                                                                 \
    GL_FN(void, DisableVertexAttribArray, (GLuint index))                                                                \
    GL_FN(void, VertexAttribPointer, (GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void* pointer)) \
    GL_FN(void, VertexAttribDivisor, (GLuint index, GLuint divisor))                                                     \
    GL_FN(void, GenTextures, (GLsizei n, GLuint * textures))                                                             \
    GL_FN(void, DeleteTextures, (GLsizei n, const GLuint* textures))                                                     \
    GL_FN(void, BindTexture, (GLenum target, GLuint texture))                                                            \
    GL_FN(void, ActiveTexture, (GLenum texture))                                                                         \
    GL_FN(void, TexImage2D, (GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLint border, GLenum format, GLenum type, const void* pixels)) \
    GL_FN(void, TexSubImage2D, (GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width, GLsizei height, GLenum format, GLenum type, const void* pixels)) \
    GL_FN(void, CompressedTexImage2D, (GLenum target, GLint level, GLenum internalformat, GLsizei width, GLsizei height, GLint border, GLsizei imageSize, const void* data)) \
    GL_FN(void, TexParameteri, (GLenum target, GLenum pname, GLint param))                                               \
    GL_FN(void, PixelStorei, (GLenum pname, GLint param))                                                               \
    GL_FN(void, GenSamplers, (GLsizei count, GLuint * samplers))                                                         \
    GL_FN(void, DeleteSamplers, (GLsizei count, const GLuint* samplers))                                                 \
    GL_FN(void, BindSampler, (GLuint unit, GLuint sampler))                                                              \
    GL_FN(void, SamplerParameteri, (GLuint sampler, GLenum pname, GLint param))                                          \
    GL_FN(void, SamplerParameterf, (GLuint sampler, GLenum pname, GLfloat param))                                        \
    GL_FN(GLuint, CreateShader, (GLenum type))                                                                           \
    GL_FN(void, ShaderSource, (GLuint shader, GLsizei count, const GLchar* const* string, const GLint* length))          \
    GL_FN(void, CompileShader, (GLuint shader))                                                                          \
    GL_FN(void, GetShaderiv, (GLuint shader, GLenum pname, GLint * params))                                              \
    GL_FN(void, GetShaderInfoLog, (GLuint shader, GLsizei bufSize, GLsizei * length, GLchar * infoLog))                  \
    GL_FN(void, DeleteShader, (GLuint shader))                                                                           \
    GL_FN(GLuint, CreateProgram, ())                                                                                     \
    GL_FN(void, AttachShader, (GLuint program, GLuint shader))                                                           \
    GL_FN(void, BindAttribLocation, (GLuint program, GLuint index, const GLchar* name))                                  \
    GL_FN(void, LinkProgram, (GLuint program))                                                                           \
    GL_FN(void, GetProgramiv, (GLuint program, GLenum pname, GLint * params))                                            \
    GL_FN(void, GetProgramInfoLog, (GLuint program, GLsizei bufSize, GLsizei * length, GLchar * infoLog))                \
    GL_FN(void, DeleteProgram, (GLuint program))                                                                         \
    GL_FN(void, UseProgram, (GLuint program))                                                                            \
    GL_FN(GLuint, GetUniformBlockIndex, (GLuint program, const GLchar* uniformBlockName))                                \
    GL_FN(void, GetActiveUniformBlockiv, (GLuint program, GLuint uniformBlockIndex, GLenum pname, GLint * params))      \
    GL_FN(void, UniformBlockBinding, (GLuint program, GLuint uniformBlockIndex, GLuint uniformBlockBinding))             \
    GL_FN(GLint, GetUniformLocation, (GLuint program, const GLchar* name))                                               \
    GL_FN(void, Uniform1i, (GLint location, GLint v0))                                                                   \
    GL_FN(void, DrawArraysInstanced, (GLenum mode, GLint first, GLsizei count, GLsizei instancecount))                   \
    GL_FN(void, DrawElementsInstanced, (GLenum mode, GLsizei count, GLenum type, const void* indices, GLsizei instancecount)) \
    GL_FN(void, GenFramebuffers, (GLsizei n, GLuint * framebuffers))                                                     \
    GL_FN(void, DeleteFramebuffers, (GLsizei n, const GLuint* framebuffers))                                             \
    GL_FN(void, BindFramebuffer, (GLenum target, GLuint framebuffer))                                                    \
    GL_FN(void, FramebufferTexture2D, (GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level)) \
    GL_FN(void, FramebufferRenderbuffer, (GLenum target, GLenum attachment, GLenum renderbuffertarget, GLuint renderbuffer)) \
    GL_FN(GLenum, CheckFramebufferStatus, (GLenum target))                                                               \
    GL_FN(void, DrawBuffers, (GLsizei n, const GLenum* bufs))                                                            \
    GL_FN(void, ReadBuffer, (GLenum src))                                                                                \
    GL_FN(void, GenRenderbuffers, (GLsizei n, GLuint * renderbuffers))                                                   \
    GL_FN(void, DeleteRenderbuffers, (GLsizei n, const GLuint* renderbuffers))                                           \
    GL_FN(void, BindRenderbuffer, (GLenum target, GLuint renderbuffer))                                                  \
    GL_FN(void, RenderbufferStorage, (GLenum target, GLenum internalformat, GLsizei width, GLsizei height))              \
    GL_FN(void, BlitFramebuffer, (GLint srcX0, GLint srcY0, GLint srcX1, GLint srcY1, GLint dstX0, GLint dstY0, GLint dstX1, GLint dstY1, GLbitfield mask, GLenum filter)) \
    GL_FN(void, ReadPixels, (GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLenum type, void* pixels)) \
    GL_FN(void, Finish, ())

// The loaded functions. Every one of them is there once load() returns true.
struct Api {
#define KHY_GL_MEMBER(ret, name, params) std::add_pointer_t<ret params> name{};
    KHY_GL_FUNCTIONS(KHY_GL_MEMBER)
#undef KHY_GL_MEMBER

    // `getProc`: the context's loader (SDL_GL_GetProcAddress, eglGetProcAddress).
    // False, with the first missing name in `missing`, when one isn't there.
    bool load(void* (*getProc)(const char* name), const char** missing = nullptr);
};

} // namespace khy::rhi::gl
