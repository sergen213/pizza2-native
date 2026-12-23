#include "core/log.h"
#include "runtime/internal.h"
#include <algorithm>
#include <cctype>
#include <deque>
#include <fstream>
#include <map>
#include <sys/mman.h>
#include <vector>

namespace pc2::guest {
namespace {
struct ExportKey { std::string dll, name; auto operator<=>(const ExportKey&) const = default; };
std::map<ExportKey, addr> g_exports;
std::deque<Module> g_modules; // stable addresses; the main module is first

std::string norm(std::string_view dll) {
    std::string s(dll);
    std::ranges::transform(s, s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    if (s.ends_with(".dll")) s.resize(s.size() - 4);
    return s;
}
std::string ordinal_name(uint32_t o) { return "#" + std::to_string(o); }

void missing_import(Call& c) {
    log::error(log::Cat::Compat, "the game called {}, which is not implemented (from {})", c.name, describe(c.r.eip));
    request_exit(4);
    exit_thread(4);
}

#pragma pack(push, 1)
struct FileHeader { uint16_t machine, sections; uint32_t time, symbols, symbol_count; uint16_t optional_size, flags; };
struct DataDir { uint32_t rva, size; };
struct OptionalHeader {
    uint16_t magic; uint8_t linker[2]; uint32_t code, data, bss, entry, code_base, data_base, image_base, section_align, file_align;
    uint16_t versions[6]; uint32_t win32, image_size, headers_size, checksum; uint16_t subsystem, dll_flags; uint32_t stack[2], heap[2], loader_flags, dirs;
    DataDir dir[16];
};
struct Section { char name[8]; uint32_t vsize, rva, raw_size, raw_offset, relocs, lines; uint16_t reloc_count, line_count; uint32_t flags; };
#pragma pack(pop)
} // namespace

void export_symbol(std::string_view dll, std::string_view name, addr thunk) { g_exports[{norm(dll), std::string(name)}] = thunk; }
void export_ordinal(std::string_view dll, uint32_t o, addr thunk) { g_exports[{norm(dll), ordinal_name(o)}] = thunk; }
addr find_export(std::string_view dll, std::string_view name) {
    const auto it = g_exports.find({norm(dll), std::string(name)});
    return it == g_exports.end() ? 0 : it->second;
}
bool has_module(std::string_view dll) {
    const auto n = norm(dll);
    const auto it = g_exports.lower_bound({n, ""});
    return it != g_exports.end() && it->first.dll == n;
}
const Module* find_module(std::string_view name) {
    if (name.empty()) return g_modules.empty() ? nullptr : &g_modules.front();
    const auto n = norm(name);
    for (const auto& m : g_modules) if (m.name == n || m.name + ".exe" == n) return &m;
    return nullptr;
}
std::string describe(addr a) {
    for (const auto& m : g_modules) if (a >= m.base && a < m.base + m.size) return std::format("{}:{:#x}", m.name, a);
    return std::format("{:#x}", a);
}
addr module_export(const Module& m, std::string_view name, uint32_t ordinal) {
    const addr nt = m.base + ref<uint32_t>(m.base + 0x3c);
    const auto& opt = ref<OptionalHeader>(nt + 24);
    if (!opt.dir[0].size) return 0;
    const uint32_t* e = ptr<uint32_t>(m.base + opt.dir[0].rva); // [4]=ordinal base [5]=functions [6]=names [7..9]=tables
    const uint32_t* functions = ptr<uint32_t>(m.base + e[7]);
    if (name.empty()) return ordinal >= e[4] && ordinal - e[4] < e[5] ? m.base + functions[ordinal - e[4]] : 0;
    const uint32_t* names = ptr<uint32_t>(m.base + e[8]);
    const uint16_t* ordinals = ptr<uint16_t>(m.base + e[9]);
    for (uint32_t i = 0; i < e[6]; ++i)
        if (name == ptr<char>(m.base + names[i])) return m.base + functions[ordinals[i]];
    return 0;
}

std::optional<Module> load_module(const std::filesystem::path& path, bool is_dll, std::string& error) {
    if (!init_memory()) { error = "the low 4 GiB of the address space are not available"; return std::nullopt; }
    init_thunks();
    std::ifstream in(path, std::ios::binary);
    std::vector<char> file((std::istreambuf_iterator<char>(in)), {});
    const auto bad = [&](const char* why) { error = std::format("{}: {}", path.filename().string(), why); return std::nullopt; };
    if (file.size() < 0x200 || file[0] != 'M' || file[1] != 'Z') return bad("not a Windows executable");
    uint32_t nt;
    std::memcpy(&nt, &file[0x3c], 4);
    if (nt > file.size() - 24 - sizeof(OptionalHeader) || std::memcmp(&file[nt], "PE\0\0", 4) != 0) return bad("not a PE file");
    FileHeader fh;
    OptionalHeader opt;
    std::memcpy(&fh, &file[nt + 4], sizeof fh);
    std::memcpy(&opt, &file[nt + 24], sizeof opt);
    if (fh.machine != 0x14c || opt.magic != 0x10b) return bad("not a 32-bit x86 executable");
    const size_t table = nt + 24 + fh.optional_size;
    if (table + fh.sections * sizeof(Section) > file.size() || opt.image_size > 0x10000000 || opt.headers_size > file.size() || opt.headers_size > opt.image_size) return bad("damaged headers");
    const auto* sections = reinterpret_cast<const Section*>(&file[table]);

    Module m;
    m.name = norm(path.filename().string());
    if (m.name.ends_with(".exe")) m.name.resize(m.name.size() - 4);
    m.path = path;
    m.size = (opt.image_size + 0xfff) & ~0xfffu;
    m.base = opt.image_base;
    void* want = ptr(m.base);
    void* got = m.base >= kArenaBase && m.base < kArenaEnd ? (alloc_pages(m.size, true, m.base) ? want : MAP_FAILED)
              : m.base >= kImageBase && m.base + m.size <= kCodeBase && !is_dll
              ? mmap(want, m.size, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) // replaces the placeholder
              : MAP_FAILED;
    if (got != want) {
        if (got != MAP_FAILED) munmap(got, m.size);
        if (!opt.dir[5].size) return bad("its fixed load address is occupied");
        if (!(m.base = alloc_pages(m.size, true))) return bad("out of guest memory");
    }
    std::memcpy(ptr(m.base), file.data(), opt.headers_size);
    for (int i = 0; i < fh.sections; ++i) {
        const Section& s = sections[i];
        const uint32_t n = std::min(s.raw_size, s.vsize ? std::max(s.vsize, 1u) : s.raw_size);
        if (uint64_t(s.rva) + std::max(n, s.vsize) > m.size || uint64_t(s.raw_offset) + n > file.size()) return bad("damaged section table");
        std::memcpy(ptr(m.base + s.rva), &file[s.raw_offset], n);
    }
    if (const uint32_t delta = m.base - opt.image_base) {
        for (addr p = m.base + opt.dir[5].rva, end = p + opt.dir[5].size; p + 8 <= end;) {
            const uint32_t page = ref<uint32_t>(p), size = ref<uint32_t>(p + 4);
            if (size < 8) break;
            for (addr q = p + 8; q < p + size; q += 2) {
                const uint16_t e = ref<uint16_t>(q);
                if (e >> 12 == 3) ref<uint32_t>(m.base + page + (e & 0xfff)) += delta;
            }
            p += size;
        }
    }
    if (opt.dir[1].size) {
        for (const uint32_t* d = ptr<uint32_t>(m.base + opt.dir[1].rva); d[3]; d += 5) {
            const std::string dll = ptr<char>(m.base + d[3]);
            const Module* native = find_module(dll);
            const uint32_t* names = ptr<uint32_t>(m.base + (d[0] ? d[0] : d[4]));
            uint32_t* iat = ptr<uint32_t>(m.base + d[4]);
            for (; *names; ++names, ++iat) {
                const bool by_ordinal = *names >> 31;
                const std::string name = by_ordinal ? ordinal_name(*names & 0xffff) : ptr<char>(m.base + *names + 2);
                addr target = find_export(dll, name);
                if (!target && native) target = module_export(*native, by_ordinal ? "" : name, *names & 0xffff);
                if (!target) {
                    // Unknown imports only matter if they are called.
                    static std::deque<std::string> names_kept;
                    log::debug(log::Cat::Compat, "{} imports unimplemented {}!{}", m.name, dll, name);
                    target = make_thunk(names_kept.emplace_back(dll + "!" + name).c_str(), &missing_import, 0);
                }
                *iat = target;
            }
        }
    }
    m.entry = opt.entry ? m.base + opt.entry : 0;
    if (is_dll) g_modules.push_back(m);
    else g_modules.push_front(m);
    log::info(log::Cat::Compat, "loaded {} at {:#x} ({} KiB)", m.name, m.base, m.size / 1024);
    return m;
}

void collect_dll_entries(std::vector<std::pair<addr, addr>>& out) {
    for (size_t i = 1; i < g_modules.size(); ++i) if (g_modules[i].entry) out.emplace_back(g_modules[i].base, g_modules[i].entry);
}
} // namespace pc2::guest
