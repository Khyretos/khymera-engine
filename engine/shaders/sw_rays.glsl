// Software ray tracing (ENG-F86): sun shadow rays through a kke::RayScene
// built without ray query (kke/SoftwareBvh.h), for GPUs that have none.
// #define SW_SET and the bindings SW_NODES, SW_TRIS, SW_DYN_NODES,
// SW_DYN_PRIMS, SW_INSTANCES and SW_GRID first; the buffers are what
// RayScene::softwareBuffers gives. swOccluded(p, towardsSun, tMax) is the
// question: is anything between p and the sun?
//
// Three parts, each with a CPU twin in engine/src/SoftwareBvh.cpp that the
// unit tests check against every triangle:
// - the sun grid picks the instances above p (sunGridCandidates);
// - meshes that don't move are tinybvh's compressed 8-wide BVH, traversed
//   by our port of its isoccluded_cwbvh kernel (compressedBvhOccluded);
// - skinned meshes are a binary BVH refitted each frame (sw_refit.comp),
//   their triangles read from the skinned vertices (refitBvhOccluded).
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require

layout(std430, set = SW_SET, binding = SW_NODES) readonly buffer SwNodes { vec4 swNodes[]; };          // CWBVH, 5 per node
layout(std430, set = SW_SET, binding = SW_TRIS) readonly buffer SwTris { vec4 swTris[]; };             // 4 per triangle
layout(std430, set = SW_SET, binding = SW_DYN_NODES) readonly buffer SwDynNodes { vec4 swDynNodes[]; }; // 2 per node
layout(std430, set = SW_SET, binding = SW_DYN_PRIMS) readonly buffer SwDynPrims { uint swDynPrims[]; };
// RayScene's software instance (96 bytes): world to object (3 rows), what it is, where its triangles are.
struct SwInstance {
    vec4 toObject[3];
    uvec4 info;  // x: 0 = CWBVH, 1 = refitted; y: first node; z: first triangle (CWBVH, in vec4s) or prim; w: vertex stride (bytes)
    uvec4 addr;  // refitted: the vertices' and the indices' addresses
    vec4 range;  // x: its highest point along the sun direction
};
layout(std430, set = SW_SET, binding = SW_INSTANCES) readonly buffer SwInstances { SwInstance swInstances[]; };
layout(std430, set = SW_SET, binding = SW_GRID) readonly buffer SwGrid {
    vec4 gridU;     // xyz: the grid's first axis, w: where it starts (m)
    vec4 gridV;     // the second
    vec4 gridS;     // xyz: towards the sun, w: cell size (m)
    uvec4 gridInfo; // x: cells per side, y: first and z: count of the instances every ray checks
    uint gridData[]; // 2 per cell (first entry, count), then the entries
};
layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer SwFloats { float f[]; };
layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer SwUints { uint u[]; };

uvec2 swAddressAt(uvec2 base, uint offset) {
    uint carry;
    uint lo = uaddCarry(base.x, offset, carry);
    return uvec2(lo, base.y + carry);
}
vec3 swVertex(uvec2 vertices, uint stride, uint index) {
    SwFloats f = SwFloats(swAddressAt(vertices, index * stride));
    return vec3(f.f[0], f.f[1], f.f[2]);
}
float swSafeRcp(float x) { return abs(x) > 1e-30 ? 1.0 / x : (x < 0.0 ? -1e30 : 1e30); }

// The four 8-bit values of w as 1 + q / 256.
vec4 swUnpackQ8x4(uint w) {
    const uint m = 0x007F8000u, b = 0x3F800000u;
    return uintBitsToFloat((uvec4(w << 15, w << 7, w >> 1, w >> 9) & m) | b);
}

