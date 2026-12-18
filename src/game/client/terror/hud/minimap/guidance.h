// SPDX-License-Identifier: GPL-3.0-only
// L4D2 Reborn contributors. GPLv3 section 7(b) applies only to authorized
// Reborn contributions. See README.md#attribution-under-gplv3-section-7b.
// Navigation credits: RagDoll (L4N_Minimap 0.1.19) and the Skeeto contributors.
// Skeeto d1be9474, adapted from RagDoll's L4N_Minimap 0.1.19.
// 2026-12-18: CRT allocation and dependencies supplied by the x64 minimap wrapper.
#pragma once

namespace guidance {
constexpr unsigned Checkpoint=2048,Rescue=32768,PlayerStart=128,Finale=64;
inline unsigned GoalKind(unsigned flags){return flags&Rescue?Rescue:flags&Checkpoint?Checkpoint:flags&Finale?Finale:0;}
constexpr unsigned Excluded=65536|131072|262144|134217728|268435456;
constexpr unsigned Crouch=0x1,Jump=0x2,Stairs=0x1000;
constexpr unsigned MaxGoals=16,MaxRoute=2048;
inline Vec Center(const nav::Area& a){float x=(a.x1+a.x2)*.5f,y=(a.y1+a.y2)*.5f;return{x,y,nav::Height(a,x,y)};}
inline float DistanceSq(const nav::Area& a,Vec p){Vec q{Limit(p.x,a.x1,a.x2),Limit(p.y,a.y1,a.y2),0};q.z=nav::Height(a,q.x,q.y);Vec d=q-p;return d.x*d.x+d.y*d.y+d.z*d.z*4;}
inline bool Walkable(const nav::Area& a){return !(a.flags&Excluded);}
// The original connections are stored separately by side (N/E/S/W).
// Use the overlapping interval on that side, not the average of two area boxes.
inline Vec Portal(const nav::Area& a,const nav::Area& b,unsigned dir=nav::Invalid){
    float minX=nav::Max(a.x1,b.x1),maxX=nav::Min(a.x2,b.x2);
    float minY=nav::Max(a.y1,b.y1),maxY=nav::Min(a.y2,b.y2);
    float x=(minX+maxX)*.5f,y=(minY+maxY)*.5f;
    switch(dir){
    case 0:y=a.y1;break;case 1:x=a.x2;break;case 2:y=a.y2;break;case 3:x=a.x1;break;
    }
    x=Limit(x,a.x1,a.x2);y=Limit(y,a.y1,a.y2);
    return{x,y,nav::Height(a,x,y)};
}
inline bool Passable(const nav::Area& a,const nav::Area& b,unsigned dir=nav::Invalid){
    if(!Walkable(b)||((b.flags&Jump)&&!(b.flags&Stairs)))return false;Vec p=Portal(a,b,dir);
    float dx=nav::Max(0.f,nav::Max(a.x1-b.x2,b.x1-a.x2)),dy=nav::Max(0.f,nav::Max(a.y1-b.y2,b.y1-a.y2));
    float dz=nav::Height(b,p.x,p.y)-p.z;
    return dx*dx+dy*dy<=80*80&&dz<=64&&dz>=-180;
}
enum class State {Off,NoNav,NoGoals,NoRescue,Ambiguous,InvalidGoal,Searching,Route,DirectionOnly,AtGoal,Unavailable};
struct Goal {unsigned root=0,area=0,areas=0;Vec position{};bool start=false,rescue=false,finale=false;};
struct Cost {
    unsigned ladders,unusual;double distance;
    bool Before(const Cost& b)const{
        if(ladders!=b.ladders)return ladders<b.ladders;
        if(unusual!=b.unusual)return unusual<b.unusual;
        return distance<b.distance;
    }
};
struct Node {unsigned parent,visit;int group;unsigned edge,heap,goalNext,rescueDepth;Cost cost;};
inline float Length(Vec d){return std::sqrt(d.Dot(d));}
inline float LinkLength(const nav::Mesh& m,unsigned from,unsigned to,unsigned ladder,unsigned down){
    Vec a=Center(m.areas[from]),b=Center(m.areas[to]);
    if(ladder>=m.ladderCount)return Length(a-b);
    const auto& l=m.ladders[ladder];
    return Length(a-(down?l.top:l.bottom))+l.length+Length(b-(down?l.bottom:l.top));
}
struct BackLink {unsigned from,next,ladder=nav::Invalid,down=0;bool unusual=false;float distance=0;unsigned direction=nav::Invalid;};
struct Navigator {
    Node* nodes=nullptr;unsigned* queue=nullptr;unsigned capacity=0;
    Goal goals[MaxGoals]{};unsigned goalCount=0;bool overflow=false,prepared=false;
    unsigned route[MaxRoute]{},routeCount=0,serial=0,generation=0,head=0,tail=0,edgeCursor=0,source=nav::Invalid;
    unsigned* incoming=nullptr;BackLink* links=nullptr;unsigned linkCount=0,routeSource=nav::Invalid,searches=0;bool building=false;
    unsigned routeLadders=0,routeUnusual=0,seed=nav::Invalid;unsigned goalHead[MaxGoals]{};
    // Optional progress consumer: length is accumulated in the existing bounded
    // route walk, never by another graph search or per-area distance array.
    bool measureLength=false;float routeLength=0;unsigned lengthVisits=0,locationQueries=0;
    // Ambiguous automatic destinations share one bounded reverse search.
    static_assert(MaxGoals<=32);
    unsigned autoGroups=0,seedGroup=0;
    int selected=-1,exitGoal=-1,radioGoal=-1,flowGoal=-1;
    bool hintsRead=false,vehicleReady=false,singleSeed=false;
    unsigned rescueArea=nav::Invalid,exitArea=nav::Invalid,radioArea=nav::Invalid,flowArea=nav::Invalid,targetArea=nav::Invalid;
    Vec target{};bool targetSet=false;State state=State::Off;
    unsigned preparePhase=0,prepareAt=0,prepareEdgeAt=0;Vec prepareAnchor{},startHint{};float startHintDistance=0,startFloor=0;int startGoal=-1;bool findStart=false;float goalBest[MaxGoals]{};
    void Clear(){if(nodes)std::free(nodes);if(queue)std::free(queue);if(incoming)std::free(incoming);if(links)std::free(links);
        autoGroups=seedGroup=0;nodes=nullptr;queue=incoming=nullptr;links=nullptr;capacity=goalCount=routeCount=head=tail=edgeCursor=generation=linkCount=searches=routeLadders=routeUnusual=lengthVisits=locationQueries=0;routeLength=0;selected=exitGoal=radioGoal=flowGoal=-1;hintsRead=singleSeed=false;rescueArea=exitArea=radioArea=flowArea=targetArea=nav::Invalid;targetSet=false;state=State::Off;prepared=overflow=building=false;seed=nav::Invalid;preparePhase=prepareAt=prepareEdgeAt=0;source=routeSource=nav::Invalid;++serial;}
    unsigned Root(unsigned index){while(nodes[index].parent!=index){nodes[index].parent=nodes[nodes[index].parent].parent;index=nodes[index].parent;}return index;}
    bool BeginPrepare(const nav::Mesh& mesh,Vec anchor){
        Clear();prepareAnchor=startHint=anchor;startHintDistance=1e30f;
        if(!mesh.count){prepared=true;state=State::NoNav;return false;}
        nodes=(Node*)std::calloc(1,mesh.count*sizeof(Node));
        queue=(unsigned*)std::malloc(mesh.count*4);
        unsigned totalLinks=mesh.edgeCount+mesh.ladderLinkCount;
        incoming=(unsigned*)std::malloc(mesh.count*4);
        if(totalLinks)links=(BackLink*)std::malloc(totalLinks*sizeof(BackLink));
        if(!nodes||!queue||!incoming||(totalLinks&&!links)){Clear();prepared=true;state=State::Unavailable;return false;}
        capacity=mesh.count;preparePhase=1;prepareAt=prepareEdgeAt=0;state=State::Searching;return true;
    }
    bool PrepareStep(const nav::Mesh& mesh,unsigned budget=512){
        if(!preparePhase)return prepared;
        if(capacity!=mesh.count){Clear();prepared=true;state=State::Unavailable;return false;}
        unsigned done=0;
        while(preparePhase&&done<budget){
            if(preparePhase==1){
                while(prepareAt<capacity&&done++<budget){nodes[prepareAt].parent=prepareAt;nodes[prepareAt].group=-1;incoming[prepareAt]=nav::Invalid;++prepareAt;}
                if(prepareAt<capacity)break;preparePhase=2;prepareAt=0;continue;
            }
            if(preparePhase==2){
                while(prepareAt<capacity&&done<budget){
                    unsigned i=prepareAt;const auto& a=mesh.areas[i];
                    if(!Walkable(a)||prepareEdgeAt>=a.edgeCount){++prepareAt;prepareEdgeAt=0;++done;continue;}
                    unsigned dir=0;while(dir<4&&prepareEdgeAt>=a.dirEnd[dir])++dir;
                    unsigned to=mesh.edges[a.firstEdge+prepareEdgeAt++];++done;
                    if(to>=capacity||!Walkable(mesh.areas[to]))continue;
                    links[linkCount]={i,incoming[to],nav::Invalid,0,!Passable(a,mesh.areas[to],dir),LinkLength(mesh,i,to,nav::Invalid,0),dir};incoming[to]=linkCount++;
                }
                if(prepareAt<capacity)break;preparePhase=3;prepareAt=prepareEdgeAt=0;continue;
            }
            if(preparePhase==3){
                while(prepareAt<mesh.ladderLinkCount&&done++<budget){const auto& link=mesh.ladderLinks[prepareAt++];if(link.from>=capacity||link.to>=capacity||!Walkable(mesh.areas[link.from])||!Walkable(mesh.areas[link.to]))continue;
                    links[linkCount]={link.from,incoming[link.to],link.ladder,link.down,false,LinkLength(mesh,link.from,link.to,link.ladder,link.down)};incoming[link.to]=linkCount++;}
                if(prepareAt<mesh.ladderLinkCount)break;preparePhase=4;prepareAt=0;continue;
            }
            if(preparePhase==4){
                while(prepareAt<capacity&&done<budget){
                    unsigned i=prepareAt;const auto& a=mesh.areas[i];
                    if(!GoalKind(a.spawn)||prepareEdgeAt>=a.edgeCount){++prepareAt;prepareEdgeAt=0;++done;continue;}
                    unsigned to=mesh.edges[a.firstEdge+prepareEdgeAt++];++done;
                    if(to>=capacity)continue;
                    const auto& b=mesh.areas[to];if(GoalKind(a.spawn)==GoalKind(b.spawn))nodes[Root(to)].parent=Root(i);
                }
                if(prepareAt<capacity)break;preparePhase=5;prepareAt=prepareEdgeAt=0;continue;
            }
            if(preparePhase==5){
                while(prepareAt<capacity&&done++<budget){unsigned i=prepareAt++;const auto& a=mesh.areas[i];if(!Walkable(a))continue;
                    if(a.spawn&PlayerStart){Vec p=Center(a),d=p-prepareAnchor;if(d.Dot(d)<startHintDistance){startHintDistance=d.Dot(d);startHint=p;}}
                    if(!GoalKind(a.spawn))continue;
                    unsigned root=Root(i),g=0;for(;g<goalCount&&goals[g].root!=root;++g){}
                    if(g==goalCount){if(goalCount==MaxGoals){overflow=true;continue;}goalHead[goalCount]=nav::Invalid;goals[goalCount++]={root,i,0,{},false,GoalKind(a.spawn)==Rescue,GoalKind(a.spawn)==Finale};}
                    auto& goal=goals[g];nodes[i].group=int(g);nodes[i].goalNext=goalHead[g];goalHead[g]=i;goal.position=goal.position+Center(a);++goal.areas;
                    if(a.spawn&PlayerStart)goal.start=true;}
                if(prepareAt<capacity)break;
                for(unsigned g=0;g<goalCount;++g){goals[g].position=goals[g].position*(1.f/goals[g].areas);goalBest[g]=1e30f;}
                bool haveStart=false;
                for(unsigned g=0;g<goalCount;++g)if(goals[g].start){haveStart=true;break;}
                findStart=!haveStart;startGoal=-1;startFloor=-1e20f;
                preparePhase=6;prepareAt=0;continue;
            }
            if(preparePhase==6){
                while(prepareAt<capacity&&done++<budget){unsigned i=prepareAt++;int g=nodes[i].group;if(g<0||unsigned(g)>=goalCount)continue;
                    const auto& a=mesh.areas[i];
                    if(findStart&&!goals[g].rescue&&!goals[g].finale&&startHint.x>=a.x1&&startHint.x<=a.x2&&startHint.y>=a.y1&&startHint.y<=a.y2){
                        float z=nav::Height(a,startHint.x,startHint.y);
                        if(z>startFloor&&z<=startHint.z+5&&z>=startHint.z-48){startFloor=z;startGoal=g;}
                    }
                    Vec d=Center(a)-goals[g].position;float score=d.Dot(d);if(score<goalBest[g]){goalBest[g]=score;goals[g].area=i;}}
                if(prepareAt<capacity)break;
                if(startGoal>=0)goals[startGoal].start=true;
                for(unsigned g=0;g<goalCount;++g)goals[g].position=Center(mesh.areas[goals[g].area]);
                unsigned rescueGroups=0;for(unsigned g=0;g<goalCount;++g)if(goals[g].rescue)++rescueGroups;
                if(rescueGroups<2)return FinishPrepare();
                preparePhase=7;prepareAt=prepareEdgeAt=head=tail=0;continue;
            }
            if(preparePhase==7){
                // Start at the perimeter: unlike distance to the player this
                // favors the interior of the rescue vehicle, as the game's
                // RescueVehicleAreaDepth selection does.
                while(prepareAt<capacity&&done<budget){
                    const auto& a=mesh.areas[prepareAt];++done;
                    if(prepareEdgeAt>=a.edgeCount){++prepareAt;prepareEdgeAt=0;continue;}
                    unsigned to=mesh.edges[a.firstEdge+prepareEdgeAt++];if(to>=capacity)continue;
                    bool r=IsRescue(prepareAt),t=IsRescue(to);if(r==t)continue;
                    unsigned area=r?prepareAt:to;if(!nodes[area].rescueDepth){nodes[area].rescueDepth=1;queue[tail++]=area;}
                }
                if(prepareAt<capacity)break;preparePhase=8;prepareEdgeAt=0;edgeCursor=nav::Invalid;continue;
            }
            if(preparePhase==8){
                while(head<tail&&done++<budget){
                    unsigned i=queue[head];auto& node=nodes[i];const auto& a=mesh.areas[i];
                    if(!prepareEdgeAt){edgeCursor=incoming[i];prepareEdgeAt=1;}
                    if(node.rescueDepth==16){++head;prepareEdgeAt=0;continue;}
                    unsigned next=nav::Invalid;
                    if(prepareEdgeAt<=a.edgeCount)next=mesh.edges[a.firstEdge+prepareEdgeAt++-1];
                    else if(edgeCursor!=nav::Invalid){next=links[edgeCursor].from;edgeCursor=links[edgeCursor].next;}
                    else {++head;prepareEdgeAt=0;continue;}
                    if(next<capacity&&IsRescue(next)&&!nodes[next].rescueDepth){
                        nodes[next].rescueDepth=node.rescueDepth+1;queue[tail++]=next;
                    }
                }
                if(head<tail)break;preparePhase=9;prepareAt=0;continue;
            }
            if(preparePhase==9){
                while(prepareAt<capacity&&done++<budget){
                    unsigned i=prepareAt++,depth=nodes[i].rescueDepth;if(!depth)continue;
                    if(rescueArea==nav::Invalid||depth>nodes[rescueArea].rescueDepth)rescueArea=i;
                }
                if(prepareAt<capacity)break;
                return FinishPrepare();
            }
        }
        return prepared;
    }
    bool IsRescue(unsigned i)const{return nodes[i].group>=0&&goals[nodes[i].group].rescue;}
    bool FinishPrepare(){prepared=true;preparePhase=0;state=goalCount?State::Ambiguous:State::NoGoals;return true;}
    unsigned GoalNear(const nav::Mesh& mesh,Vec p,unsigned kind)const{
        unsigned area=nav::Invalid;float best=200.f*200;
        mesh.grid.Query(mesh.areas,mesh.count,p.x-200,p.y-200,p.x+200,p.y+200,[&](unsigned i){
            int g=nodes[i].group;if(g<0||(goals[g].start&&g!=startGoal)||(kind&&GoalKind(mesh.areas[i].spawn)!=kind))return;
            float d=DistanceSq(mesh.areas[i],p);if(d<best||(d==best&&i<area)){best=d;area=i;}
        });
        return area;
    }
    void SetGoalHints(const nav::Mesh& mesh,const Vec* exit,const Vec* radio,const Vec* flow){
        if(!prepared||hintsRead)return;
        hintsRead=true;
        if(exit){exitArea=GoalNear(mesh,*exit,Checkpoint);if(exitArea<capacity)exitGoal=nodes[exitArea].group;}
        if(radio){radioArea=GoalNear(mesh,*radio,Finale);if(radioArea<capacity)radioGoal=nodes[radioArea].group;}
        if(flow){flowArea=GoalNear(mesh,*flow,0);if(flowArea<capacity)flowGoal=nodes[flowArea].group;}
    }
    void Select(int requested){
        if(state==State::NoNav||state==State::Unavailable)return;
        int choice=-1;unsigned exact=nav::Invalid,groups=0;
        if(requested){if(unsigned(requested)<=goalCount)choice=requested-1;}
        else {
            auto candidates=[&](unsigned kind){
                int pick=-1;
                for(unsigned g=0;g<goalCount;++g){const auto& goal=goals[g];
                    unsigned type=goal.rescue?Rescue:goal.finale?Finale:Checkpoint;
                    if(goal.start||kind!=type)continue;
                    groups|=1u<<g;
                    if(pick<0||goal.areas>goals[pick].areas)pick=int(g);
                }
                return pick;
            };
            if(vehicleReady){
                if(rescueArea!=nav::Invalid){choice=nodes[rescueArea].group;exact=rescueArea;}
                else choice=candidates(Rescue);
            }
            else if(flowGoal>=0){choice=flowGoal;exact=flowArea;}
            else if(exitGoal>=0){choice=exitGoal;exact=exitArea;}
            else if(radioGoal>=0){choice=radioGoal;exact=radioArea;}
            else {
                bool hasExit=false;
                for(unsigned g=0;g<goalCount;++g)if(!goals[g].start&&!goals[g].rescue&&!goals[g].finale)hasExit=true;
                choice=candidates(hasExit?Checkpoint:Finale);
            }
        }
        if(groups&&(groups&(groups-1))){
            // Refresh may already have resolved a different, cheaper group.
            if(groups==autoGroups)return;
        }else groups=0;
        if(!groups&&choice>=0&&exact==nav::Invalid&&goals[choice].finale)exact=goals[choice].area;
        if(choice!=selected||exact!=targetArea||groups!=autoGroups){autoGroups=groups;selected=choice;targetArea=exact;targetSet=false;source=routeSource=nav::Invalid;routeCount=head=tail=routeLadders=routeUnusual=0;edgeCursor=nav::Invalid;building=false;seed=nav::Invalid;state=State::Ambiguous;++serial;
            if(selected>=0){if(++generation==0){for(unsigned i=0;i<capacity;++i)nodes[i].visit=0;generation=1;}
                singleSeed=exact!=nav::Invalid;seedGroup=0;
                seed=autoGroups?NextGroupSeed():singleSeed?exact:goalHead[selected];
                head=edgeCursor=nav::Invalid;
                building=seed!=nav::Invalid;state=building?State::Searching:State::DirectionOnly;}}
        if(selected<0){State next=(!requested&&vehicleReady)?State::NoRescue:!goalCount?State::NoGoals:requested?State::InvalidGoal:State::Ambiguous;if(state!=next){state=next;++serial;}}
    }
    unsigned NextGroupSeed(){
        while(seedGroup<goalCount){
            const unsigned g=seedGroup++;
            if(autoGroups&(1u<<g)){
                singleSeed=goals[g].finale;
                return singleSeed?goals[g].area:goalHead[g];
            }
        }
        return nav::Invalid;
    }
    Vec Target()const{return targetSet?target:goals[selected].position;}
    unsigned Nearest(const nav::Mesh& mesh,Vec p)const{float ground;float best=256*256;
        unsigned result=nav::Locate(mesh,p,96,ground,Walkable);
        // Mid-ladder positions may be far above either floor. Keep navigation
        // attached to an explicitly linked, goal-reachable ladder endpoint.
        if(result==nav::Invalid)for(unsigned i=0;i<mesh.ladderLinkCount;++i){const auto& link=mesh.ladderLinks[i];
            if(link.from>=capacity||link.to>=capacity||link.ladder>=mesh.ladderCount||nodes[link.from].visit!=generation||!Walkable(mesh.areas[link.from])||!Walkable(mesh.areas[link.to]))continue;
            const auto& l=mesh.ladders[link.ladder];Vec d=l.top-l.bottom;float length=d.Dot(d);if(length<1)continue;float t=Limit((p-l.bottom).Dot(d)/length,0.f,1.f);Vec diff=p-(l.bottom+d*t);float score=diff.Dot(diff);
            if(score<=64*64&&score<best){best=score;result=link.from;}}
        return result;
    }
    void Begin(const nav::Mesh& mesh,Vec p,unsigned ground=nav::Invalid){
        if(selected<0||capacity!=mesh.count)return;++locationQueries;source=ground<mesh.count&&Walkable(mesh.areas[ground])?ground:Nearest(mesh,p);
        Refresh(mesh);
    }
    void Refresh(const nav::Mesh& mesh){
        if(source<capacity&&routeSource==source&&(state==State::Route||state==State::AtGoal))return;
        if(selected>=0){target=targetArea<mesh.count?Center(mesh.areas[targetArea]):goals[selected].position;targetSet=true;}
        State next=State::DirectionOnly;
        if(source<capacity&&nodes[source].visit==generation&&nodes[source].heap==nav::Invalid){
            routeSource=source;routeCount=routeLadders=routeUnusual=0;routeLength=0;unsigned cursor=source;
            while(cursor!=nav::Invalid&&cursor<capacity&&routeCount<MaxRoute){route[routeCount++]=cursor;unsigned edge=nodes[cursor].edge;
                if(edge<linkCount){if(links[edge].ladder!=nav::Invalid)++routeLadders;if(links[edge].unusual)++routeUnusual;}
                unsigned parent=nodes[cursor].parent;
                if(measureLength&&parent<capacity&&edge<linkCount){routeLength+=links[edge].distance;++lengthVisits;}
                cursor=parent;}
            if(cursor!=nav::Invalid){routeCount=0;next=State::DirectionOnly;}
            else {
                const unsigned end=route[routeCount-1];
                if(autoGroups)selected=nodes[end].group;
                target=Center(mesh.areas[end]);
                next=routeCount==1?State::AtGoal:State::Route;
            }
            state=next;++serial;return;
        }
        if(source<capacity&&building)next=State::Searching;
        if(state!=next||routeCount){routeCount=routeLadders=routeUnusual=0;routeSource=nav::Invalid;state=next;++serial;}
    }
    bool Less(unsigned a,unsigned b)const{return nodes[a].cost.Before(nodes[b].cost);}
    void HeapSet(unsigned at,unsigned area){queue[at]=area;nodes[area].heap=at;}
    void HeapRaise(unsigned area,unsigned at){
        while(at){unsigned p=(at-1)/2;if(!Less(area,queue[p]))break;HeapSet(at,queue[p]);at=p;}
        HeapSet(at,area);
    }
    unsigned HeapPop(){
        unsigned result=queue[0],last=queue[--tail],at=0;
        if(tail){
            while(at*2+1<tail){unsigned c=at*2+1;if(c+1<tail&&Less(queue[c+1],queue[c]))++c;
                if(!Less(queue[c],last))break;HeapSet(at,queue[c]);at=c;}
            HeapSet(at,last);
        }
        nodes[result].heap=nav::Invalid;return result;
    }
    // A single reverse Dijkstra field. Keep the existing preference for
    // survivor ground paths, then special traversal, then mandatory ladders.
    void Step(const nav::Mesh& mesh,unsigned budget=4096){
        if(!building||capacity!=mesh.count)return;
        while(budget--){
            if(seed!=nav::Invalid){unsigned area=seed;auto& n=nodes[area];seed=singleSeed?nav::Invalid:n.goalNext;
                if(seed==nav::Invalid&&autoGroups)seed=NextGroupSeed();
                n.visit=generation;n.parent=n.edge=nav::Invalid;n.cost={};HeapRaise(area,tail++);continue;}
            if(edgeCursor==nav::Invalid){
                if(!tail){building=false;break;}
                head=HeapPop();edgeCursor=incoming[head];continue;
            }
            unsigned edge=edgeCursor;const auto& link=links[edge];edgeCursor=link.next;
            auto& n=nodes[link.from];Cost cost=nodes[head].cost;
            cost.ladders+=link.ladder!=nav::Invalid;cost.unusual+=link.unusual;// The stock shortest path adds cost to entering crouch areas.
            // Keep the penalty modest for player guidance, not a bot avoidance rule.
            cost.distance+=nav::Max(link.distance,.01f)*(mesh.areas[head].flags&Crouch?2.f:1.f);
            const bool fresh=n.visit!=generation;
            if(!fresh&&(n.heap==nav::Invalid||!cost.Before(n.cost)))continue;
            n.visit=generation;n.parent=head;n.edge=edge;n.cost=cost;HeapRaise(link.from,fresh?tail++:n.heap);
        }
        Refresh(mesh);
    }
};
}
