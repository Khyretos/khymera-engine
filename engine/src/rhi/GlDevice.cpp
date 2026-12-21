#include "khy/rhi/GlDevice.h"
#include "khy/Parse.h"

#include "GlApi.h"
#include "GlShaderCross.h"
#include "khy/Pipeline.h"

#include <glm/gtc/packing.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdlib>
#include "khy/DevTools.h"
#include "khy/Log.h"
#include <cstring>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace khy::rhi {

using namespace gl;

namespace {

// GL takes a buffer offset in a pointer argument and reads the pointer's
// value as the offset: the bits are carried, never dereferenced.
const void* bufferOffset(uint64_t offset) { return std::bit_cast<const void*>(static_cast<uintptr_t>(offset)); }

struct GlBuffer final : Buffer {
    const Api* api = nullptr;
    GLuint name = 0;
    uint64_t bytes = 0;
    ~GlBuffer() override {
        if (name) api->DeleteBuffers(1, &name);
    }
    BufferRef ref() const override { return BufferRef{ name }; }
    uint64_t size() const override { return bytes; }
    void upload(const void* data, uint64_t count, uint64_t offset) override {
        api->BindBuffer(kCopyWriteBuffer, name);
        api->BufferSubData(kCopyWriteBuffer, static_cast<GLintptr>(offset), static_cast<GLsizeiptr>(count), data);
    }
};

struct GlBindGroupLayout final : BindGroupLayout {
    std::vector<BindingLayout> bindings;
};

struct GlTexture final : Texture {
    const Api* api = nullptr;
    GLuint name = 0, sampler = 0;
    uint32_t width = 0, height = 0;
    GLenum format = 0, type = 0; // level 0's, for updateTexture (0: compressed)
    ~GlTexture() override {
        if (sampler) api->DeleteSamplers(1, &sampler);
        if (name) api->DeleteTextures(1, &name);
    }
    TextureRef ref() const override { return TextureRef{ name, sampler, false }; }
};

struct GlShaderModule final : ShaderModule {
    std::vector<uint32_t> words;
};

// Where a pipeline's (set, binding) went: a texture unit or a buffer binding point.
struct Slot {
    CrossResource::Kind kind;
    uint32_t set, binding;
    GLuint unit;
};

struct GlPipeline final : GraphicsPipeline {
    const Api* api = nullptr;
    GLuint program = 0, vao = 0, push = 0;
    uint32_t pushSize = 0;
    std::vector<GLuint> pushPoints; // the uniform-buffer binding points of KhyPushV / KhyPushF
    std::vector<Slot> slots;
    GLint baseInstance = -1; // SPIRV_Cross_BaseInstance's location
    GLenum topology = kTriangles;
    // Fixed state.
    bool cull = false;
    GLenum cullFace = kBack, frontFace = kCcw;
    bool depthTest = true, depthWrite = true, blend = false, stencil = false, colorWrite = true, alphaWrite = true;
    GLenum srcColor = kOne, dstColor = kZero, srcAlpha = kOne, dstAlpha = kZero;
    GLenum stencilFunc = kAlways, stencilPass = kKeep;
    float biasConstant = 0.0f, biasSlope = 0.0f;
    std::vector<VertexBinding> bindings;
    std::vector<VertexAttribute> attributes;
    ~GlPipeline() override {
        if (push) api->DeleteBuffers(1, &push);
        if (vao) api->DeleteVertexArrays(1, &vao);
        if (program) api->DeleteProgram(program);
    }
};

GLenum compare(CompareOp op) {
    switch (op) {
    case CompareOp::Never: return kNever;
    case CompareOp::Less: return kLess;
    case CompareOp::Equal: return kEqual;
    case CompareOp::LessOrEqual: return kLequal;
    case CompareOp::Greater: return kGreater;
    case CompareOp::NotEqual: return kNotEqual;
    case CompareOp::GreaterOrEqual: return kGequal;
    case CompareOp::Always: return kAlways;
    }
    return kAlways;
}

GLenum stencilOp(StencilOp op) {
    switch (op) {
    case StencilOp::Keep: return kKeep;
    case StencilOp::Zero: return kZero;
    case StencilOp::Replace: return kReplace;
    case StencilOp::IncrementAndClamp: return kIncr;
    case StencilOp::DecrementAndClamp: return kDecr;
    }
    return kKeep;
}

GLenum blendFactor(BlendFactor f) {
    switch (f) {
    case BlendFactor::Zero: return kZero;
    case BlendFactor::One: return kOne;
    case BlendFactor::SrcAlpha: return kSrcAlpha;
    case BlendFactor::OneMinusSrcAlpha: return kOneMinusSrcAlpha;
    case BlendFactor::SrcColor: return kSrcColor;
    case BlendFactor::OneMinusSrcColor: return kOneMinusSrcColor;
    case BlendFactor::DstColor: return kDstColor;
    case BlendFactor::OneMinusDstColor: return kOneMinusDstColor;
    }
    return kOne;
}

GLenum topologyOf(Topology t) {
    switch (t) {
    case Topology::TriangleList: return kTriangles;
    case Topology::TriangleStrip: return kTriangleStrip;
    case Topology::LineList: return kLines;
    case Topology::PointList: return kPoints;
    }
    return kTriangles;
}

// Components, type and normalisation of a vertex format.
void formatOf(VertexFormat f, GLint& components, GLenum& type, GLboolean& normalized) {
    normalized = kFalse;
    type = kFloat;
    switch (f) {
    case VertexFormat::Float: components = 1; break;
    case VertexFormat::Float2: components = 2; break;
    case VertexFormat::Float3: components = 3; break;
    case VertexFormat::Float4: components = 4; break;
    case VertexFormat::UByte4Norm:
        components = 4;
        type = kUnsignedByte;
        normalized = kTrue;
        break;
    }
}

size_t levelBytes(TextureFormat f, uint32_t w, uint32_t h) {
    auto blocks = [](uint32_t v, uint32_t b) { return static_cast<size_t>((v + b - 1) / b); };
    switch (f) {
    case TextureFormat::RGBA8Srgb:
    case TextureFormat::RGBA8: return size_t(w) * h * 4;
    case TextureFormat::RGBA16F: return size_t(w) * h * 8;
    case TextureFormat::BC7Srgb:
    case TextureFormat::BC7:
    case TextureFormat::ASTC4x4Srgb:
    case TextureFormat::ASTC4x4: return blocks(w, 4) * blocks(h, 4) * 16;
    case TextureFormat::ASTC6x6Srgb:
    case TextureFormat::ASTC6x6: return blocks(w, 6) * blocks(h, 6) * 16;
    }
    return 0;
}

} // namespace

