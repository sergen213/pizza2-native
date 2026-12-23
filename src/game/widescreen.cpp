#include "game/game.h"
namespace pc2::game {
int logical_width(const Settings&, int, int) { return 800; }
void install_widescreen(int) {}
View current_view() { return {}; }
}
