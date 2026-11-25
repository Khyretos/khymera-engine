#!/usr/bin/env python3
"""Writes the two headers that follow from kke/RigidWorld.h (task 221, docs/BACKENDS.md, docs/BACKEND-MODULE-GUIDE.md).

RigidWorld's public member functions are what a game calls. A physics backend implements them as kke::PhysicsBackend
(engine/include/kke/PhysicsBackend.h) and RigidWorld forwards every call to the backend it was made with. Both that header
and the Jolt backend's class declaration (engine/src/backends/jolt/JoltWorld.h) are written from the declarations in
RigidWorld.h, so a function added there appears in both after:

    python3 tools/physics/gen_physics_backend.py          # write
    python3 tools/physics/gen_physics_backend.py --check  # fail when they are out of date (CI)

Functions of the optional groups (ragdolls, joints, characters, cloth, hair, vehicles) get a safe default in PhysicsBackend
(nothing, 0, false), so a second backend only has to write what it can and says so in supports(). The rest are pure virtual.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SRC = os.path.join(ROOT, "engine", "include", "kke", "RigidWorld.h")
OUT_IFACE = os.path.join(ROOT, "engine", "include", "kke", "PhysicsBackend.h")
OUT_JOLT = os.path.join(ROOT, "engine", "src", "backends", "jolt", "JoltWorld.h")
OPTIONAL = re.compile(r"[Rr]agdoll|[Jj]oint|[Cc]haracter|[Cc]loth|[Hh]air|[Vv]ehicle|capsuleFits|sweepCapsule|setWind|^wind$|setGroundGrip|setAmbientTemperature|buildShape|adoptShape")

def strip_comments(s):
    out=[];i=0;n=len(s)
    while i<n:
        if s.startswith('//',i):
            j=s.find('\n',i); j=n if j<0 else j; i=j; continue
        if s.startswith('/*',i):
            j=s.find('*/',i); i=n if j<0 else j+2; out.append(' '); continue
        if s[i]=='"':
            j=i+1
            while j<n and s[j]!='"': j+=2 if s[j]=='\\' else 1
            out.append(s[i:j+1]); i=j+1; continue
        out.append(s[i]); i+=1
    return ''.join(out)
def class_body(text, cls):
    m=re.search(r'\bclass '+cls+r'\b[^;{]*\{',text)
    i=m.end(); d=1; j=i
    while d:
        c=text[j]
        if c=='{': d+=1
        elif c=='}': d-=1
        j+=1
    return text[i:j-1], m.start(), j
def statements(body):
    res=[];cur=[];d=0;pd=0
    for c in body:
        if d==0:
            if c=='(': pd+=1
            elif c==')': pd-=1
            if pd>0 or (c==')'):
                cur.append(c); continue
        if c=='{' and d==0 and pd>0:
            cur.append(c); continue
        if c=='{':
            d+=1; cur.append(c); continue
        if c=='}':
            d-=1; cur.append(c)
            if d==0:
                res.append((''.join(cur).strip(),'block')); cur=[]
            continue
        if c==';' and d==0:
            res.append((''.join(cur).strip(),'stmt')); cur=[]; continue
        if c==':' and d==0 and re.fullmatch(r'\s*(public|private|protected)\s*',''.join(cur)):
            res.append((''.join(cur).strip()+':','access')); cur=[]; continue
        cur.append(c)
    return res
def split_params(p):
    parts=[];d=0;cur=''
    for c in p:
        if c in '(<[{': d+=1
        elif c in ')>]}': d-=1
        if c==',' and d==0: parts.append(cur); cur=''
        else: cur+=c
    if cur.strip(): parts.append(cur)
    return parts
def parse_method(stmt):
    s=' '.join(stmt.split())
    m=re.match(r'^(?P<pre>.*?)\b(?P<name>[A-Za-z_]\w*)\s*\((?P<params>.*)\)\s*(?P<post>(const)?)\s*$',s)
    if not m: return None
    pre=m['pre'].strip(); name=m['name']
    if not pre: return None
    names=[]
    for p in split_params(m['params']):
        d=0;cut=len(p)
        for i,c in enumerate(p):
            if c in '(<[{': d+=1
            elif c in ')>]}': d-=1
            elif c=='=' and d==0: cut=i;break
        decl=p[:cut].strip()
        mm=re.search(r'([A-Za-z_]\w*)\s*$',decl)
        names.append(mm.group(1))
    return dict(ret=pre,name=name,params=m['params'].strip(),pnames=names,const=m['post']=='const')
def analyse(path):
    with open(path) as f:
        text = strip_comments(f.read())
    body, a, b = class_body(text, "RigidWorld")
    pub = True
    methods = []
    types = []
    for t, k in statements(body):
        if k == "access":
            pub = t.startswith("public")
            continue
        if not pub:
            continue
        s = " ".join(t.split())
        mt = re.match(r"^(struct|enum class|enum)\s+(\w+)", s)
        if mt:
            types.append(mt.group(2))
            continue
        mu = re.match(r"^using\s+(\w+)\s*=", s)
        if mu:
            types.append(mu.group(1))
            continue
        if not s or s.startswith(("static", "RigidWorld", "explicit", "~", "friend")) or k == "block":
            continue
        m = parse_method(s)
        if m and m["name"] != "backendName":  # RigidWorld's own: asks its backend
            methods.append(m)
    return methods, types


def no_defaults(params):
    out = []
    for p in split_params(params):
        d = 0
        cut = len(p)
        for i, c in enumerate(p):
            if c in "(<[{":
                d += 1
            elif c in ")>]}":
                d -= 1
            elif c == "=" and d == 0:
                cut = i
                break
        out.append(p[:cut].strip())
    return ", ".join(out)


BANNER = "// GENERATED by tools/physics/gen_physics_backend.py from kke/RigidWorld.h: do not edit, change RigidWorld.h and run the script.\n"


def iface(methods, types):
    o = ["#pragma once\n", BANNER, """// What a physics backend implements (docs/BACKENDS.md, docs/BACKEND-MODULE-GUIDE.md section 6). kke::RigidWorld is what games