// ---------------------------------------------------------------- the command list

class GlCommandList final : public CommandList {
public:
    explicit GlCommandList(const Api& api) : gl(api) {}

    void bindPipeline(const Pipeline& pipeline) override {
        const GlPipeline& p = static_cast<const GlPipeline&>(pipeline.gpu());
        m_pipeline = &p;
        gl.UseProgram(p.program);
        gl.BindVertexArray(p.vao);
        if (p.cull) {
            gl.Enable(kCullFace);
            gl.CullFace(p.cullFace);
        } else {
            gl.Disable(kCullFace);
        }
        gl.FrontFace(p.frontFace);
        if (p.depthTest) gl.Enable(kDepthTest);
        else gl.Disable(kDepthTest);
        gl.DepthFunc(kLequal);
        gl.DepthMask(p.depthWrite ? kTrue : kFalse);
        if (p.blend) {
            gl.Enable(kBlend);
            gl.BlendFuncSeparate(p.srcColor, p.dstColor, p.srcAlpha, p.dstAlpha);
        } else {
            gl.Disable(kBlend);
        }
        const GLboolean c = p.colorWrite ? kTrue : kFalse;
        gl.ColorMask(c, c, c, p.colorWrite && p.alphaWrite ? kTrue : kFalse);
        if (p.stencil) {
            gl.Enable(kStencilTest);
            gl.StencilFunc(p.stencilFunc, 0, 0xFF);
            gl.StencilOp(kKeep, kKeep, p.stencilPass);
        } else {
            gl.Disable(kStencilTest);
        }
        if (p.biasConstant != 0.0f || p.biasSlope != 0.0f) {
            gl.Enable(kPolygonOffsetFill);
            gl.PolygonOffset(p.biasSlope, p.biasConstant);
        } else {
            gl.Disable(kPolygonOffsetFill);
        }
        gl.Enable(kScissorTest); // as Vulkan: the scissor always applies
        for (GLuint point : p.pushPoints) gl.BindBufferRange(gl::kUniformBuffer, point, p.push, 0, p.pushSize);
        m_attributesDirty = true;
    }

    void bindGroups(const Pipeline& pipeline, uint32_t firstSet, std::span<const BindGroup> groups) override;

    void pushConstants(const Pipeline& pipeline, uint32_t /*stages*/, uint32_t offset, uint32_t size, const void* data) override {
        const GlPipeline& p = static_cast<const GlPipeline&>(pipeline.gpu());
        if (!p.push || offset >= p.pushSize) return;
        gl.BindBuffer(gl::kUniformBuffer, p.push);
        gl.BufferSubData(gl::kUniformBuffer, offset, std::min<GLsizeiptr>(size, p.pushSize - offset), data);
    }

    void bindVertexBuffer(uint32_t slot, BufferRef buffer, uint64_t offset) override {
        if (slot >= m_vertexBuffers.size()) return;
        m_vertexBuffers[slot] = { static_cast<GLuint>(buffer.handle), offset };
        m_attributesDirty = true;
    }

    void bindIndexBuffer(BufferRef buffer, uint64_t offset, IndexType type) override {
        m_index = static_cast<GLuint>(buffer.handle);
        m_indexOffset = offset;
        m_indexType = type == IndexType::U16 ? kUnsignedShort : kUnsignedInt;
    }

    void draw(uint32_t vertices, uint32_t instances, uint32_t firstVertex, uint32_t firstInstance) override {
        if (!m_pipeline) return;
        prepareDraw(0, firstInstance);
        gl.DrawArraysInstanced(m_pipeline->topology, static_cast<GLint>(firstVertex), static_cast<GLsizei>(vertices), static_cast<GLsizei>(instances));
    }

    void drawIndexed(uint32_t indices, uint32_t instances, uint32_t firstIndex, int32_t vertexOffset, uint32_t firstInstance) override {
        if (!m_pipeline || !m_index) return;
        prepareDraw(vertexOffset, firstInstance);
        gl.BindBuffer(kElementArrayBuffer, m_index); // into the pipeline's VAO
        const uint64_t indexSize = m_indexType == kUnsignedShort ? 2 : 4;
        const void* at = bufferOffset(m_indexOffset + uint64_t(firstIndex) * indexSize);
        gl.DrawElementsInstanced(m_pipeline->topology, static_cast<GLsizei>(indices), m_indexType, at, static_cast<GLsizei>(instances));
    }

