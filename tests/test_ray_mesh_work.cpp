// What a mesh's ray geometry needs when its buffers change (khy/RayMeshWork.h), and the loops over a cell's lamps and
// decals that end whatever the count says. After a graphics card stopped answering in Chaos Buddies on 23 December.
#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <regex>
#include <string>
#include "khy/RayMeshWork.h"

using khy::RayMeshBuffers;
using khy::RayMeshWork;
using khy::rayMeshWork;

namespace {
constexpr RayMeshBuffers kWall{ .vertices = 0x1000, .indices = 0x9000, .vertexCapacity = 640, .indexCapacity = 960, .version = 4, .indexVersion = 3 };
} // namespace

TEST(RayMeshWork, AMeshThatIsTheSameNeedsNothing) { EXPECT_EQ(rayMeshWork(kWall, kWall), RayMeshWork::None); }

TEST(RayMeshWork, MovedCornersAreAnUpdate) {
    RayMeshBuffers now = kWall;
    now.version = 5;
    EXPECT_EQ(rayMeshWork(kWall, now), RayMeshWork::Update);
}

// A wall that lost a piece: the same buffers, other corner numbers. An update isn't allowed then.
TEST(RayMeshWork, OtherCornerNumbersAreBuiltAgain) {
    RayMeshBuffers now = kWall;
    now.version = now.indexVersion = 5;
    EXPECT_EQ(rayMeshWork(kWall, now), RayMeshWork::Build);
}

TEST(RayMeshWork, OtherBuffersMakeANewGeometry) {
    EXPECT_EQ(rayMeshWork({}, kWall), RayMeshWork::Remake); // the first time
    RayMeshBuffers now = kWall;
    now.vertices = 0x2000;
    EXPECT_EQ(rayMeshWork(kWall, now), RayMeshWork::Remake);
    now = kWall;
    now.indices = 0xA000;
    EXPECT_EQ(rayMeshWork(kWall, now), RayMeshWork::Remake);
}

// Freed memory is handed out again: a bigger buffer can stand where the old one stood.
TEST(RayMeshWork, ABiggerBufferAtTheSameAddressMakesANewGeometry) {
    RayMeshBuffers now = kWall;
    now.vertexCapacity = 1024;
    EXPECT_EQ(rayMeshWork(kWall, now), RayMeshWork::Remake);
    now = kWall;
    now.indexCapacity = 1500;
    EXPECT_EQ(rayMeshWork(kWall, now), RayMeshWork::Remake);
}

// Every shader that reads how many lamps or decals a cell lists holds that number to what a cell can list.
TEST(RayMeshWork, NoShaderTrustsACellsCount) {
    const std::regex reads(R"((clusterCounts|decalCounts)\[[^\]]+\])"), held(R"(min\((clusterCounts|decalCounts)\[[^\]]+\], most\))");
    int found = 0;
    for (const auto& file : std::filesystem::directory_iterator(std::filesystem::path(KHY_SOURCE_DIR) / "engine/shaders")) {
        const std::string kind = file.path().extension().string();
        if (kind != ".glsl" && kind != ".frag" && kind != ".vert") continue;
        std::ifstream in(file.path());
        for (std::string line; std::getline(in, line);) {
            if (line.find("buffer ") != std::string::npos || !std::regex_search(line, reads)) continue; // (where it is declared)
            ++found;
            EXPECT_TRUE(std::regex_search(line, held)) << file.path().filename() << ": " << line;
        }
    }
    EXPECT_GE(found, 2);
}
