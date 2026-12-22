// The copy fix-up for Windows hot modules (khy/HotPe.h, task 74c). Rewriting the .pdb name in a copied DLL is the
// trick cr.h uses for Visual Studio builds (Danny Angelo Carminati Grein, MIT, github.com/fungos/cr); the field
// layout is Microsoft's PE/COFF specification. Our own code.
#include "khy/HotPe.h"

#include <utility>
#include <algorithm>
#include <cstring>

namespace khy {

namespace {

struct Pe {
    const std::vector<uint8_t>& b;
    struct Section {
        uint32_t va, size, raw, rawSize;
    };
    std::vector<Section> sections;
    uint32_t dirs = 0, dirCount = 0;

    uint32_t u16(size_t at) const { return at + 2 <= b.size() ? uint32_t(b[at] | (b[at + 1] << 8)) : 0; }
    uint32_t u32(size_t at) const {
        return at + 4 <= b.size() ? uint32_t(b[at]) | (uint32_t(b[at + 1]) << 8) | (uint32_t(b[at + 2]) << 16) | (uint32_t(b[at + 3]) << 24) : 0;
    }
    bool parse(std::string& why) {
        if (b.size() < 0x40 || b[0] != 'M' || b[1] != 'Z') { why = "not a Windows library (no MZ)"; return false; }
        const uint32_t pe = u32(0x3C);
        if (pe + 24 > b.size() || std::memcmp(&b[pe], "PE\0\0", 4) != 0) { why = "not a Windows library (no PE header)"; return false; }
        const uint32_t count = u16(pe + 6), optSize = u16(pe + 20), opt = pe + 24;
        const uint32_t magic = u16(opt);
        if (magic == 0x20b) {
            dirCount = u32(opt + 108);
            dirs = opt + 112;
        } else if (magic == 0x10b) {
            dirCount = u32(opt + 92);
            dirs = opt + 96;
        } else {
            { why = "unknown PE optional header"; return false; }
        }
        const size_t first = size_t(opt) + optSize;
        if (first + size_t(count) * 40 > b.size()) { why = "PE section table is cut off"; return false; }
        for (uint32_t i = 0; i < count; ++i) {
            const size_t s = first + size_t(i) * 40;
            sections.push_back({ u32(s + 12), u32(s + 8), u32(s + 20), u32(s + 16) });
        }
        return true;
    }
    // File offset of a relative address, or 0 when it is in no section's file bytes.
    size_t offset(uint32_t rva) const {
        for (const Section& s : sections) {
            const uint32_t span = std::max(s.size, s.rawSize);
            if (rva >= s.va && rva < s.va + span && rva - s.va < s.rawSize) return size_t(s.raw) + (rva - s.va);
        }
        return 0;
    }
    void dir(uint32_t index, uint32_t& rva, uint32_t& size) const {
        rva = size = 0;
        if (index < dirCount) {
            rva = u32(dirs + index * 8);
            size = u32(dirs + index * 8 + 4);
        }
    }
    // Length of the zero-ended string at `at` (or -1 when it runs off the file).
    long stringLength(size_t at) const {
        for (size_t i = at; i < b.size(); ++i)
            if (b[i] == 0) return long(i - at);
        return -1;
    }
};

bool sameName(const uint8_t* a, std::string_view b) {
    for (size_t i = 0; i < b.size(); ++i) {
        const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c; };
        if (lower(char(a[i])) != lower(b[i])) return false;
    }
    return true;
}

} // namespace

bool fixHotModuleCopy(std::vector<uint8_t>& image, std::string_view hostName, std::string_view pdbName, HotPeFix* fix, std::string* error) {
    HotPeFix found;
    std::string why;
    auto fail = [&](std::string w) {
        if (error) *error = std::move(w);
        return false;
    };
    Pe pe{ image, {}, 0, 0 };
    if (!pe.parse(why)) return fail(why);

    // Where each new name goes, found first so a failure changes nothing.
    size_t hostAt = 0, hostRoom = 0, pdbAt = 0, pdbRoom = 0;
    uint32_t rva = 0, size = 0;
    pe.dir(1, rva, size); // imports: 20-byte descriptors, the name's address at +12, ended by a zero one
    if (size_t at = rva ? pe.offset(rva) : 0) {
        for (; at + 20 <= image.size(); at += 20) {
            const uint32_t nameRva = pe.u32(at + 12);
            if (nameRva == 0 && pe.u32(at + 16) == 0) break;
            const size_t name = pe.offset(nameRva);
            const long length = name ? pe.stringLength(name) : -1;
            if (length == long(kHotHostStandIn.size()) && sameName(&image[name], kHotHostStandIn)) {
                hostAt = name;
                hostRoom = size_t(length);
                break;
            }
        }
    }
    pe.dir(6, rva, size); // debug: 28-byte entries; type 2 is CodeView, its file offset at +24
    if (size_t at = rva ? pe.offset(rva) : 0) {
        for (size_t end = at + size; at + 28 <= end && at + 28 <= image.size(); at += 28) {
            if (pe.u32(at + 12) != 2) continue;
            const size_t record = pe.u32(at + 24);
            const uint32_t recordSize = pe.u32(at + 16);
            if (record + 24 > image.size() || std::memcmp(&image[record], "RSDS", 4) != 0) continue;
            const long length = pe.stringLength(record + 24); // after "RSDS", the 16-byte GUID and the 4-byte age
            if (length < 0 || 24 + uint32_t(length) >= recordSize) continue; // the name ends inside its record
            found.pdbFound = true;
            found.pdbBefore.assign(reinterpret_cast<const char*>(&image[record + 24]), size_t(length));
            pdbAt = record + 24;
            pdbRoom = size_t(length);
            break;
        }
    }
    if (!hostName.empty() && hostAt && hostName.size() > hostRoom)
        return fail("the program name " + std::string(hostName) + " is longer than the " + std::to_string(hostRoom) + " letters a hot module has room for");
    if (!pdbName.empty() && pdbAt && pdbName.size() > pdbRoom)
        return fail("the .pdb name " + std::string(pdbName) + " is longer than the one in the file (" + found.pdbBefore + ")");

    auto write = [&](size_t at, size_t room, std::string_view name) {
        std::memcpy(&image[at], name.data(), name.size());
        std::memset(&image[at + name.size()], 0, room - name.size());
    };
    if (!hostName.empty() && hostAt) {
        write(hostAt, hostRoom, hostName);
        found.hostImport = true;
    }
    if (!pdbName.empty() && pdbAt) {
        write(pdbAt, pdbRoom, pdbName);
        found.pdbChanged = true;
    }
    if (fix) *fix = std::move(found);
    return true;
}

} // namespace khy