#define SW_CWBVH_STACK 32
// tinybvh's isoccluded_cwbvh (kernels/traverse_cwbvh.cl, MIT, Jacco Bikker;
// after AlanWBFT's CUDA code), ported to GLSL. `nodeBase` and `triBase`
// place this mesh's nodes and triangles in the shared buffers.
bool cwbvhOccluded(uint nodeBase, uint triBase, vec3 O, vec3 D, float tMax) {
    uvec2 stack[SW_CWBVH_STACK];
    uint stackPtr = 0u;
    vec3 rD = vec3(swSafeRcp(D.x), swSafeRcp(D.y), swSafeRcp(D.z));
    uint octinv4 = (7u - ((D.x < 0.0 ? 4u : 0u) | (D.y < 0.0 ? 2u : 0u) | (D.z < 0.0 ? 1u : 0u))) * 0x1010101u;
    vec3 rDs = rD * 256.0;
    uvec2 ngroup = uvec2(0u, 0x80000000u), tgroup = uvec2(0u);
    for (;;) {
        if (ngroup.y > 0x00FFFFFFu) {
            uint imask = ngroup.y;
            uint childBit = uint(findMSB(ngroup.y));
            uint childBase = ngroup.x;
            ngroup.y &= ~(1u << childBit);
            if (ngroup.y > 0x00FFFFFFu) {
                if (stackPtr == SW_CWBVH_STACK) return true; // deeper than any tree we build
                stack[stackPtr++] = ngroup;
            }
            uint slot = (childBit - 24u) ^ (octinv4 & 255u);
            uint relative = uint(bitCount(imask & ~(0xFFFFFFFFu << slot)));
            uint at = nodeBase + (childBase + relative) * 5u;
            vec4 n0 = swNodes[at], n1 = swNodes[at + 1u], n2 = swNodes[at + 2u], n3 = swNodes[at + 3u], n4 = swNodes[at + 4u];
            uint e4 = floatBitsToUint(n0.w);
            ngroup.x = floatBitsToUint(n1.x);
            tgroup = uvec2(floatBitsToUint(n1.y), 0u);
            uint hitmask = 0u;
            float idirx = uintBitsToFloat((e4 & 255u) << 23) * rDs.x;
            float idiry = uintBitsToFloat(((e4 >> 8) & 255u) << 23) * rDs.y;
            float idirz = uintBitsToFloat(((e4 >> 16) & 255u) << 23) * rDs.z;
            float origx = (n0.x - O.x) * rD.x - idirx;
            float origy = (n0.y - O.y) * rD.y - idiry;
            float origz = (n0.z - O.z) * rD.z - idirz;
            for (uint half_ = 0u; half_ < 2u; ++half_) {
                uint meta4 = floatBitsToUint(half_ == 0u ? n1.z : n1.w);
                uint isInner4 = (meta4 & (meta4 << 1)) & 0x10101010u;
                uint innerMask4 = (isInner4 << 4) - (isInner4 >> 4);
                uint bitIndex4 = (meta4 ^ (octinv4 & innerMask4)) & 0x1F1F1F1Fu;
                uint childBits4 = (meta4 >> 5) & 0x07070707u;
                float qxa = half_ == 0u ? n2.x : n2.y, qxb = half_ == 0u ? n3.z : n3.w;
                float qya = half_ == 0u ? n2.z : n2.w, qyb = half_ == 0u ? n4.x : n4.y;
                float qza = half_ == 0u ? n3.x : n3.y, qzb = half_ == 0u ? n4.z : n4.w;
                vec4 lox = swUnpackQ8x4(floatBitsToUint(rD.x < 0.0 ? qxb : qxa)), hix = swUnpackQ8x4(floatBitsToUint(rD.x < 0.0 ? qxa : qxb));
                vec4 loy = swUnpackQ8x4(floatBitsToUint(rD.y < 0.0 ? qyb : qya)), hiy = swUnpackQ8x4(floatBitsToUint(rD.y < 0.0 ? qya : qyb));
                vec4 loz = swUnpackQ8x4(floatBitsToUint(rD.z < 0.0 ? qzb : qza)), hiz = swUnpackQ8x4(floatBitsToUint(rD.z < 0.0 ? qza : qzb));
                vec4 tmin = max(max(max(fma(lox, vec4(idirx), vec4(origx)), fma(loy, vec4(idiry), vec4(origy))), fma(loz, vec4(idirz), vec4(origz))), vec4(0.0));
                vec4 tmax = min(min(min(fma(hix, vec4(idirx), vec4(origx)), fma(hiy, vec4(idiry), vec4(origy))), fma(hiz, vec4(idirz), vec4(origz))), vec4(tMax));
                for (uint k = 0u; k < 4u; ++k) {
                    uint shift = 8u * k;
                    if (tmin[k] <= tmax[k]) hitmask |= ((childBits4 >> shift) & 255u) << ((bitIndex4 >> shift) & 31u);
                }
            }
            ngroup.y = (hitmask & 0xFF000000u) | (e4 >> 24);
            tgroup.y = hitmask & 0x00FFFFFFu;
        } else {
            tgroup = ngroup;
            ngroup = uvec2(0u);
        }
        while (tgroup.y != 0u) {
            // Baldwin and Weber, "Fast Ray-Triangle Intersections by Coordinate Transformation" (2016).
            uint tri = uint(findMSB(tgroup.y));
            uint at = triBase + tgroup.x + tri * 4u;
            tgroup.y -= 1u << tri;
            vec4 t2 = swTris[at + 2u];
            float transS = dot(t2.xyz, O) + t2.w;
            float transD = dot(t2.xyz, D);
            float dist = -transS / transD;
            if (!(dist > 0.0 && dist < tMax)) continue;
            vec4 t0 = swTris[at], t1 = swTris[at + 1u];
            vec3 p = O + dist * D;
            float u = dot(t0.xyz, p) + t0.w;
            float v = dot(t1.xyz, p) + t1.w;
            if (u >= 0.0 && v >= 0.0 && u + v < 1.0) return true;
        }
        if (ngroup.y <= 0x00FFFFFFu) {
            if (stackPtr == 0u) break;
            ngroup = stack[--stackPtr];
        }
    }
    return false;
}

bool swHitsBox(vec3 o, vec3 rd, float tMax, vec3 lo, vec3 hi) {
    vec3 a = (lo - o) * rd, b = (hi - o) * rd;
    vec3 n = min(a, b), f = max(a, b);
    return max(max(n.x, n.y), max(n.z, 0.0)) <= min(min(f.x, f.y), min(f.z, tMax));
}

