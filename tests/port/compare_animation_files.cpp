// Animation files, and the sprite library that is made of them.
#include "drawing_objects.h"
#include <algorithm>
#include <fstream>
#include <map>
#include "sim/animation.h"
#include "sim/sprite_library.h"

using namespace pc2;
using namespace pc2::live;
namespace {
class AnimationFiles : public DrawingCompare {
protected:
    static constexpr addr kLoad = 0x532c40, kLoadFrames = 0x533400;
    static void destroy(addr set) { thiscall(ref<addr>(ref<addr>(set)), set, {1}); }
    static uint32_t hash_of(sim::AnimationSet& s, uint32_t error) {
        Hash h;
        h.add(error);
        h.add_bytes(&s.sequence_count(), 12);
        h.add_bytes(&s.flags(), 28);
        h.add(uint32_t(s.has_own_sizes()));
        h.add(uint32_t(s.loads_late()) << 8 | s.loaded());
        for (int32_t i = 0; i < s.frame_count(); ++i) if (h.add(uint32_t(bool(s.frames()[i]))), s.frames()[i]) h.add(hash(to_guest(s.frames()[i].get()), s.frame_bytes()[i]));
        if (s.colours()) h.add_bytes(s.colours().get(), 512);
        return h.value();
    }
};
} // namespace

// Every animation of both sets of archives, loaded at once and late, with its frames, and destroyed.
TEST_F(AnimationFiles, EveryFile) {
    on_guest([&] {
        const Installed native(install);
        prepare();
        const std::vector<File> all = files(".ani");
        ASSERT_GT(all.size(), 200u);
        for (const bool late : {false, true}) {
            const Comparison c = native.compare([&] {
                for (const File& f : all) {
                    const addr set = call(kNew, {sim::AnimationSet::kBytes});
                    thiscall(kLoad, set, {display, f.archives, f.name, out, late});
                    result(hash_of(ref<sim::AnimationSet>(set), ref<uint32_t>(out)));
                    if (late) {
                        thiscall(kLoadFrames, set);
                        result(hash_of(ref<sim::AnimationSet>(set), 0));
                    }
                    destroy(set);
                }
                return result_count;
            }, other_file_access(true));
            EXPECT_TRUE(c) << (late ? "late: " : "at once: ") << c;
            EXPECT_EQ(c.original_result, all.size() * (late ? 2 : 1));
        }
        std::map<uint32_t, int> versions;
        for (const File& f : all) {
            const addr set = call(kNew, {sim::AnimationSet::kBytes});
            thiscall(kLoad, set, {display, f.archives, f.name, out, 1});
            ++versions[ref<sim::AnimationSet>(set).version()];
        }
        for (const auto& [v, n] : versions) std::cout << n << " files of version " << std::hex << v << std::dec << '\n';
        const addr missing = text("nothing.ani");
        const Comparison c = native.compare([&] {
            const addr set = call(kNew, {sim::AnimationSet::kBytes});
            thiscall(kLoad, set, {display, all[0].archives, missing, out, 0});
            const uint32_t error = ref<uint32_t>(out);
            return error;
        }, other_file_access(true));
        EXPECT_TRUE(c) << c;
        EXPECT_NE(c.original_result, 0u);
    });
}

