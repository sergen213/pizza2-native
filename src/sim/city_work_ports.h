#pragma once
// What the towns need from the outside.

namespace pc2::sim {
struct GameSettings;

class CityWorkPorts {
public:
    virtual GameSettings& settings() = 0;                                   // of the running game
    virtual void report_unknown_word(const char*) = 0;                             // in a city's text file; for the log
protected:
    ~CityWorkPorts() = default;
};
void set_city_work_ports(CityWorkPorts&);
CityWorkPorts& city_work_ports();
} // namespace pc2::sim
