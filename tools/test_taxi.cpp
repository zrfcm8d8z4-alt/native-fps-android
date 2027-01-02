#include "../app/src/main/cpp/taxi.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace district;
int main(){
    assert(taxiEtaSeconds(0)==0 && taxiEtaSeconds(42)==15);
    assert(taxiEtaSeconds(-1)<0 && taxiEtaSeconds(INFINITY)<0);
    CityRoad road;
    assert(taxiFare(0)==100 && taxiFare(100)==135 && taxiFare(1)==101);
    assert(taxiFare(-20)==100 && taxiFare(INFINITY)==100);
    float total=road.total();
    for(float s=0;s<total;s+=.5f){
        auto p=road.at(s),f=road.tangent(s),q=taxiCurb(road,s);
        assert(std::abs(cityLength(f)-1)<.001f);
        assert(std::abs(cityLength(q-p)-4.2f)<.001f);
        assert(std::abs((q.x-p.x)*f.x+(q.z-p.z)*f.z)<.001f);
        assert(cityLength(road.at(road.nearest(p))-p)<.06f);
        assert(taxiAhead(road,s,road.wrap(s+25))>24.99f);
    }
    auto left=taxiDoor({0,0},0,0),right=taxiDoor({0,0},0,3);
    assert(left.x<0 && right.x>0 && std::abs(right.z-.98f)<.001f);
    TaxiRoad network;
    assert(!network.links.empty());
    for(CityPoint p:std::vector<CityPoint>{{-46,55},{47,-26},{30,38},{25,4.5f},{-25,58}}){
        auto q=network.at(network.nearest(p));
        assert(cityLength(p-q)<20);
    }
    float from=network.nearest({2.35f,20}),to=network.nearest({-25,-16.35f});
    auto shortcut=network.route(from,to);
    assert(shortcut.total()<network.ahead(from,to)-20);
    auto noLinks=network.routeAvoiding(from,to,[](float,float,const TaxiPath *link){
        return link?100000.f:0.f;
    });
    assert(noLinks.total()>shortcut.total()+20);
    TaxiProgress progress;
    for(int i=0;i<1000;i++)assert(!progress.tick(.02f,0,true));
    for(int i=0;i<300;i++)assert(!progress.tick(.02f,0,false));
    bool retry=false;
    for(int i=0;i<120;i++)retry|=progress.tick(.02f,0,false);
    assert(retry);
    assert(!progress.tick(.02f,1.f,false) && progress.stalled==0);
    for(float a=0;a<network.total();a+=network.total()/12)for(float b=0;b<network.total();b+=network.total()/12){
        auto path=network.route(a,b);
        assert(std::isfinite(path.total()));
        assert(path.total()<=network.ahead(a,b)+1.f);
        assert(cityLength(path.at(0)-network.at(a))<.01f);
        assert(cityLength(path.at(path.total())-network.at(b))<.01f);
        for(size_t i=1;i<path.points.size();i++)assert(cityLength(path.points[i]-path.points[i-1])<1.1f);
    }
    // A parked obstacle beyond a requested stop must not prevent arrival.
    RoadAvoidance avoid;
    auto straight=[](float d){return CityPoint{0,-d};};
    auto clear=[](CityPoint p,float,float){return p.z>-12.f;};
    float speed=avoid.safeSpeed(straight,clear,0,5,.02f,8.f);
    assert(speed==5.f);
    std::puts("Taxi fares, doors, destinations and road routes OK");
}
