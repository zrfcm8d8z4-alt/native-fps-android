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
    TaxiJobPayment payment;
    payment.accept(157);assert(payment.complete()==157 && payment.complete()==0);
    payment.accept(200);payment.cancel();assert(payment.complete()==0);
    payment.accept(-1);assert(payment.complete()==0);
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
    auto straightRoute=[](float s){return CityPoint{0,-s};};
    auto rightTurn=[](float s){return s<8?CityPoint{0,-s}:CityPoint{s-8,-8};};
    auto leftTurn=[](float s){return s<8?CityPoint{0,-s}:CityPoint{8-s,-8};};
    assert(taxiTurnSignal(straightRoute,0)==0);
    assert(taxiTurnSignal(rightTurn,0)==2 && taxiTurnSignal(leftTurn,0)==1);
    TaxiRoad network;
    assert(!network.links.empty());
    // A recovering patrol in an outer district must stay on that district's
    // connected road, with a waypoint taken from the actual route.
    auto outer=network.at(network.nearest({140.f,-14.f}));
    auto recoveryPoint=patrolRecoveryWaypoint(network,outer,cityYaw(network.tangent(network.nearest(outer))),{-25,-14},2);
    assert(cityLength(recoveryPoint-network.at(network.nearest(recoveryPoint)))<.02f);
    assert(cityLength(recoveryPoint-outer)<14.f);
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
    // Rejoining after a passenger exits early starts at the car, not at the
    // old pickup coordinate. The road target remains ahead of that position.
    CityPoint actual=network.at(network.wrap(from+220.f))+CityPoint{.7f,.4f};
    float nearest=network.nearest(actual),target=taxiReturnTarget(network,actual);
    assert(std::abs(network.ahead(nearest,target)-12.f)<.01f);
    auto rejoin=taxiJoinPath(actual,cityYaw(network.tangent(nearest)),network.route(nearest,target),network.at(target));
    assert(cityLength(rejoin.at(0)-actual)<.001f);
    assert(cityLength(rejoin.at(rejoin.total())-network.at(target))<.01f);
    TaxiProgress progress;
    for(int i=0;i<1000;i++)assert(!progress.tick(.02f,0,true));
    for(int i=0;i<300;i++)assert(!progress.tick(.02f,0,false));
    bool retry=false;
    for(int i=0;i<120;i++)retry|=progress.tick(.02f,0,false);
    assert(retry);
    assert(!progress.tick(.02f,1.f,false) && progress.stalled==0);
    TaxiRecovery recovery;
    for(int attempt=1;attempt<=4;attempt++)assert(recovery.failed()==attempt);
    recovery.reset();
    assert(recovery.failed()==1 && recovery.failed()==2);
    recovery.moved(3.9f);assert(recovery.failures==2);
    recovery.moved(.2f);assert(recovery.failures==0);
    assert(recovery.failed()==1);
    recovery.alternateTried=true;recovery.reset();
    assert(recovery.failures==0 && !recovery.alternateTried);
    TaxiRiderProgress rider;
    assert(!rider.tick(1.f,10.f));
    for(int i=0;i<40;i++)assert(!rider.tick(1.f,10.f));
    // A real approach resets the wait; oscillating without getting closer
    // does not, and eventually releases the unreachable passenger.
    assert(!rider.tick(1.f,9.5f));
    for(int i=0;i<44;i++)assert(!rider.tick(1.f,i%2?9.6f:10.f));
    assert(rider.tick(1.f,9.6f));
    rider.reset();assert(!rider.tick(1.f,10.f));
    assert(!rider.tick(-1.f,10.f) && !rider.tick(1.f,INFINITY));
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
