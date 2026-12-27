#pragma once
// The archives with the files of the game. A file on the disk comes before one in an archive.
#include <string>
#include "sim/list.h"
#include "sim/lock.h"

namespace pc2::sim {
struct ArchiveEntry {
    uint32_t unused_file_time[2];                   // when the packed file was changed, as a FILETIME of Windows; the game never looks
    uint32_t bytes, offset;                         // behind the header
    Ptr<const char> name;                           // with its directory, in small letters
};
static_assert(sizeof(ArchiveEntry) == 20);
struct Archive {
    uint32_t file;                                  // of the C library
    Ptr<uint8_t> index;
    char file_name[260];
    Ptr<int32_t> count;                             // these three point into the index
    Ptr<ArchiveEntry> entries;                      // sorted by name
    Ptr<const char> names;
    Ptr<const uint8_t> memory;                      // the whole archive, when it is a resource of the program
    int32_t is_file;
};
static_assert(sizeof(Archive) == 0x120);
struct OpenFile {
    enum Kind : int32_t { InArchive = 0, Alone = 1, InMemory = 2 };
    enum class From : uint32_t { Begin, Here, End };
    int32_t archive, entry;
    uint32_t bytes, offset, position;
    int32_t used;
    uint32_t file;
    Kind kind;
    Ptr<const uint8_t> memory;

    void seek(int32_t offset, From);                // not behind the end; from the end it counts backwards
};
static_assert(sizeof(OpenFile) == 0x24);
struct FileType {                                   // files of a type have a directory of their own
    char directory[64];
    char extension[16];
    Ptr<FileType> next;
};
static_assert(sizeof(FileType) == 0x54);

// The game's files: in archives, or alone in directories.
struct Archives {
    static constexpr int32_t kArchives = 20, kOpenFiles = 20, kNone = -1;
    static constexpr size_t kPathBytes = 260;
    struct Cursor {                                 // for a walk through all archives
        char name[kPathBytes];
        uint32_t entry[4];                          // the first four fields of the entry
        int32_t archive, index;
    };

    uint32_t vtable;
    Archive archives[kArchives];
    int32_t count;
    Lock lock;
    OpenFile open_files[kOpenFiles];
    char directory[kPathBytes];                     // of the game
    Ptr<FileType> types;
    int32_t files_first;                            // one in a directory takes precedence over the same one in an archive
    int32_t last_position;                          // of last_file; saves moving there again
    uint32_t last_file;

    void create();
    void destroy();
    bool add_file(const char* path);
    bool add_resource(const char* name);
    void set_directory(const char* new_directory, const char* extension);
    void first(Cursor& c) { c.archive = 0; c.index = -1; next(c); }
    bool next(Cursor&);

    OpenFile* open(const char* name);               // nullptr: no such file, or too many open ones
    uint32_t open_handle(const char* name);         // of the system, at the beginning of the file; kNone: no such file
    uint32_t read(uint8_t* to, uint32_t bytes, OpenFile&);
    int32_t read_line(char* to, int32_t bytes, OpenFile&); // returns the length; kNone at the end of the file
    void close(OpenFile&);
    void full_name(const char* name, char (&to)[kPathBytes]);
    FileType* type(const char* extension);
    bool find(const char* full_name, int32_t& archive, int32_t& entry);
private:
    bool read_index(Archive&, const struct ArchiveHeader&);
    std::string path_of(const char* full_name) const;
};
static_assert(offsetof(Archives, count) == 0x1684 && offsetof(Archives, open_files) == 0x16e0 && offsetof(Archives, types) == 0x1ab4
    && sizeof(Archives) == 0x1ac4);

class ArchivePorts {
public:
    // The C library's files. 0: cannot be opened.
    virtual uint32_t open(const char* path) = 0;
    virtual void close(uint32_t file) = 0;
    virtual void seek(uint32_t file, uint32_t position) = 0;
    virtual uint32_t size(uint32_t file) = 0;       // afterwards the file is at its beginning
    virtual uint32_t read(void* to, uint32_t bytes, uint32_t file) = 0;
    virtual int32_t read_character(uint32_t file) = 0;
    virtual const uint8_t* resource(const char* name) = 0;
    // The system's files.
    virtual uint32_t open_handle(const char* path) = 0;
    virtual bool seek_handle(uint32_t handle, uint32_t position) = 0;
    virtual void close_handle(uint32_t handle) = 0;
protected:
    ~ArchivePorts() = default;
};
void set_archive_ports(ArchivePorts&);
} // namespace pc2::sim
