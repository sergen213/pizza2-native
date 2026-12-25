#pragma once
#include <cstdint>

namespace pc2::sim {
struct Recipe;
template <class T> struct Ptr;
class Reader;
class Writer;

// What the game object needs from the program around it.
class GamePorts {
public:
    virtual void sleep(uint32_t ms) = 0;

    // Saved games
    virtual int32_t& save_version() = 0;                        // of the game that is being loaded
    virtual uint32_t& start_year() = 0;                         // of the running game
    virtual int32_t position(Reader&) = 0;
    virtual int32_t position(Writer&) = 0;
    virtual void go_to(Writer&, int32_t position) = 0;
    virtual bool has_failed(Reader&) = 0;
    virtual Ptr<Recipe>& shown_recipe() = 0;                    // of the pages of recipes

    // Files
    virtual void show_waiting(bool) = 0;                        // the hourglass
    virtual void show_progress(int32_t percent) = 0;            // in the loading window, at once; comparisons only write it down
    virtual void write_now(char* date_and_time, void* system_time) = 0; // as text (if wanted) and as 16 bytes
    virtual Writer* create_save(bool automatic, int32_t number) = 0;    // also over a protected file; nullptr: impossible
    virtual bool close(Writer*) = 0;                            // true: everything was written
protected:
    ~GamePorts() = default;
};
GamePorts& game_ports();
void set_game_ports(GamePorts&);
} // namespace pc2::sim