// Möller-Trumbore, t in (0, tMax).
bool swHitsTriangle(vec3 o, vec3 d, float tMax, vec3 a, vec3 b, vec3 c) {
    vec3 e1 = b - a, e2 = c - a;
    vec3 h = cross(d, e2);
    float det = dot(e1, h);
    if (abs(det) < 1e-12) return false;
    float f = 1.0 / det;
    vec3 s = o - a;
    float u = f * dot(s, h);
    if (u < 0.0 || u > 1.0) return false;
    vec3 q = cross(s, e1);
    float v = f * dot(d, q);
    if (v < 0.0 || u + v > 1.0) return false;
    float t = f * dot(e2, q);
    return t > 0.0 && t < tMax;
}

#define SW_REFIT_STACK 64
// A refitted binary BVH (tinybvh's 32-byte nodes): its leaves' triangles
// come from the vertices the instance gives, as they are this frame.
bool refitOccluded(SwInstance inst, vec3 o, vec3 d, float tMax) {
    uint nodeBase = inst.info.y, primBase = inst.info.z, stride = inst.info.w;
    SwUints indices = SwUints(inst.addr.zw);
    vec3 rd = vec3(swSafeRcp(d.x), swSafeRcp(d.y), swSafeRcp(d.z));
    if (!swHitsBox(o, rd, tMax, swDynNodes[nodeBase * 2u].xyz, swDynNodes[nodeBase * 2u + 1u].xyz)) return false;
    uint stack[SW_REFIT_STACK];
    uint stackPtr = 0u;
    uint n = 0u;
    for (;;) {
        vec4 a = swDynNodes[(nodeBase + n) * 2u], b = swDynNodes[(nodeBase + n) * 2u + 1u];
        uint leftFirst = floatBitsToUint(a.w), count = floatBitsToUint(b.w);
        if (count > 0u) {
            for (uint t = 0u; t < count; ++t) {
                uint tri = swDynPrims[primBase + leftFirst + t] * 3u;
                vec3 v0 = swVertex(inst.addr.xy, stride, indices.u[tri]);
                vec3 v1 = swVertex(inst.addr.xy, stride, indices.u[tri + 1u]);
                vec3 v2 = swVertex(inst.addr.xy, stride, indices.u[tri + 2u]);
                if (swHitsTriangle(o, d, tMax, v0, v1, v2)) return true;
            }
        } else {
            uint l = (nodeBase + leftFirst) * 2u, r = l + 2u;
            bool hl = swHitsBox(o, rd, tMax, swDynNodes[l].xyz, swDynNodes[l + 1u].xyz);
            bool hr = swHitsBox(o, rd, tMax, swDynNodes[r].xyz, swDynNodes[r + 1u].xyz);
            if (hl && hr) {
                if (stackPtr == SW_REFIT_STACK) return true;
                stack[stackPtr++] = leftFirst + 1u;
            }
            if (hl || hr) {
                n = hl ? leftFirst : leftFirst + 1u;
                continue;
            }
        }
        if (stackPtr == 0u) break;
        n = stack[--stackPtr];
    }
    return false;
}

bool swInstanceOccludes(uint i, vec3 p, vec3 d, float tMax, float height) {
    SwInstance inst = swInstances[i];
    if (inst.range.x < height) return false; // wholly below p: a ray going up can't meet it
    vec3 o = vec3(dot(inst.toObject[0], vec4(p, 1.0)), dot(inst.toObject[1], vec4(p, 1.0)), dot(inst.toObject[2], vec4(p, 1.0)));
    vec3 od = vec3(dot(inst.toObject[0].xyz, d), dot(inst.toObject[1].xyz, d), dot(inst.toObject[2].xyz, d));
    return inst.info.x == 0u ? cwbvhOccluded(inst.info.y, inst.info.z, o, od, tMax) : refitOccluded(inst, o, od, tMax);
}

// Whether anything is within tMax of p towards the sun (the grid's sun:
// `d` must be gridS.xyz, which RayScene::setSunGrid set this frame).
bool swOccluded(vec3 p, vec3 d, float tMax) {
    float height = dot(p, gridS.xyz);
    uint n = gridInfo.x;
    float x = floor((dot(p, gridU.xyz) - gridU.w) / gridS.w), y = floor((dot(p, gridV.xyz) - gridV.w) / gridS.w);
    uint entries = 2u * n * n;
    if (x >= 0.0 && y >= 0.0 && x < float(n) && y < float(n)) {
        uint c = uint(y) * n + uint(x);
        uint first = gridData[2u * c], count = gridData[2u * c + 1u];
        for (uint k = 0u; k < count; ++k)
            if (swInstanceOccludes(gridData[entries + first + k], p, d, tMax, height)) return true;
    }
    for (uint k = 0u; k < gridInfo.z; ++k)
        if (swInstanceOccludes(gridData[entries + gridInfo.y + k], p, d, tMax, height)) return true;
    return false;
}
