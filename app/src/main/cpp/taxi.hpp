#pragma once
#include "city_life.hpp"
#include "world_layout.hpp"
#include <utility>

namespace district {
struct TaxiPath {
    std::vector<CityPoint> points;
    std::vector<float> metres;
    void add(CityPoint p){
        if(!points.empty() && cityLength(p-points.back())<.001f)return;
        float d=points.empty()?0.f:metres.back()+cityLength(p-points.back());
        points.push_back(p);metres.push_back(d);
    }
    float total()const{return metres.empty()?0.f:metres.back();}
    CityPoint at(float d)const{
        if(points.empty())return {};
        if(points.size()==1)return points.front();
        d=std::clamp(d,0.f,total());
        int i=std::clamp(int(std::upper_bound(metres.begin(),metres.end(),d)-metres.begin()),1,int(points.size())-1);
        float t=(d-metres[i-1])/(metres[i]-metres[i-1]);
        return points[i-1]+(points[i]-points[i-1])*t;
    }
    CityPoint tangent(float d)const{return cityUnit(at(d+.3f)-at(d-.3f));}
    CityPoint extend(float d)const{
        if(d>total())return at(total())+tangent(total())*(d-total());
        if(d<0)return at(0)+tangent(0)*d;
        return at(d);
    }
};
// Join a route from the vehicle's actual position, including after an early
// exit. Starting at a stale road distance would visibly move the taxi.
inline TaxiPath taxiJoinPath(CityPoint position,float yaw,const TaxiPath &path,CityPoint destination){
    TaxiPath joined;joined.add(position);
    float lead=std::min(5.f,path.total());
    if(lead>.01f){
        auto b=path.at(lead),u=cityForward(yaw),v=path.tangent(lead);
        float h=cityLength(b-position)*.35f;
        for(int i=1;i<=12;i++)joined.add(cityBezier(position,position+u*h,b-v*h,b,i/12.f));
        for(float d=lead+1;d<path.total();d+=1)joined.add(path.at(d));
        joined.add(path.at(path.total()));
    }else joined.add(destination);
    return joined;
}
// Indicate the actual upcoming change of direction, in the same bit layout
// as the player-controlled left/right indicators.
template<class Path> inline int taxiTurnSignal(Path path,float cursor){
    auto now=path(cursor+1.f)-path(cursor);
    auto ahead=path(cursor+13.f)-path(cursor+12.f);
    if(cityLength(now)<.01f || cityLength(ahead)<.01f)return 0;
    float turn=std::remainder(cityYaw(ahead)-cityYaw(now),6.28318530718f);
    return std::abs(turn)<.28f?0:turn>0?2:1;
}
// Follow the district tree in both directions. Each corner follows the
// right-hand lane and dead ends use a low-speed semicircular turn.
inline std::vector<CityPoint> districtExcursion(){
    std::vector<CityPoint> centers={{-52,-14}};
    auto center=[](int i){auto t=worldTiles[i];return CityPoint{t.x*140.f,t.z*140.f-14};};
    auto visit=[&](auto &&self,int i)->void{
        for(int j=1;j<int(worldTiles.size());j++)if(worldTiles[j].parent==i){
            centers.push_back(center(j));self(self,j);
            centers.push_back(i==0?CityPoint{-52,-14}:center(i));
        }
    };
    visit(visit,0);
    std::vector<CityPoint> result;
    auto right=[](CityPoint u){return CityPoint{-u.z,u.x};};
    for(size_t i=0;i<centers.size();i++){
        auto p=centers[i];
        if(i==0){auto u=cityUnit(centers[1]-p);result.push_back(p+right(u)*2.35f);continue;}
        auto u=cityUnit(p-centers[i-1]);
        if(i+1==centers.size()){result.push_back(p+right(u)*2.35f);continue;}
        auto v=cityUnit(centers[i+1]-p);
        float dot=u.x*v.x+u.z*v.z;
        if(dot<-.9f){
            for(int k=0;k<=12;k++){float a=3.1415926536f*k/12;
                result.push_back(p+right(u)*(2.35f*std::cos(a))+u*(2.35f*std::sin(a)));}
        }else result.push_back(p+(right(u)+right(v))*(2.35f/std::max(.1f,1+dot)));
    }
    return result;
}
// A closed right-hand circuit covering both cross streets and the roundabout.
// It is independent of the shorter circuit used by ordinary city residents.
struct TaxiRoad : CityRoad {
    struct Link {float entry=0,exit=0;TaxiPath path;};
    std::vector<Link> links;
    TaxiRoad(){
        p.clear();s.clear();
        std::vector<CityPoint> corners={{2.35f,43},{2.35f,-33.5f},{7.8f,-37.4f}};
        constexpr float pi=3.14159265358979323846f;
        for(int i=0;i<=24;i++){
            float a=.73f+(2.1f-2*pi-.73f)*i/24.f;
            corners.push_back({11.3f*std::cos(a),-45.f+11.3f*std::sin(a)});
        }
        for(CityPoint q:std::vector<CityPoint>{
            {-2.35f,-33.5f},{-2.35f,-16.35f},{-48,-16.35f}})corners.push_back(q);
        for(auto q:districtExcursion())corners.push_back(q);
        for(CityPoint q:std::vector<CityPoint>{{-48,-11.65f},{48,-11.65f},
            {53,-11.65f},{55.3f,-14},{53,-16.35f},{48,-16.35f},
            {-2.35f,-16.35f},{-2.35f,48.65f},{-48,48.65f},{-53,48.65f},
            {-55.3f,51},{-53,53.35f},{-48,53.35f},{48,53.35f},
            {53,53.35f},{55.3f,51},{53,48.65f},{48,48.65f},
            {2.35f,48.65f}})corners.push_back(q);
        int n=int(corners.size());
        for(int i=0;i<n;i++){
            CityPoint prev=corners[(i+n-1)%n],cur=corners[i],next=corners[(i+1)%n];
            float r=std::min({4.2f,cityLength(cur-prev)*.42f,cityLength(next-cur)*.42f});
            CityPoint a=cur+cityUnit(prev-cur)*r,b=cur+cityUnit(next-cur)*r;
            for(int j=0;j<=16;j++){float t=j/16.f,u=1-t;add(a*(u*u)+cur*(2*u*t)+b*(t*t));}
        }
        add(p.front());
        // Connect approaches at the two intersections. Each connector starts
        // and ends on the circuit with matching travel directions.
        std::vector<CityPoint> junctions={{0,-14},{0,51}};
        for(size_t i=1;i<worldTiles.size();i++)junctions.push_back({worldTiles[i].x*140.f,worldTiles[i].z*140.f-14});
        for(CityPoint center:junctions){
            std::vector<std::pair<float,float>> passages;
            float begin=-1;
            for(float d=0;d<total();d+=.25f){
                bool inside=cityLength(at(d)-center)<7.f;
                if(inside && begin<0)begin=d;
                if(!inside && begin>=0){passages.emplace_back(begin,d);begin=-1;}
            }
            for(size_t i=0;i<passages.size();i++)for(size_t j=0;j<passages.size();j++){
                if(i==j)continue;
                float entry=passages[i].first,exit=passages[j].second;
                auto a=at(entry),b=at(exit),u=tangent(entry),v=tangent(exit);
                float dot=u.x*v.x+u.z*v.z;
                float distance=cityLength(b-a);
                if(distance<2.f || distance>22.f || (dot<-.85f && cityLength(center)<60.f))continue;
                if(dot>.9f && std::abs((b.x-a.x)*u.z-(b.z-a.z)*u.x)>1.5f)continue;
                float h=dot<-.85f?10.f:std::clamp(distance*.42f,2.f,10.f);
                Link link;link.entry=entry;link.exit=exit;
                for(int k=0;k<=64;k++){
                    float t=k/64.f;
                    link.path.add(cityBezier(a,a+u*h,b-v*h,b,t));
                }
                links.push_back(std::move(link));
            }
        }
    }
    // Penalize obstructed road edges when a live trip needs a new route.
    // The circuit remains connected even when every alternative is blocked.
    template<class Penalty>
    TaxiPath routeAvoiding(float from,float to,Penalty penalty)const{
        from=wrap(from);to=wrap(to);
        std::vector<float> nodes={from,to};
        for(const auto &l:links){nodes.push_back(l.entry);nodes.push_back(l.exit);}
        std::sort(nodes.begin(),nodes.end());
        nodes.erase(std::unique(nodes.begin(),nodes.end()),nodes.end());
        auto index=[&](float d){return int(std::lower_bound(nodes.begin(),nodes.end(),d)-nodes.begin());};
        int n=int(nodes.size()),start=index(from),goal=index(to);
        std::vector<float> dist(n,INFINITY);
        std::vector<int> prev(n,-1),via(n,-1);
        std::vector<bool> used(n,false);dist[start]=0;
        for(int iter=0;iter<n;iter++){
            int u=-1;
            for(int i=0;i<n;i++)if(!used[i] && (u<0 || dist[i]<dist[u]))u=i;
            if(u<0 || !std::isfinite(dist[u]) || u==goal)break;
            used[u]=true;
            auto relax=[&](int v,float cost,int link){
                if(dist[u]+cost<dist[v]){dist[v]=dist[u]+cost;prev[v]=u;via[v]=link;}
            };
            int v=(u+1)%n;
            float length=ahead(nodes[u],nodes[v]);
            relax(v,length+penalty(nodes[u],length,nullptr),-1);
            for(size_t k=0;k<links.size();k++)if(nodes[u]==links[k].entry)
                relax(index(links[k].exit),links[k].path.total()+
                    penalty(nodes[u],links[k].path.total(),&links[k].path),int(k));
        }
        TaxiPath result;result.add(at(from));
        std::vector<int> chain;
        for(int v=goal;v!=start && prev[v]>=0;v=prev[v])chain.push_back(v);
        std::reverse(chain.begin(),chain.end());
        int u=start;
        for(int v:chain){
            if(via[v]>=0){
                for(auto q:links[via[v]].path.points)result.add(q);
            }else{
                float d=ahead(nodes[u],nodes[v]);
                int steps=std::max(1,int(std::ceil(d)));
                for(int k=1;k<=steps;k++)result.add(at(nodes[u]+d*k/steps));
            }
            u=v;
        }
        return result;
    }
    TaxiPath route(float from,float to)const{
        return routeAvoiding(from,to,[](float,float,const TaxiPath*){return 0.f;});
    }
};
inline float taxiReturnTarget(const TaxiRoad &road,CityPoint position){
    return road.wrap(road.nearest(position)+12.f);
}
// Rejoin the connected road network near the actual patrol position. Choose
// an entry aligned with the car, then follow the network toward the incident.
inline CityPoint patrolRecoveryWaypoint(const TaxiRoad &road,CityPoint position,float yaw,
                                       CityPoint target,int attempt){
    float nearest=road.nearest(position),entry=nearest,best=INFINITY;
    auto forward=cityForward(yaw);
    for(float offset:{-8.f,-4.f,0.f,4.f,8.f}){
        float s=road.wrap(nearest+offset);auto p=road.at(s),dir=road.tangent(s);
        float distance=cityLength(p-position);
        float score=distance+3.f*(1.f-forward.x*dir.x-forward.z*dir.z);
        if(score<best){best=score;entry=s;}
    }
    auto path=road.route(entry,road.nearest(target));
    return path.at(std::min(path.total(),6.f+std::clamp(attempt,1,4)*2.f));
}
// A red light or an assigned police stop must not count as a failed trip.
// Measure advancement along the route, rather than wheel animation or speed.
struct TaxiProgress {
    float checkpoint=0, stalled=0, retry=0;
    void reset(){*this=TaxiProgress{};}
    bool tick(float dt,float progress,bool intentionalStop){
        if(!std::isfinite(progress) || !std::isfinite(dt) || dt<=0)return false;
        if(progress<checkpoint)checkpoint=progress;
        if(progress-checkpoint>=.6f){
            checkpoint=progress;stalled=0;retry=0;return false;
        }
        if(intentionalStop)return false;
        stalled+=dt;retry=std::max(0.f,retry-dt);
        if(stalled<8.f || retry>0)return false;
        retry=8.f;return true;
    }
};
// Replanning alone does not count as progress. Keep failures across replans
// and clear them only after the car has actually travelled a useful distance.
struct TaxiRecovery {
    int failures=0;
    float movedSinceFailure=0;
    bool alternateTried=false;
    void reset(){*this=TaxiRecovery{};}
    void moved(float metres){
        if(!std::isfinite(metres) || metres<=0)return;
        movedSinceFailure+=metres;
        if(movedSinceFailure>=4.f){failures=0;movedSinceFailure=0;}
    }
    int failed(){movedSinceFailure=0;return ++failures;}
};
// Replanning happens in the pedestrian navigator. If none of those attempts
// brings the rider nearer to the door for a long time, release the order so
// the taxi or the player's shift cannot wait forever.
struct TaxiRiderProgress {
    float best=INFINITY,stalled=0;
    void reset(){*this=TaxiRiderProgress{};}
    bool tick(float dt,float distance){
        if(!std::isfinite(dt) || !std::isfinite(distance) || dt<=0 || distance<0)return false;
        if(distance+0.35f<best){best=distance;stalled=0;}
        else stalled+=dt;
        return stalled>=45.f;
    }
};
// Approximation includes a short start and approach allowance.
inline int taxiEtaSeconds(float metres){
    if(!std::isfinite(metres) || metres<0)return -1;
    return metres==0?0:5+int(std::ceil(metres/4.2f));
}
inline int taxiFare(float metres){
    if(!std::isfinite(metres))return 100;
    return 100+int(std::ceil(std::max(0.f,metres)*.35f));
}
inline float taxiAhead(const CityRoad &road,float from,float to){return road.ahead(from,to);}
inline CityPoint taxiCurb(const CityRoad &road,float s,float side=4.2f){
    auto p=road.at(s),f=road.tangent(s);
    return p+CityPoint{-f.z,f.x}*side;
}
inline CityPoint taxiDoor(CityPoint p,float yaw,int seat,float side=1.8f){
    return p+CityPoint{std::cos(yaw),std::sin(yaw)}*(seatDoorSide(seat)*side)
        -cityForward(yaw)*seatDoorBack(seat);
}
enum class TaxiStage { Idle, Pickup, Waiting, Ride, Drop };
enum class TaxiJob { Off, Offer, Pickup, Boarding, Ride, Drop };
// The driver accepts the price shown on the offer. Detours do not change it,
// and an interrupted or already settled job cannot pay a second time.
struct TaxiJobPayment {
    int agreed=0;
    void accept(int quote){agreed=std::max(0,quote);}
    void cancel(){agreed=0;}
    int complete(){int result=agreed;agreed=0;return result;}
};
}
