#include "../app/src/main/cpp/controls.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
int main() {
    using district::stick;
    auto r=stick(0,1,0,1); auto l=stick(0,-1,0,1);auto f=stick(0,0,1,1);
    assert(r.x>.99f && std::abs(r.z)<.001f);
    assert(l.x<-.99f && std::abs(l.z)<.001f);
    assert(f.z<-.99f && std::abs(f.x)<.001f);
    r=stick(1.57079632679f,1,0,1);l=stick(1.57079632679f,-1,0,1);f=stick(1.57079632679f,0,1,1);
    assert(r.z>.99f && l.z<-.99f && f.x>.99f);
    auto d=stick(0,1,1,1);assert(std::abs(std::hypot(d.x,d.z)-1)<.001f);
    std::puts("PASS: right & left camera-relative; forward; rotated camera; normalized diagonal");
}
