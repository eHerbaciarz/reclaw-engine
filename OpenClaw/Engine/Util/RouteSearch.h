#ifndef __ROUTE_SEARCH_H__
#define __ROUTE_SEARCH_H__
// Tester only (CMake -DRECLAW_ROUTE_SEARCH=ON, Linux): the running game as a
// tree of processes for scripts/routes/find_route.py. See RouteSearch.cpp.
#ifdef RECLAW_ROUTE_SEARCH
#include <cstdint>
namespace RouteSearch
{
    void Serve(const char* folder, uint32_t step);  // autoplay command "serve FOLDER"
    bool Tick();                                    // each step; true: this process belongs to the search
}
#endif
#endif
