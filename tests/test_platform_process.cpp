#include "TestEnv.h"
#include "khy/Platform.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>
#include <thread>

#ifndef _WIN32

namespace {

// What a program prints, standard and error output, lands in the file named for it (the launcher's project log), and a second
// start replaces the first run's text.
TEST(PlatformProcess, OutputGoesToTheNamedFileErrorsIncluded) {
    namespace fs = std::filesystem;
    const fs::path file = khy_test::tempRoot() / "khy_process_output_test.log";
    std::error_code ec;
    fs::remove(file, ec);
    for (const char* word : { "first", "second" }) {
        khy::platform::ProcessSpec spec;
        spec.args = { "/bin/sh", "-c", std::string("echo out-") + word + "; echo err-" + word + " 1>&2" };
        spec.outputFile = file.string();
        std::string why;
        std::unique_ptr<khy::platform::Process> p = khy::platform::Process::start(spec, &why);
        ASSERT_TRUE(p) << why;
        int code = -1;
        for (int i = 0; i < 500 && !p->finished(&code); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        ASSERT_TRUE(p->finished(&code)) << "the program did not end";
        std::ifstream in(file);
        std::stringstream text;
        text << in.rdbuf();
        const std::string got = text.str();
        EXPECT_NE(got.find(std::string("out-") + word), std::string::npos) << got;
        EXPECT_NE(got.find(std::string("err-") + word), std::string::npos) << got;
        if (std::string(word) == "second") {
            EXPECT_EQ(got.find("first"), std::string::npos) << "a new start replaces the old text: " << got;
        }
    }
    fs::remove(file, ec);
}

} // namespace

#endif
