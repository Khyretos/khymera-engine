// Windows hot reload (kke/HotPe.h, task 74c): the copy of a hot module gets the running game's name in place of the
// stand-in import, and its .pdb name points at the copied .pdb. Tested on a small PE file built here, so it runs on
// every platform.
#include "kke/HotPe.h"

#include <gtest/gtest.h>

#include <cstring>
#include <string>
#include <vector>

using namespace kke;

namespace {

const std::string kPdb = "C:\\kke\\build\\bin\\hot\\libspinner.pdb";

void put16(std::vector<uint8_t>& b, size_t at, uint32_t v) {
    b[at] = uint8_t(v);
    b[at + 1] = uint8_t(v >> 8);
}
void put32(std::vector<uint8_t>& b, size_t at, uint32_t v) {
    for (int i = 0; i < 4; ++i) b[at + size_t(i)] = uint8_t(v >> (8 * i));
}
void putString(std::vector<uint8_t>& b, size_t at, std::string_view s) { std::memcpy(&b[at], s.data(), s.size()); }

// A 64-bit PE file with one section (address 0x1000 at file offset 0x200): two imports (KERNEL32.dll and the
// stand-in) and one CodeView debug record.
std::vector<uint8_t> smallPe(std::string_view secondImport = kHotHostStandIn) {
    std::vector<uint8_t> b(0x600, 0);
    putString(b, 0, "MZ");
    put32(b, 0x3C, 0x40);
    putString(b, 0x40, std::string_view("PE\0\0", 4));
    put16(b, 0x44, 0x8664); // x64
    put16(b, 0x46, 1);      // one section
    put16(b, 0x54, 240);    // optional header size
    const size_t opt = 0x58;
    put16(b, opt, 0x20b);
    put32(b, opt + 108, 16);
    put32(b, opt + 112 + 1 * 8, 0x1000); // imports
    put32(b, opt + 112 + 1 * 8 + 4, 60);
    put32(b, opt + 112 + 6 * 8, 0x1300); // debug
    put32(b, opt + 112 + 6 * 8 + 4, 28);
    const size_t section = opt + 240;
    putString(b, section, ".rdata");
    put32(b, section + 8, 0x400);
    put32(b, section + 12, 0x1000);
    put32(b, section + 16, 0x400);
    put32(b, section + 20, 0x200);
    auto file = [](uint32_t rva) { return size_t(rva - 0x1000 + 0x200); };
    put32(b, file(0x1000) + 12, 0x1100);
    put32(b, file(0x1000) + 20 + 12, 0x1180);
    putString(b, file(0x1100), "KERNEL32.dll");
    putString(b, file(0x1180), secondImport);
    const size_t entry = file(0x1300), record = file(0x1340);
    put32(b, entry + 12, 2); // CodeView
    put32(b, entry + 16, uint32_t(24 + kPdb.size() + 1));
    put32(b, entry + 20, 0x1340);
    put32(b, entry + 24, uint32_t(record));
    putString(b, record, "RSDS");
    put32(b, record + 20, 1); // age
    putString(b, record + 24, kPdb);
    return b;
}

std::string at(const std::vector<uint8_t>& b, size_t offset) { return reinterpret_cast<const char*>(&b[offset]); }

} // namespace

TEST(HotPe, TheCopyImportsFromTheGameAndNamesItsOwnPdb) {
    auto image = smallPe();
    HotPeFix fix;
    std::string error;
    ASSERT_TRUE(fixHotModuleCopy(image, "starter_game.exe", "kke-hot-7-0-libspinner.pdb", &fix, &error)) << error;
    EXPECT_TRUE(fix.hostImport);
    EXPECT_TRUE(fix.pdbFound);
    EXPECT_TRUE(fix.pdbChanged);
    EXPECT_EQ(fix.pdbBefore, kPdb);
    EXPECT_EQ(at(image, 0x300), "KERNEL32.dll"); // other imports stay
    EXPECT_EQ(at(image, 0x380), "starter_game.exe");
    EXPECT_EQ(at(image, 0x540 + 24), "kke-hot-7-0-libspinner.pdb");
    for (size_t i = 0x380 + 16; i < 0x380 + kHotHostStandIn.size(); ++i) ASSERT_EQ(image[i], 0) << "the rest of the old name is cleared";
    EXPECT_EQ(at(image, 0x540), std::string("RSDS")); // the record itself is untouched (the GUID ties it to the .pdb)
}

TEST(HotPe, ANameThatDoesNotFitChangesNothing) {
    const auto before = smallPe();
    auto image = before;
    std::string error;
    EXPECT_FALSE(fixHotModuleCopy(image, "game.exe", std::string(200, 'x') + ".pdb", nullptr, &error));
    EXPECT_NE(error.find(".pdb"), std::string::npos) << error;
    EXPECT_EQ(image, before);
    EXPECT_FALSE(fixHotModuleCopy(image, std::string(kHotHostStandIn.size() + 1, 'g'), "", nullptr, &error));
    EXPECT_EQ(image, before);
}

TEST(HotPe, OnlyTheStandInIsReplacedAndOnlyPeFilesAreTouched) {
    auto image = smallPe("other.dll");
    HotPeFix fix;
    EXPECT_TRUE(fixHotModuleCopy(image, "game.exe", "", &fix));
    EXPECT_FALSE(fix.hostImport); // the caller refuses such a library: it was not built with kke_add_hot_module
    EXPECT_FALSE(fix.pdbChanged);
    EXPECT_EQ(at(image, 0x380), "other.dll");

    std::vector<uint8_t> elf = { 0x7f, 'E', 'L', 'F' };
    elf.resize(256);
    std::string error;
    EXPECT_FALSE(fixHotModuleCopy(elf, "game.exe", "x.pdb", nullptr, &error));
    EXPECT_NE(error.find("MZ"), std::string::npos) << error;
    auto cut = smallPe();
    cut.resize(0x100); // the section table runs off the end
    EXPECT_FALSE(fixHotModuleCopy(cut, "game.exe", "", nullptr, &error));
}