    void setViewport(float x, float y, float width, float height) override {
        // Row 0 on top in both (GlDevice.h): the same numbers.
        gl.Viewport(static_cast<GLint>(x), static_cast<GLint>(y), static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    }
    void setScissor(int32_t x, int32_t y, uint32_t width, uint32_t height) override {
        gl.Scissor(x, y, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    }

    // Set by the device.
    struct GroupEntry {
        bool used = false;
        std::vector<BindingLayout> layout;
        std::vector<BindingWrite> writes;
    };
    std::vector<GroupEntry>* groups = nullptr;
    std::unordered_map<GLuint, uint64_t>* bufferSizes = nullptr;
    // The texture each unit holds (GlDevice::Impl's), so beginTarget can take a
    // target's own texture off the units: WebGL refuses a draw while a texture
    // it renders into is on a unit the program samples (a "feedback loop"),
    // even when that sampler is never read, as a declared-but-unused one is.
    std::vector<GLuint>* unitTextures = nullptr;
    void forget() { m_pipeline = nullptr; }

private:
    // GL 3.3 / ES 3.0 have no base vertex or base instance for attributes: the
    // attribute pointers move instead, by vertexOffset vertices or firstInstance instances.
    void prepareDraw(int32_t vertexOffset, uint32_t firstInstance) {
        const GlPipeline& p = *m_pipeline;
        if (p.baseInstance >= 0) gl.Uniform1i(p.baseInstance, static_cast<GLint>(firstInstance));
        if (!m_attributesDirty && vertexOffset == m_lastVertexOffset && firstInstance == m_lastFirstInstance) return;
        for (const VertexAttribute& a : p.attributes) {
            const VertexBinding* b = nullptr;
            for (const VertexBinding& vb : p.bindings)
                if (vb.binding == a.binding) b = &vb;
            if (!b || a.binding >= m_vertexBuffers.size() || !m_vertexBuffers[a.binding].name) continue;
            GLint components = 4;
            GLenum type = kFloat;
            GLboolean normalized = kFalse;
            formatOf(a.format, components, type, normalized);
            const int64_t shift = b->perInstance ? int64_t(firstInstance) * b->stride : int64_t(vertexOffset) * b->stride;
            const uint64_t at = uint64_t(int64_t(m_vertexBuffers[a.binding].offset) + a.offset + shift);
            gl.BindBuffer(kArrayBuffer, m_vertexBuffers[a.binding].name);
            gl.VertexAttribPointer(a.location, components, type, normalized, static_cast<GLsizei>(b->stride),
                                   bufferOffset(at));
        }
        m_attributesDirty = false;
        m_lastVertexOffset = vertexOffset;
        m_lastFirstInstance = firstInstance;
    }

    const Api& gl;
    const GlPipeline* m_pipeline = nullptr;
    struct VertexBuffer {
        GLuint name = 0;
        uint64_t offset = 0;
    };
    std::array<VertexBuffer, 8> m_vertexBuffers{};
    bool m_attributesDirty = true;
    int32_t m_lastVertexOffset = 0;
    uint32_t m_lastFirstInstance = 0;
    GLuint m_index = 0;
    uint64_t m_indexOffset = 0;
    GLenum m_indexType = kUnsignedInt;
};

void GlCommandList::bindGroups(const Pipeline& pipeline, uint32_t firstSet, std::span<const BindGroup> list) {
    const GlPipeline& p = static_cast<const GlPipeline&>(pipeline.gpu());
    for (size_t i = 0; i < list.size(); ++i) {
        const uint64_t h = list[i].handle;
        if (h == 0 || h > groups->size()) continue;
        const GroupEntry& g = (*groups)[h - 1];
        const uint32_t set = firstSet + static_cast<uint32_t>(i);
        for (const BindingWrite& w : g.writes) {
            for (const Slot& s : p.slots) {
                if (s.set != set || s.binding != w.binding) continue;
                if (s.kind == CrossResource::Kind::Texture) {
                    gl.ActiveTexture(kTexture0 + s.unit);
                    gl.BindTexture(kTexture2d, static_cast<GLuint>(w.texture.view));
                    if (s.unit < unitTextures->size()) (*unitTextures)[s.unit] = static_cast<GLuint>(w.texture.view);
                    gl.BindSampler(s.unit, static_cast<GLuint>(w.texture.sampler));
                } else {
                    const GLuint name = static_cast<GLuint>(w.buffer.handle);
                    uint64_t range = w.range;
                    if (range == 0) {
                        auto it = bufferSizes->find(name);
                        range = it != bufferSizes->end() && it->second > w.offset ? it->second - w.offset : 0;
                    }
                    gl.BindBufferRange(gl::kUniformBuffer, s.unit, name, static_cast<GLintptr>(w.offset), static_cast<GLsizeiptr>(range));
                }
            }
        }
    }
}

// ---------------------------------------------------------------- the device

struct GlDevice::Impl {
    Api gl;
    Caps caps;
    std::unique_ptr<GlCommandList> list;
    std::vector<GlCommandList::GroupEntry> groups;
    std::vector<size_t> freeGroups;
    std::unordered_map<GLuint, uint64_t> bufferSizes;
    GLint maxTextureUnits = 16, maxUniformBindings = 24;
    std::vector<GLuint> unitTextures; // see GlCommandList::unitTextures

    // Binds a texture on unit 0 to fill or set it up.
    void bindForSetup(GLuint texture) {
        gl.ActiveTexture(kTexture0);
        gl.BindTexture(kTexture2d, texture);
        unitTextures[0] = texture;
    }

    bool hasExtension(const std::unordered_set<std::string>& all, const char* name) const { return all.count(name) > 0; }
};

GlDevice::GlDevice(void* (*getProc)(const char* name), bool es) : m(std::make_unique<Impl>()) {
    const char* missing = nullptr;
    if (!m->gl.load(getProc, &missing)) throw std::runtime_error(std::string("OpenGL: ") + (missing ? missing : "no loader") + " is missing");
    const Api& gl = m->gl;
    auto str = [&](GLenum e) {
        const GLubyte* s = gl.GetString(e);
        return s ? std::string(reinterpret_cast<const char*>(s)) : std::string();
    };
    m->caps.es = es;
    m->caps.vendor = str(kVendor);
    m->caps.renderer = str(kRenderer);
    m->caps.version = str(kVersion);
    // "OpenGL ES 3.0 Mesa ..." or "4.5 (Core Profile) Mesa ...".
    const std::string& v = m->caps.version;
    const size_t digit = v.find_first_of("0123456789");
    if (digit != std::string::npos) {
        m->caps.major = khy::toInt(v.c_str() + digit);
        const size_t dot = v.find('.', digit);
        if (dot != std::string::npos) m->caps.minor = khy::toInt(v.c_str() + dot + 1);
    }
    std::unordered_set<std::string> extensions;
    GLint count = 0;
    gl.GetIntegerv(kNumExtensions, &count);
    for (GLint i = 0; i < count; ++i)
        if (const GLubyte* e = gl.GetStringi(kExtensions, static_cast<GLuint>(i))) extensions.insert(reinterpret_cast<const char*>(e));
    m->caps.bc7 = extensions.count("GL_ARB_texture_compression_bptc") || extensions.count("GL_EXT_texture_compression_bptc") ||
                  (!es && (m->caps.major > 4 || (m->caps.major == 4 && m->caps.minor >= 2)));
    m->caps.astc = extensions.count("GL_KHR_texture_compression_astc_ldr") > 0;
    if (extensions.count("GL_EXT_texture_filter_anisotropic") || extensions.count("GL_ARB_texture_filter_anisotropic")) {
        gl.GetFloatv(kMaxTextureMaxAnisotropy, &m->caps.maxAnisotropy);
        m->caps.maxAnisotropy = std::max(1.0f, m->caps.maxAnisotropy);
        // KHY_GL_ANISOTROPY=<1..16>: at most that much anisotropic filtering (1 = none), for timing weak GPUs (task 205).
        if (const char* vHere = dev::env("KHY_GL_ANISOTROPY"); vHere && *vHere)
            m->caps.maxAnisotropy = std::clamp(float(std::atof(vHere)), 1.0f, m->caps.maxAnisotropy);
    }
    m->caps.storageBuffers = es ? (m->caps.major > 3 || (m->caps.major == 3 && m->caps.minor >= 1))
                                : (m->caps.major > 4 || (m->caps.major == 4 && m->caps.minor >= 3));
    gl.GetIntegerv(kMaxTextureImageUnits, &m->maxTextureUnits);
    gl.GetIntegerv(kMaxUniformBufferBindings, &m->maxUniformBindings);
    if (!es) gl.Enable(kFramebufferSrgb); // sRGB targets encode on write, as Vulkan's and GLES's do
    gl.PixelStorei(kUnpackAlignment, 1);
    gl.PixelStorei(kPackAlignment, 1);
    m->list = std::make_unique<GlCommandList>(gl);
    m->list->groups = &m->groups;
    m->list->bufferSizes = &m->bufferSizes;
    m->unitTextures.assign(static_cast<size_t>(std::max(1, m->maxTextureUnits)), 0);
    m->list->unitTextures = &m->unitTextures;
}

GlDevice::~GlDevice() = default;

const GlDevice::Caps& GlDevice::caps() const { return m->caps; }
CommandList& GlDevice::commandList() { return *m->list; }

std::unique_ptr<Buffer> GlDevice::createBuffer(const BufferDesc& desc, const void* initial) {
    auto b = std::make_unique<GlBuffer>();
    b->api = &m->gl;
    b->bytes = desc.size;
    m->gl.GenBuffers(1, &b->name);
    // WebGL fixes a buffer's kind at its first bind: one first bound anywhere
    // else can never be an index buffer. So an index buffer is made on the
    // index target, with no vertex array bound (that bind would change the
    // array's own index buffer); later uploads may use the copy target.
    GLenum target = kCopyWriteBuffer;
    if (desc.usage & kIndexBuffer) {
        m->gl.BindVertexArray(0);
        m->list->forget(); // the next pipeline bind puts its vertex array back
        target = kElementArrayBuffer;
    }
    m->gl.BindBuffer(target, b->name);
    m->gl.BufferData(target, static_cast<GLsizeiptr>(desc.size), initial, desc.memory == Memory::Upload ? kDynamicDraw : kStaticDraw);
    m->bufferSizes[b->name] = desc.size;
    return b;
}

std::unique_ptr<BindGroupLayout> GlDevice::createBindGroupLayout(std::span<const BindingLayout> bindings) {
    auto l = std::make_unique<GlBindGroupLayout>();
    l->bindings.assign(bindings.begin(), bindings.end());
    return l;
}

BindGroup GlDevice::createBindGroup(const BindGroupLayout& layout) {
    size_t index;
    if (!m->freeGroups.empty()) {
        index = m->freeGroups.back();
        m->freeGroups.pop_back();
    } else {
        index = m->groups.size();
        m->groups.emplace_back();
    }
    GlCommandList::GroupEntry& g = m->groups[index];
    g.used = true;
    g.layout = static_cast<const GlBindGroupLayout&>(layout).bindings;
    g.writes.clear();
    return BindGroup{ index + 1 };
}

void GlDevice::writeBindGroup(BindGroup group, const BindGroupLayout& /*layout*/, std::span<const BindingWrite> writes) {
    if (group.handle == 0 || group.handle > m->groups.size()) return;
    GlCommandList::GroupEntry& g = m->groups[group.handle - 1];
    for (const BindingWrite& w : writes) {
        auto it = std::find_if(g.writes.begin(), g.writes.end(), [&](const BindingWrite& o) { return o.binding == w.binding; });
        if (it != g.writes.end()) *it = w;
        else g.writes.push_back(w);
    }
}

void GlDevice::releaseBindGroup(BindGroup group) {
    if (group.handle == 0 || group.handle > m->groups.size()) return;
    GlCommandList::GroupEntry& g = m->groups[group.handle - 1];
    if (!g.used) return;
    g = {};
    m->freeGroups.push_back(group.handle - 1);
}

std::unique_ptr<Texture> GlDevice::createTexture(const TextureDesc& desc, const void* pixels) {
    const Api& gl = m->gl;
    GLenum internal = kSrgb8Alpha8, format = kRgba, type = kUnsignedByte;
    bool compressed = false;
    switch (desc.format) {
    case TextureFormat::RGBA8Srgb: break;
    case TextureFormat::RGBA8: internal = kRgba8; break;
    case TextureFormat::RGBA16F:
        internal = kRgba16f;
        type = kHalfFloat;
        break;
    case TextureFormat::BC7Srgb:
    case TextureFormat::BC7:
        if (!m->caps.bc7) throw std::runtime_error("this GL can't sample BC7");
        internal = desc.format == TextureFormat::BC7Srgb ? kBptcSrgb : kBptcUnorm;
        compressed = true;
        break;
    case TextureFormat::ASTC4x4Srgb:
    case TextureFormat::ASTC4x4:
    case TextureFormat::ASTC6x6Srgb:
    case TextureFormat::ASTC6x6:
        if (!m->caps.astc) throw std::runtime_error("this GL can't sample ASTC");
        internal = desc.format == TextureFormat::ASTC4x4Srgb ? kAstc4x4Srgb
                 : desc.format == TextureFormat::ASTC4x4     ? kAstc4x4
                 : desc.format == TextureFormat::ASTC6x6Srgb ? kAstc6x6Srgb
                                                             : kAstc6x6;
        compressed = true;
        break;
    }
    auto t = std::make_unique<GlTexture>();
    t->api = &gl;
    t->width = desc.width;
    t->height = desc.height;
    if (!compressed) {
        t->format = format;
        t->type = type;
    }
    gl.GenTextures(1, &t->name);
    m->bindForSetup(t->name);
    const uint8_t* at = static_cast<const uint8_t*>(pixels);
    const uint32_t levels = std::max(1u, desc.levels);
    for (uint32_t l = 0; l < levels; ++l) {
        const uint32_t w = std::max(1u, desc.width >> l), h = std::max(1u, desc.height >> l);
        const size_t bytes = levelBytes(desc.format, w, h);
        if (compressed) gl.CompressedTexImage2D(kTexture2d, static_cast<GLint>(l), internal, static_cast<GLsizei>(w), static_cast<GLsizei>(h), 0, static_cast<GLsizei>(bytes), at);
        else gl.TexImage2D(kTexture2d, static_cast<GLint>(l), static_cast<GLint>(internal), static_cast<GLsizei>(w), static_cast<GLsizei>(h), 0, format, type, at);
        if (at) at += bytes;
    }
    gl.TexParameteri(kTexture2d, kTextureMaxLevel, static_cast<GLint>(levels - 1));
    gl.GenSamplers(1, &t->sampler);
    gl.SamplerParameteri(t->sampler, kTextureWrapS, static_cast<GLint>(desc.wrap == Wrap::Clamp ? kClampToEdge : kRepeat));
    gl.SamplerParameteri(t->sampler, kTextureWrapT, static_cast<GLint>(desc.wrap == Wrap::Repeat ? kRepeat : kClampToEdge));
    gl.SamplerParameteri(t->sampler, kTextureMagFilter, static_cast<GLint>(desc.nearest ? kNearest : kLinear));
    gl.SamplerParameteri(t->sampler, kTextureMinFilter, static_cast<GLint>(desc.nearest ? kNearest : desc.blendLevels ? kLinearMipmapLinear : kLinearMipmapNearest));
    if (desc.anisotropic && !desc.nearest && m->caps.maxAnisotropy > 1.0f) // 8x, as the Vulkan device
        gl.SamplerParameterf(t->sampler, kTextureMaxAnisotropy, std::min(8.0f, m->caps.maxAnisotropy));
    return t;
}

void GlDevice::updateTexture(const Texture& texture, const void* pixels) {
    const auto& t = static_cast<const GlTexture&>(texture);
    if (!t.format) throw std::runtime_error("GlDevice::updateTexture: a compressed texture");
    const Api& gl = m->gl;
    gl.ActiveTexture(kTexture0);
    gl.BindTexture(kTexture2d, t.name);
    gl.PixelStorei(kUnpackAlignment, 1);
    gl.TexSubImage2D(kTexture2d, 0, 0, 0, static_cast<GLsizei>(t.width), static_cast<GLsizei>(t.height), t.format, t.type, pixels);
    m->list->forget();
}

std::unique_ptr<ShaderModule> GlDevice::createShaderModule(std::span<const uint32_t> spirv) {
    auto s = std::make_unique<GlShaderModule>();
    s->words.assign(spirv.begin(), spirv.end());
    return s;
}

namespace {

GLuint compileShader(const Api& gl, GLenum stage, const std::string& source) {
    const GLuint s = gl.CreateShader(stage);
    const char* text = source.c_str();
    gl.ShaderSource(s, 1, &text, nullptr);
    gl.CompileShader(s);
    GLint ok = 0;
    gl.GetShaderiv(s, kCompileStatus, &ok);
    if (!ok) {
        GLint length = 0;
        gl.GetShaderiv(s, kInfoLogLength, &length);
        std::string log(static_cast<size_t>(std::max(length, 1)), '\0');
        gl.GetShaderInfoLog(s, length, nullptr, log.data());
        gl.DeleteShader(s);
        throw std::runtime_error(std::string(stage == kVertexShader ? "vertex" : "fragment") + " shader: " + log);
    }
    return s;
}

} // namespace

std::unique_ptr<GraphicsPipeline> GlDevice::createGraphicsPipeline(const GraphicsPipelineDesc& desc) {
    const Api& gl = m->gl;
    if (!desc.vertex || !desc.fragment) return nullptr;
    CrossOptions options;
    options.es = m->caps.es;
    // The GL tier draws without storage buffers (docs/plans/rhi.md: its own shader variants), so
    // the same shaders work on GL 3.3, ES 3.0 and WebGL2; caps().storageBuffers is for later.
    options.storageBuffers = false;
    const CrossProgram cross = crossCompile(static_cast<const GlShaderModule*>(desc.vertex)->words,
                                            static_cast<const GlShaderModule*>(desc.fragment)->words, desc.fragmentConstants, options);

    auto p = std::make_unique<GlPipeline>();
    p->api = &gl;
    const GLuint vs = compileShader(gl, kVertexShader, cross.vertex);
    GLuint fs = 0;
    try {
        fs = compileShader(gl, kFragmentShader, cross.fragment);
    } catch (...) {
        gl.DeleteShader(vs);
        throw;
    }
    p->program = gl.CreateProgram();
    gl.AttachShader(p->program, vs);
    gl.AttachShader(p->program, fs);
    gl.LinkProgram(p->program);
    gl.DeleteShader(vs);
    gl.DeleteShader(fs);
    GLint ok = 0;
    gl.GetProgramiv(p->program, kLinkStatus, &ok);
    if (!ok) {
        GLint length = 0;
        gl.GetProgramiv(p->program, kInfoLogLength, &length);
        std::string log(static_cast<size_t>(std::max(length, 1)), '\0');
        gl.GetProgramInfoLog(p->program, length, nullptr, log.data());
        throw std::runtime_error("GL program link: " + log);
    }

    // Units and binding points, in order: push constants, then the rest by kind.
    gl.UseProgram(p->program);
    GLuint nextUniform = 0, nextTexture = 0;
    GLint pushBlockBytes = 0; // what the shaders' push block needs (G802)
    for (const CrossResource& r : cross.resources) {
        if (r.kind == CrossResource::Kind::PushConstants) {
            const GLuint index = gl.GetUniformBlockIndex(p->program, r.name.c_str());
            if (index == kInvalidIndex) continue; // optimised away
            gl.UniformBlockBinding(p->program, index, nextUniform);
            p->pushPoints.push_back(nextUniform++);
            GLint bytes = 0;
            gl.GetActiveUniformBlockiv(p->program, index, kUniformBlockDataSize, &bytes);
            pushBlockBytes = std::max(pushBlockBytes, bytes);
        }
    }
    for (const CrossResource& r : cross.resources) {
        switch (r.kind) {
        case CrossResource::Kind::PushConstants: break;
        case CrossResource::Kind::UniformBuffer: {
            const GLuint index = gl.GetUniformBlockIndex(p->program, r.name.c_str());
            if (index == kInvalidIndex) break;
            // The other stage's block of the same binding shares its binding point.
            auto same = std::find_if(p->slots.begin(), p->slots.end(),
                                     [&](const Slot& o) { return o.kind == r.kind && o.set == r.set && o.binding == r.binding; });
            if (same != p->slots.end()) {
                gl.UniformBlockBinding(p->program, index, same->unit);
                break;
            }
            gl.UniformBlockBinding(p->program, index, nextUniform);
            p->slots.push_back({ r.kind, r.set, r.binding, nextUniform++ });
            break;
        }
        case CrossResource::Kind::StorageBuffer: throw std::runtime_error("storage buffers aren't on the GL tier");
        case CrossResource::Kind::Texture: {
            const GLint location = gl.GetUniformLocation(p->program, r.name.c_str());
            if (location < 0) break;
            gl.Uniform1i(location, static_cast<GLint>(nextTexture));
            p->slots.push_back({ r.kind, r.set, r.binding, nextTexture++ });
            break;
        }
        }
    }
    if (static_cast<GLint>(nextTexture) > m->maxTextureUnits || static_cast<GLint>(nextUniform) > m->maxUniformBindings)
        throw std::runtime_error("the pipeline needs more texture units or uniform buffers than this GL has");
    if (cross.baseInstance) p->baseInstance = gl.GetUniformLocation(p->program, "SPIRV_Cross_BaseInstance");
    if (desc.pushConstantRange.size > 0 && !p->pushPoints.empty()) {
        // Uniform blocks are std140: at least 16-byte multiples.
        p->pushSize = (desc.pushConstantRange.offset + desc.pushConstantRange.size + 15u) & ~15u;
        if (pushBlockBytes > 0 && static_cast<uint32_t>(pushBlockBytes) > p->pushSize) {
            // G802: the sky pipeline's push range was 64 bytes and its block 80: the shader read its last vec4 past the bound range
            // (undefined; clouds on in some runs and off in others). The range was wrong, the shader's block is the truth: cover it
            // (zeros where nothing is pushed) and say so, so the pipeline's creator fixes its range.
            log::get("GlDevice")->error("GL pipeline: the shaders' push block is {} bytes but its push range {}: widened (fix the pipeline's pushConstantRange)",
                                        pushBlockBytes, p->pushSize);
            p->pushSize = (static_cast<uint32_t>(pushBlockBytes) + 15u) & ~15u;
        }
        gl.GenBuffers(1, &p->push);
        gl.BindBuffer(gl::kUniformBuffer, p->push);
        std::vector<uint8_t> zero(p->pushSize, 0);
        gl.BufferData(gl::kUniformBuffer, p->pushSize, zero.data(), kDynamicDraw);
    }

    // Vertex input: a VAO with the attributes on; the pointers are set at each draw.
    gl.GenVertexArrays(1, &p->vao);
    gl.BindVertexArray(p->vao);
    if (desc.useVertexInput) {
        p->bindings.assign(desc.vertexBindings.begin(), desc.vertexBindings.end());
        p->attributes.assign(desc.vertexAttributes.begin(), desc.vertexAttributes.end());
        for (const VertexAttribute& a : p->attributes) {
            gl.EnableVertexAttribArray(a.location);
            bool perInstance = false;
            for (const VertexBinding& b : p->bindings)
                if (b.binding == a.binding) perInstance = b.perInstance;
            gl.VertexAttribDivisor(a.location, perInstance ? 1 : 0);
        }
    }
    gl.BindVertexArray(0);

    p->topology = topologyOf(desc.topology);
    p->cull = desc.cullMode != CullMode::None;
    p->cullFace = desc.cullMode == CullMode::Front ? kFront : kBack;
    // Row 0 on top (GlDevice.h) mirrors GL's window space: Vulkan's clockwise is GL's counter-clockwise.
    p->frontFace = desc.frontFace == FrontFace::Clockwise ? kCcw : kCw;
    p->depthTest = desc.depthTestEnable;
    p->depthWrite = desc.depthWriteEnable;
    p->blend = desc.blendEnable;
    if (desc.blendEnable) { // as the Vulkan device (VulkanPipelineState.cpp colorBlendAttachment)
        p->srcColor = desc.premultipliedAlpha ? kOne : kSrcAlpha;
        p->dstColor = kOneMinusSrcAlpha;
        p->srcAlpha = kOne;
        p->dstAlpha = desc.premultipliedAlpha ? kOneMinusSrcAlpha : kZero;
        if (desc.customColorBlend) {
            p->srcColor = blendFactor(desc.srcColorBlendFactor);
            p->dstColor = blendFactor(desc.dstColorBlendFactor);
        }
    }
    p->colorWrite = desc.colorWriteEnable && desc.colorAttachmentCount > 0;
    p->alphaWrite = desc.alphaWriteEnable;
    p->stencil = desc.stencilTestEnable;
    p->stencilFunc = compare(desc.stencilCompareOp);
    p->stencilPass = stencilOp(desc.stencilPassOp);
    p->biasConstant = desc.depthBiasConstant;
    p->biasSlope = desc.depthBiasSlope;
    return p;
}

// ---------------------------------------------------------------- targets

GlDevice::Target GlDevice::createTarget(uint32_t width, uint32_t height, TextureFormat format, bool depth) {
    const Api& gl = m->gl;
    Target t;
    t.width = width;
    t.height = height;
    t.format = format;
    GLenum internal = kSrgb8Alpha8, type = kUnsignedByte;
    if (format == TextureFormat::RGBA8) internal = kRgba8;
    else if (format == TextureFormat::RGBA16F) {
        internal = kRgba16f;
        type = kHalfFloat;
    } else if (format != TextureFormat::RGBA8Srgb) {
        throw std::runtime_error("GL targets are RGBA8, RGBA8 sRGB or RGBA16F");
    }
    gl.GenTextures(1, &t.color);
    m->bindForSetup(t.color);
    gl.TexImage2D(kTexture2d, 0, static_cast<GLint>(internal), static_cast<GLsizei>(width), static_cast<GLsizei>(height), 0, kRgba, type, nullptr);
    gl.TexParameteri(kTexture2d, kTextureMinFilter, kLinear);
    gl.TexParameteri(kTexture2d, kTextureMagFilter, kLinear);
    gl.TexParameteri(kTexture2d, kTextureMaxLevel, 0);
    gl.GenFramebuffers(1, &t.framebuffer);
    gl.BindFramebuffer(kFramebuffer, t.framebuffer);
    gl.FramebufferTexture2D(kFramebuffer, kColorAttachment0, kTexture2d, t.color, 0);
    gl.GenSamplers(1, &t.sampler);
    gl.SamplerParameteri(t.sampler, kTextureMinFilter, kLinear);
    gl.SamplerParameteri(t.sampler, kTextureMagFilter, kLinear);
    gl.SamplerParameteri(t.sampler, kTextureWrapS, kClampToEdge);
    gl.SamplerParameteri(t.sampler, kTextureWrapT, kClampToEdge);
    if (depth) {
        gl.GenRenderbuffers(1, &t.depth);
        gl.BindRenderbuffer(kRenderbuffer, t.depth);
        gl.RenderbufferStorage(kRenderbuffer, kDepth24Stencil8, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
        gl.FramebufferRenderbuffer(kFramebuffer, kDepthStencilAttachment, kRenderbuffer, t.depth);
    }
    if (gl.CheckFramebufferStatus(kFramebuffer) != kFramebufferComplete) {
        destroyTarget(t);
        throw std::runtime_error("GL framebuffer incomplete");
    }
    return t;
}

GlDevice::Target GlDevice::createShadowTarget(uint32_t width, uint32_t height) {
    const Api& gl = m->gl;
    Target t;
    t.width = width;
    t.height = height;
    t.depthTexture = true;
    gl.GenTextures(1, &t.depth);
    m->bindForSetup(t.depth);
    gl.TexImage2D(kTexture2d, 0, static_cast<GLint>(kDepthComponent24), static_cast<GLsizei>(width), static_cast<GLsizei>(height), 0, kDepthComponent,
                  kUnsignedInt, nullptr);
    gl.TexParameteri(kTexture2d, kTextureMaxLevel, 0);
    gl.GenFramebuffers(1, &t.framebuffer);
    gl.BindFramebuffer(kFramebuffer, t.framebuffer);
    gl.FramebufferTexture2D(kFramebuffer, kDepthAttachment, kTexture2d, t.depth, 0);
    const GLenum none = kNone;
    gl.DrawBuffers(1, &none);
    gl.ReadBuffer(kNone);
    gl.GenSamplers(1, &t.sampler);
    gl.SamplerParameteri(t.sampler, kTextureMinFilter, kLinear);
    gl.SamplerParameteri(t.sampler, kTextureMagFilter, kLinear);
    gl.SamplerParameteri(t.sampler, kTextureWrapS, kClampToEdge);
    gl.SamplerParameteri(t.sampler, kTextureWrapT, kClampToEdge);
    gl.SamplerParameteri(t.sampler, kTextureCompareMode, kCompareRefToTexture);
    gl.SamplerParameteri(t.sampler, kTextureCompareFunc, kLequal);
    if (gl.CheckFramebufferStatus(kFramebuffer) != kFramebufferComplete) {
        destroyTarget(t);
        throw std::runtime_error("GL shadow framebuffer incomplete");
    }
    return t;
}

TextureRef GlDevice::sampled(const Target& t) const { return TextureRef{ t.depthTexture ? t.depth : t.color, t.sampler, false }; }

void GlDevice::destroyTarget(Target& t) {
    const Api& gl = m->gl;
    if (t.sampler) gl.DeleteSamplers(1, &t.sampler);
    if (t.depthTexture && t.depth) {
        gl.DeleteTextures(1, &t.depth);
        t.depth = 0;
    }
    if (t.framebuffer) gl.DeleteFramebuffers(1, &t.framebuffer);
    if (t.depth) gl.DeleteRenderbuffers(1, &t.depth);
    if (t.color) gl.DeleteTextures(1, &t.color);
    t = {};
}

void GlDevice::beginTarget(const Target& t, const float clear[4], bool clearIt) {
    const Api& gl = m->gl;
    // The target's own texture off every unit (GlCommandList::unitTextures);
    // the groups bound after this put back what the draws sample.
    const GLuint own = t.depthTexture ? t.depth : t.color;
    for (size_t u = 0; u < m->unitTextures.size(); ++u) {
        if (m->unitTextures[u] != own) continue;
        gl.ActiveTexture(kTexture0 + static_cast<GLenum>(u));
        gl.BindTexture(kTexture2d, 0);
        m->unitTextures[u] = 0;
    }
    gl.BindFramebuffer(kFramebuffer, t.framebuffer);
    gl.Viewport(0, 0, static_cast<GLsizei>(t.width), static_cast<GLsizei>(t.height));
    gl.Disable(kScissorTest);
    if (clearIt) {
        gl.ColorMask(kTrue, kTrue, kTrue, kTrue);
        gl.DepthMask(kTrue);
        gl.StencilMask(0xFF);
        gl.ClearColor(clear[0], clear[1], clear[2], clear[3]);
        gl.ClearStencil(0);
        if (t.depthTexture) gl.Clear(kDepthBufferBit);
        else gl.Clear(kColorBufferBit | (t.depth ? (kDepthBufferBit | kStencilBufferBit) : 0u));
    }
    gl.Enable(kScissorTest);
    gl.Scissor(0, 0, static_cast<GLsizei>(t.width), static_cast<GLsizei>(t.height));
    m->list->forget();
}

void GlDevice::clearDepthRect(int32_t x, int32_t y, uint32_t width, uint32_t height) {
    const Api& gl = m->gl;
    gl.Enable(kScissorTest);
    gl.Scissor(x, y, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    gl.DepthMask(kTrue);
    gl.Clear(kDepthBufferBit);
    m->list->forget(); // the scissor and depth mask: set again by the next draw's state
}

std::vector<uint8_t> GlDevice::readPixels(const Target& t) {
    const Api& gl = m->gl;
    gl.BindFramebuffer(kReadFramebuffer, t.framebuffer);
    std::vector<uint8_t> out(size_t(t.width) * t.height * 4);
    if (t.format == TextureFormat::RGBA16F) {
        std::vector<uint16_t> half(size_t(t.width) * t.height * 4);
        gl.ReadPixels(0, 0, static_cast<GLsizei>(t.width), static_cast<GLsizei>(t.height), kRgba, kHalfFloat, half.data());
        for (size_t i = 0; i < half.size(); ++i)
            out[i] = static_cast<uint8_t>(std::lround(std::clamp(glm::unpackHalf1x16(half[i]), 0.0f, 1.0f) * 255.0f));
    } else {
        gl.ReadPixels(0, 0, static_cast<GLsizei>(t.width), static_cast<GLsizei>(t.height), kRgba, kUnsignedByte, out.data());
    }
    return out; // row 0 is the top already (GlDevice.h)
}

void GlDevice::presentToWindow(const Target& t, uint32_t width, uint32_t height) {
    const Api& gl = m->gl;
    gl.BindFramebuffer(kReadFramebuffer, t.framebuffer);
    gl.BindFramebuffer(kDrawFramebuffer, 0);
    gl.Disable(kScissorTest);
    // The target already holds encoded colour: a copy, not a second encode
    // (an sRGB-capable window would otherwise get it brightened twice).
    if (!m->caps.es) gl.Disable(kFramebufferSrgb);
    // Turned upright: the target's row 0 (the top) goes to the window's top.
    gl.BlitFramebuffer(0, 0, static_cast<GLint>(t.width), static_cast<GLint>(t.height), 0, static_cast<GLint>(height), static_cast<GLint>(width), 0,
                       kColorBufferBit, kLinear);
    if (!m->caps.es) gl.Enable(kFramebufferSrgb);
    gl.BindFramebuffer(kFramebuffer, 0);
    m->list->forget();
}

std::vector<uint8_t> GlDevice::readWindow(uint32_t width, uint32_t height) {
    const Api& gl = m->gl;
    gl.BindFramebuffer(kReadFramebuffer, 0);
    gl.ReadBuffer(kBack);
    std::vector<uint8_t> rows(size_t(width) * height * 4), out(rows.size());
    gl.PixelStorei(kPackAlignment, 1);
    gl.ReadPixels(0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height), kRgba, kUnsignedByte, rows.data());
    const size_t stride = size_t(width) * 4;
    for (uint32_t y = 0; y < height; ++y) std::memcpy(out.data() + size_t(y) * stride, rows.data() + size_t(height - 1 - y) * stride, stride); // GL's bottom row first
    for (size_t i = 3; i < out.size(); i += 4) out[i] = 255;
    return out;
}

void GlDevice::beginWindowOverlay(uint32_t width, uint32_t height) {
    const Api& gl = m->gl;
    gl.BindFramebuffer(kFramebuffer, 0);
    gl.Viewport(0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    if (!m->caps.es) gl.Disable(kFramebufferSrgb);
    gl.Disable(kDepthTest);
    gl.Disable(kCullFace);
    gl.Disable(kStencilTest);
    gl.Disable(kScissorTest);
    gl.Disable(kPolygonOffsetFill);
    gl.ColorMask(kTrue, kTrue, kTrue, kTrue);
    m->list->forget();
}

void GlDevice::restoreState() {
    const Api& gl = m->gl;
    if (!m->caps.es) gl.Enable(kFramebufferSrgb);
    gl.PixelStorei(kUnpackAlignment, 1);
    gl.PixelStorei(kPackAlignment, 1);
    gl.BindVertexArray(0);
    gl.UseProgram(0);
    m->list->forget();
}

} // namespace khy::rhi