// Old files and 16-bit frames, which the game does not have but reads. Files that do not exist in the archives come from the game's directory.
TEST_F(AnimationFiles, OtherVersions) {
    on_guest([&] {
        const Installed native(install);
        prepare();
        const addr archives = ref<addr>(0x57c5d8), full = memory(sim::Archives::kPathBytes);
        for (const uint32_t version : {0u, 0xca420001u, 0xca420002u}) for (const int bits : {8, 16}) for (const uint8_t flags : {1, 0x11}) {
            const std::string name = "test" + std::to_string(version & 3) + std::to_string(bits) + std::to_string(flags) + ".ani";
            std::vector<uint8_t> file;
            const auto put = [&](const auto& v) { const auto* p = reinterpret_cast<const uint8_t*>(&v); file.insert(file.end(), p, p + sizeof v); };
            constexpr int32_t kSequences = 3, kFrames = 5;
            for (const uint32_t v : {uint32_t(kSequences), uint32_t(kFrames), 7u, version, 9u}) put(v);
            put(flags); put(uint8_t(bits));
            for (int i = 0; i < 11; ++i) put(int16_t(i * 3));
            put(uint32_t(bits == 8 ? 3 : 0x3e0));       // the invisible colour
            for (int i = 0; i < kSequences; ++i) {
                sim::Sequence now{};
                sim::OldSequence old{};
                std::strcpy(now.name, "walk"); std::strcpy(old.name, "walk");
                now.step_x = old.step_x = i + 0.25; old.frames_per_ms = 0.012; old.offset_y = -3.5;
                old.segments[0] = {i, i + 1, 1, 2};
                version ? put(now) : put(old);
            }
            constexpr uint32_t kSizes[kFrames] = {24, 0, 40, 8, 16};
            std::vector<uint8_t> body;
            const auto body_put = [&](const auto& v) { const auto* p = reinterpret_cast<const uint8_t*>(&v); body.insert(body.end(), p, p + sizeof v); };
            for (int part = 0; part < 4; ++part) for (int i = 0; i < kFrames; ++i) body_put(uint16_t(part * 10 + i));
            for (const uint32_t s : kSizes) if (version == 0xca420002u) body_put(s); else body_put(uint16_t(s));
            if (!version) for (int i = 0; i < kFrames; ++i) body_put(uint8_t(i));
            for (const uint32_t s : kSizes) for (uint32_t i = 0; i < s / 2; ++i) body_put(uint16_t(i % 4 == 1 ? 0x3e0 : i % 4 == 2 ? 3 : 0x7fff - i * 1111));
            if (bits == 8) for (int i = 0; i < 768; ++i) body_put(uint8_t(i * 5));
            put(uint32_t(body.size() + 4));
            file.insert(file.end(), body.begin(), body.end());

            const addr file_name = text(name);
            thiscall(0x402b80, archives, {file_name, full});
            std::string path = ptr<char>(full);
            std::ranges::replace(path, '\\', '/');
            std::filesystem::create_directories((dir / path).parent_path());
            std::ofstream(dir / path, std::ios::binary).write(reinterpret_cast<const char*>(file.data()), std::streamsize(file.size()));
            for (const bool late : {false, true}) {
                const Comparison c = native.compare([&] {
                    const addr set = call(kNew, {sim::AnimationSet::kBytes});
                    thiscall(kLoad, set, {display, archives, file_name, out, late});
                    if (ref<uint32_t>(out)) return 0u;
                    if (late) thiscall(kLoadFrames, set);
                    const uint32_t h = hash_of(ref<sim::AnimationSet>(set), 0);
                    destroy(set);
                    return h;
                }, other_file_access(true));
                EXPECT_TRUE(c) << name << (late ? ", late: " : ": ") << c;
                EXPECT_NE(c.original_result, 0u) << name << " was not found as " << path;
            }
        }
    });
}

TEST_F(AnimationFiles, Library) {
    on_guest([&] {
        const Installed native(install);
        prepare();
        constexpr uint32_t kLibraryBytes = 0x2f890;
        const addr library = memory(kLibraryBytes);
        for (const bool destroys : {false, true}) {
            const Comparison c = native.compare([&] {
                thiscall(0x4e64c0, library, {ref<addr>(0x57c5dc)});
                auto& l = ref<sim::SpriteLibrary>(library);
                uint32_t sets = 0;
                for (int32_t kind = 0; kind < 2; ++kind) for (int32_t look = 0; look < sim::SpriteLibrary::kLooks; ++look) sets += (l.people(kind, look) ? 1 : 0) + (l.special_people(kind, look) ? 1 : 0);
                if (destroys) thiscall(0x4e9e30, library);
                return sets;
            }, other_file_access(true));
            EXPECT_TRUE(c) << (destroys ? "and destroyed: " : "") << c;
            EXPECT_GT(c.original_result, 80u);
        }
    });
}
