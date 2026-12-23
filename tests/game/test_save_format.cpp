#include "game/save_format.h"
#include <gtest/gtest.h>
#include <cstring>
#include <fstream>
#include <unistd.h>

namespace fs = std::filesystem;
namespace {
class SaveFormat : public testing::Test {
protected:
    void SetUp() override {
        file = fs::temp_directory_path() / ("pc2-save-" + std::to_string(getpid()) + ".piz");
        data.assign(4000, '\0');
        put(0xec, 0x13738317);
        const uint32_t ends[8] = {2400, 2000, 2200, 3000, 2800, 3500, 2600, 4000}; // by directory index
        for (size_t i = 0; i < 8; ++i) put(0xf0 + i * 4, ends[i]);
        put(0x110, 0x2e);
        put(3996, 0x2a);
    }
    void TearDown() override { fs::remove(file); }
    void put(size_t at, uint32_t v) { std::memcpy(data.data() + at, &v, 4); }
    bool check() {
        std::ofstream(file, std::ios::binary).write(data.data(), std::streamsize(data.size()));
        return pc2::game::check_save(file, why);
    }
    fs::path file;
    std::string data, why;
};
} // namespace

TEST_F(SaveFormat, AcceptsEveryReadableVersion) {
    EXPECT_TRUE(check()) << why;
    put(0x110, 0x29);
    EXPECT_TRUE(check()) << why;
}
TEST_F(SaveFormat, RefusesUnknownVersions) {
    put(0x110, 0x28);
    EXPECT_FALSE(check());
    put(0x110, 0x2f);
    EXPECT_FALSE(check());
}
TEST_F(SaveFormat, RefusesATruncatedFile) {
    data.resize(3000);
    EXPECT_FALSE(check());
    data.resize(100);
    EXPECT_FALSE(check());
}
TEST_F(SaveFormat, RefusesAppendedBytes) { data += "xxxx"; EXPECT_FALSE(check()); }
TEST_F(SaveFormat, RefusesAnInterruptedSave) { put(0x10c, 0); EXPECT_FALSE(check()); }
TEST_F(SaveFormat, RefusesSectionsOutOfOrder) {
    put(0xf0 + 6 * 4, 2900); // persons end after cars
    EXPECT_FALSE(check());
}
TEST_F(SaveFormat, RefusesAForeignFile) { put(0xec, 0); EXPECT_FALSE(check()); }
TEST_F(SaveFormat, RefusesAMissingEndMarker) { put(3996, 0); EXPECT_FALSE(check()); }
TEST_F(SaveFormat, RefusesAMissingFile) { EXPECT_FALSE(pc2::game::check_save("/nonexistent/x.piz", why)); }