// call; it makes one of these (the Jolt one, or the one KKE_PHYSICS / RigidWorld::Settings::backend names) and forwards
// every call to it. Functions of the optional groups (ragdolls, joints, characters, cloth, hair, vehicles) do nothing by
// default: a backend overrides the ones it can and answers false for the group in supports(). Everything else is pure virtual.
#include "kke/RigidWorld.h"

#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace kke {

// The interface every physics backend implements; RigidWorld owns one and forwards to it.
class PhysicsBackend {
public:
    virtual ~PhysicsBackend() = default;
    // The backend's name: what registerPhysicsBackend was given ("jolt").
    virtual const char* backendName() const = 0;
"""]
    for t in types:
        o.append("    // RigidWorld's %s, the same type.\n" % t)
        o.append("    using %s = RigidWorld::%s;\n" % (t, t))
    o.append("    static constexpr BodyId kNoBody = RigidWorld::kNoBody;\n    static constexpr float kHeightHole = RigidWorld::kHeightHole;\n\n")
    for m in methods:
        optional = bool(OPTIONAL.search(m["name"]))
        ps = no_defaults(m["params"])
        if optional and ps:  # the default does nothing with them
            ps = ", ".join("[[maybe_unused]] " + q.strip() for q in split_params(ps))
        decl = "    virtual %s %s(%s)%s" % (m["ret"], m["name"], ps, " const" if m["const"] else "")
        o.append("    // RigidWorld::%s: what it does is written there (kke/RigidWorld.h).\n" % m["name"])
        if optional:
            ret = m["ret"].strip()
            if ret == "void":
                body = " {}\n"
            elif ret.endswith("&"):  # a reference: to a default that outlives the call, not to a temporary
                base = ret[:-1].strip()
                base = base[len("const "):] if base.startswith("const ") else base
                body = " {\n        static const %s none{};\n        return none;\n    }\n" % base
            else:
                body = " { return {}; }\n"
            o.append(decl + body)
        else:
            o.append(decl + " = 0;\n")
    o.append("};\n\n")
    o.append("""// Backends by name. "jolt" is registered when the build has it; a second backend registers itself from its own file's
// registration function (see PhysicsBackends.cpp). The one a world uses: Settings::backend, else the KKE_PHYSICS
// environment variable, else the build's default (CMake KKE_PHYSICS_BACKEND).
using PhysicsFactory = std::function<std::unique_ptr<PhysicsBackend>(const RigidWorld::Settings&)>;
// Adds a backend under `name`; false when the name is taken.
bool registerPhysicsBackend(const std::string& name, PhysicsFactory factory);
// The names of the backends this build has.
std::vector<std::string> physicsBackendNames();
// The build's default backend's name (CMake KKE_PHYSICS_BACKEND, "jolt").
std::string defaultPhysicsBackend();
// The backend `settings` asks for (or KKE_PHYSICS, or the default); null, with the reason in *error, when there is none.
std::unique_ptr<PhysicsBackend> makePhysicsBackend(const RigidWorld::Settings& settings, std::string* error = nullptr);

// RigidWorld forwards to its backend.
""")
    for m in methods:
        args = ", ".join(m["pnames"])
        o.append("inline auto RigidWorld::%s(%s)%s -> %s { return m->%s(%s); }\n" % (m["name"], no_defaults(m["params"]), " const" if m["const"] else "", m["ret"], m["name"], args))
    o.append("inline const char* RigidWorld::backendName() const { return m->backendName(); }\n\n} // namespace kke\n")
    return "".join(o)


def jolt(methods):
    o = ["#pragma once\n", BANNER, """// The Jolt physics backend (docs/BACKENDS.md): the only place Jolt is used. The class holds nothing Jolt in this header; the
// world lives in JoltWorld.cpp's Impl.
#include "kke/PhysicsBackend.h"

#include <span>

namespace kke {

class JoltWorld final : public PhysicsBackend {
public:
    explicit JoltWorld(const RigidWorld::Settings& settings);
    ~JoltWorld() override;
    JoltWorld(const JoltWorld&) = delete;
    JoltWorld& operator=(const JoltWorld&) = delete;
    const char* backendName() const override { return "jolt"; }

"""]
    for m in methods:
        o.append("    %s %s(%s)%s override;\n" % (m["ret"], m["name"], no_defaults(m["params"]), " const" if m["const"] else ""))
    o.append("""
    struct Impl;

private:
    RayHit castRay(const glm::vec3& origin, const glm::vec3& direction, float maxDistance, const std::function<bool(BodyId, Motion)>& accept,
                   bool debris) const;
    std::unique_ptr<Impl> m;
};

std::unique_ptr<PhysicsBackend> makeJoltBackend(const RigidWorld::Settings& settings);

} // namespace kke
""")
    return "".join(o)


def main():
    methods, types = analyse(SRC)
    outputs = {OUT_IFACE: iface(methods, types), OUT_JOLT: jolt(methods)}
    bad = []
    for path, text in outputs.items():
        old = None
        if os.path.exists(path):
            with open(path) as f:
                old = f.read()
        if "--check" in sys.argv:
            if old != text:
                bad.append(os.path.relpath(path, ROOT))
        elif old != text:
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "w") as f:
                f.write(text)
    if bad:
        print("out of date: %s (run python3 tools/physics/gen_physics_backend.py)" % ", ".join(bad))
        return 1
    print("gen_physics_backend: %d functions" % len(methods))
    return 0


if __name__ == "__main__":
    sys.exit(main())
