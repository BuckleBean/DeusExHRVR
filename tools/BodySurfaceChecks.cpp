// Standalone x86. Hold the recorded pose at dt=0. Replay the original shirt
// input in both outfits and modes, then the recorded coat poses in each mode.
#include "BodyGeometry.h"
#include <cstdio>
#include <string>
#include <cassert>
#include <fstream>
#include <iterator>
#include <set>
using namespace BodyView;
const std::string folder="build-current/body-view/session-36080/";
struct Record {
    float sample,height,look,worst; V joints[2][6],palm[2][3];
    float give[2],relief[2],rms[3],frame;
};
static_assert(sizeof(Record)==66*4);
void load(Mesh& m,unsigned mode,bool coat){
    std::ifstream mesh(coat?"2026-10-15-hand-mesh-diagnostic/mesh-fixture.bin":"2026-10-18-hand-models/mesh-10233.bin",std::ios::binary);
    Bytes blob(std::istreambuf_iterator<char>(mesh),{});
    m.count=coat?223:162;m.mode=mode;
    std::ifstream sk(coat?"build-current/body-view/bind0.bin":"build-current/body-view/bind1.bin",std::ios::binary);
    assert(sk.read((char*)m.bind.data(),sizeof(V)*m.count));
    assert(prepare(m,[&](uintptr_t addr,void* dst,size_t n){
        if(addr+n>blob.size())return false;
        memcpy(dst,blob.data()+addr,n);return true;
    }));
    for(int j=0;j<2;j++)for(unsigned half=0;half<2;half++){
        const int h=j?101:130;
        const auto rest=basis(m.bind[h]-m.bind[h-2],{0,0,1});
        for(V d:m.collar[j].rim[half]){
            const V target=m.bind[h]+rest.y*d.x+(rest.z*d.y+rest.x*d.z)*(half?-1.f:1.f);
            bool found=false;
            for(unsigned i=0;i<m.handSource.size();i+=52){
                V v;std::memcpy(&v,m.handSource.data()+i,12);
                if(len(target-v)<.001f){found=true;break;}
            }
            assert(found);
        }
    }
    const auto& part=m.part[coat?8:2];
    const auto& batch=m.batch[part.batch];
    const unsigned total=2*(Collar::faces+(coat?Collar::shaftFaces:0));
    assert(part.count>=total);
    for(unsigned i=part.count-total;i<part.count;i++){
        int16_t uv[3][2];
        for(unsigned v=0;v<3;v++){
            const auto index=m.indices[part.first+3*i+v];
            std::memcpy(uv[v],batch.source.data()+52*index+36,4);
        }
        // A cylindrical row with identical coordinates to its neighbour
        // flattens the material to a line despite valid triangle geometry.
        assert(int64_t(uv[1][0]-uv[0][0])*(uv[2][1]-uv[0][1])!=
               int64_t(uv[2][0]-uv[0][0])*(uv[1][1]-uv[0][1]));
    }
}
// Check the actual outward-facing triangles against + Body. Mere connectivity
// across the back did not catch a missing front on either sleeve.
void checkChest(const Mesh& m){
    assert(m.trim.empty()==(m.mode==2));
    if(m.mode==2){
        for(const auto& v:m.nodes)assert(!v.hidden&&!v.rim);
        return;
    }
    const bool coat=m.count==223;
    Mesh full;load(full,2,coat);
    const unsigned first=unsigned(full.nodes.size());
    assert(m.nodes.size()==first+m.trim.size());
    assert(m.indices.size()==3*(coat?3702u:7038u));
    std::vector<std::vector<unsigned>> adj(m.nodes.size());
    using Face=std::array<unsigned,3>;
    auto face=[](const Mesh& mesh,const Part& part,unsigned f){
        Face tri{};
        for(unsigned j=0;j<3;j++)tri[j]=mesh.batch[part.batch].nodes[mesh.indices[part.first+3*f+j]];
        return tri;
    };
    for(unsigned group=0;group<m.ng;group++){
        const auto& part=m.part[group];
        const auto& base=full.part[group];
        std::set<Face> faces;
        const bool shirtSleeve=!coat&&(group==2||group==5);
        if(shirtSleeve)assert(part.count==base.count&&part.count>1800);
        for(unsigned f=0;f<part.count;f++){
            const auto tri=face(m,part,f);
            if(shirtSleeve)assert(tri==face(full,base,f));
            faces.insert(tri);
            for(unsigned j=0;j<3;j++){
                const unsigned a=tri[j],b=tri[(j+1)%3];
                const auto& v=m.nodes[a];
                assert(!v.leg&&!v.hidden);
                if(a<first)assert(chestMargin(coat,group,v)>=0);
                else{
                    const auto& cut=m.trim[a-first];
                    const float lo=chestMargin(coat,group,m.nodes[cut.lo]);
                    const float hi=chestMargin(coat,group,m.nodes[cut.hi]);
                    assert(lo<0&&hi>0&&std::abs(lo+(hi-lo)*cut.t)<.001f);
                }
                adj[a].push_back(b);adj[b].push_back(a);
            }
        }
        if(coat&&(group==1||group==8)){
            unsigned retained=0;
            for(unsigned f=0;f<base.count;f++){
                auto tri=face(full,base,f);
                bool sleeve=true;
                for(unsigned a:tri){
                    const auto& v=full.nodes[a];
                    const float x=std::abs(v.rest.x),z=v.rest.z;
                    const bool shoulder=x>=65||(x>=57&&z>=480)||(x>=45&&z>=500);
                    const bool protect=v.cap||(v.arm&&(group==8||shoulder));
                    if(protect)assert(!m.nodes[a].hidden&&len(m.nodes[a].rest-v.rest)<.001f);
                    sleeve&=protect;
                }
                if(sleeve){assert(faces.count(tri));++retained;}
            }
            assert(retained>300);
            if(group==1){
                // Each lapel must still meet its lining along an original edge.
                const auto& lining=m.part[2];
                std::set<std::array<unsigned,2>> edges;
                for(const auto& tri:faces)for(int i=0;i<3;i++)
                    edges.insert({tri[i],tri[(i+1)%3]});
                bool joined[2]{};
                for(unsigned j=0;j<lining.count;j++){
                    const auto tri=face(m,lining,j);
                    for(int i=0;i<3;i++){
                        unsigned a=tri[i],b=tri[(i+1)%3];
                        if(a<first&&b<first&&(edges.count({b,a})||edges.count({a,b})))
                            joined[m.nodes[a].rest.x>0]=true;
                    }
                }
                assert(joined[0]&&joined[1]);
            }
        }
    }
    for(unsigned i=0;i<m.nodes.size();++i)assert(m.nodes[i].hidden==adj[i].empty());
    bool connected=false;
    unsigned components=0;
    std::vector<bool> seen(adj.size());
    for(unsigned root=0;root<adj.size();root++)if(!seen[root]&&!adj[root].empty()){
        ++components;
        bool left=false,right=false,chest=false,inner=false,back=false;
        bool join[2]{};
        std::vector<unsigned> todo{root};
        while(!todo.empty()){
            unsigned k=todo.back();todo.pop_back();if(seen[k])continue;
            seen[k]=true;
            const auto& v=m.nodes[k];
            left|=v.arm&&v.rest.x>80;right|=v.arm&&v.rest.x<-80;
            chest|=!v.arm&&std::abs(v.rest.x)<25&&v.rest.z>450;
            back|=!v.arm&&std::abs(v.rest.x)<25&&v.rest.y>25&&v.rest.z>500;
            // Both original sleeve joins must still be present, including
            // the shared points the previous cut had clipped on the shirt.
            const V marker{coat?76.323f:64.128f,coat?23.873f:-5.002f,coat?461.65f:475.21f};
            if(!v.rim&&len(V{std::abs(v.rest.x),v.rest.y,v.rest.z}-marker)<.02f)
                join[v.rest.x>0]=true;
            inner|=v.rim&&std::abs(v.rest.x)<60;
            for(unsigned n:adj[k])if(!seen[n])todo.push_back(n);
        }
        // An intermediate cut left two floating shirt fragments under the
        // coat. Every central cut panel must still reach the center or sleeves.
        if(inner)assert(chest||(left&&right));
        connected|=left&&right&&chest&&back&&join[0]&&join[1];
    }
    assert(connected&&components==(coat?18u:35u));
    for(unsigned k=first;k<m.nodes.size();++k){
        const auto& cut=m.trim[k-first];
        const auto& v=m.nodes[k];
        assert(v.rim&&!v.hidden&&adj[k].size()>=2);
        assert(cut.lo<first&&cut.hi<first&&cut.t>0&&cut.t<1);
        assert(v.rest.z>=(coat?455.99f:473.99f));
    }
}
// Check both rims against the generated surface in their own planes.
void checkCollar(const Mesh& m,const Input& input,const Pose& p,const Shape& s,int j,float& worst){
    const int h=j?101:130;
    const V fore=unit(m.bind[h]-m.bind[h-2]);
    const auto& a=p.arm[j];
    const auto& helper=p.bone[h-1];
    const V hand=p.bone[h].apply(m.bind[h]);
    const V shaft=unit(p.bone[h-2].rotate(fore));
    const unsigned firstVertex=m.collar[j].first;
    const V sleeve=(s.position[firstVertex]+s.position[firstVertex+Collar::core-1])*.5f;
    const V center=(hand+sleeve)*.5f;
    assert(len(sleeve-hand)<.01f);
    assert(len(cross(unit(center-a.elbow),shaft))<.001f);
    assert(len(a.wrist-p.world.undo(input.palms[j].apply(m.bind[h])))<.01f);
    assert(len(helper.apply(m.bind[h])-a.wrist)<.01f);
    assert(len(unit(helper.rotate(fore))-shaft)<.001f);
    assert(len(helper.apply(m.bind[h]-fore*wristDepth)-a.joint)<.01f);
    assert(std::abs(len(a.wrist-a.joint)-wristDepth)<.01f);
    const auto& part=m.part[m.count==223?8:2];
    const auto& batch=m.batch[part.batch];
    constexpr unsigned faces=Collar::faces;
    const unsigned total=faces+(m.count==223?Collar::shaftFaces:0);
    assert(part.count>=2*total);
    const unsigned first=part.first+3*(part.count-(2-j)*total);
    for(unsigned i=0;i<faces;i++){
        V v[3],outward{};
        unsigned component=0;
        for(unsigned k=0;k<3;k++){
            const auto index=batch.nodes[m.indices[first+i*3+k]];
            assert(index>=firstVertex&&index<firstVertex+Collar::vertices);
            const unsigned n=index-firstVertex;
            const unsigned piece=n<Collar::core?0:n<Collar::start(1)?1:2;
            if(!k)component=piece;
            assert(piece==component);
            v[k]=s.position[index]-center;
            outward=outward+s.rotation[index].x;
            assert(len(v[k])<10.18f);
        }
        const V normal=cross(v[1]-v[0],v[2]-v[0]);
        assert(len(normal)>.001f&&dot(normal,outward)>0);
        if(!component)assert(dot(unit(normal),v[0])>8.08f);
    }
    // Every outer edge follows its own hand mesh exactly. Both inner
    // edges stay beneath the joint even at extreme wrist angles.
    for(unsigned side=0;side<2;side++){
        const unsigned n=Collar::points(side),rim=firstVertex+Collar::start(side);
        const auto& f=p.bone[side?h:h-1];
        const auto rest=basis(fore,{0,0,1});
        for(unsigned k=0;k<n;k++){
            const V d=m.collar[j].rim[side][k];
            const V orig=m.bind[h]+rest.y*d.x+(rest.z*d.y+fore*d.z)*(side?-1.f:1.f);
            assert(len(f.apply(orig)-s.position[rim+k])<.001f);
            assert(len(s.position[rim+k+n]-center)<8);
        }
    }
    assert(jointStrain(m,s,j)<.001f);
    // The metal shaft meets the far end of the band behind the palm pivot.
    if(m.count==223){
        const unsigned start=firstVertex+Collar::vertices;
        for(unsigned i=faces;i<total;i++){
            V v[3];V outward{};
            for(unsigned k=0;k<3;k++){
                auto index=batch.nodes[m.indices[first+i*3+k]];
                assert(index>=start&&index<start+Collar::shaftVertices);
                v[k]=s.position[index];
                outward=outward+s.rotation[index].x;
            }
            assert(dot(cross(v[1]-v[0],v[2]-v[0]),outward)>0);
        }
        for(unsigned k=0;k<Collar::sides;k++){
            const auto point=s.position[start+(Collar::shaftRows-1)*Collar::sides+k];
            const V seam=s.position[start+k]-a.joint;
            assert(std::abs(dot(seam,shaft))<.01f&&std::abs(len(seam)-9.7f)<.01f);
            assert(dot(a.joint-point,shaft)>36);
            assert(len(cross(point-center,shaft))>8);
        }
    }
    const float height=rimHeight(m,p,s,j);
    assert(std::isfinite(height)&&height<.34f);
    worst=std::max(worst,height);
}
void test(bool coat,unsigned mode,bool wrist=false){
    Mesh m;load(m,mode,coat);
    assert(m.mobility.size()==m.nodes.size());
    checkChest(m);
    assert(!m.hem.empty()==coat);
    for(const auto& edge:m.hem)for(auto k:{edge.a,edge.b})
        assert(!m.nodes[k].arm&&!m.nodes[k].leg&&!m.nodes[k].cap);
    unsigned active=0;
    for(const auto& edge:m.edges)if(m.mobility[edge.a]+m.mobility[edge.b]>=.001f){
        const auto& live=m.flexible.at(active++);
        assert(live.a==edge.a&&live.b==edge.b&&live.length==edge.length);
    }
    assert(active==m.flexible.size()&&active<m.edges.size());
    std::string path=wrist?"build-current/body-view/session-9840/poses"+std::to_string(mode)+".bin":folder+"poses.bin";
    std::ifstream records(path,std::ios::binary),view(folder+"view.bin",std::ios::binary);
    std::ofstream report("build-current/body-view/check-"+std::string(wrist?"wrist":coat?"coat":"shirt")+"-"+std::to_string(mode)+".csv");
    // Retain the original large-panel regression checks alongside the
    // expanded outer wrist. Test both faces of each fold by rest area.
    Cuff large[2];
    for(int side=0;side<2;side++){
        for(const auto& panel:m.cuff[side].panels)if(panel.area>=36)large[side].panels.push_back(panel);
        for(const auto& h:m.cuff[side].folds){
            V a=m.nodes[h.a].rest,e=m.nodes[h.b].rest-a;
            if(len(cross(e,m.nodes[h.c].rest-a))>=36&&len(cross(e,m.nodes[h.d].rest-a))>=36)
                large[side].folds.push_back(h);
        }
    }
    unsigned cases=0,creases=0,half=0,allCreases=0,allHalf=0;
    if(wrist)report<<"sample,frame,side,minArea,maxArea,addedFold,underHalf,over60,offset,width,narrowest\n";
    else report<<"sample,frame,side,offset,width,narrowest,midLo,midHi,midRms,edgeNear,edgeAngle,worst\n";
    unsigned frames=0,failed=0,pinched=0;float maxSeam=0;
    float closest=999,minAngle=180,hemDistance=999,clippedAngle=180;
    for(int j=0;j<2;j++)for(auto& ring:m.section[j]){
        unsigned count=0;for(auto d:ring.diameter)count+=d>0;
        assert(count>=12);
    }
    Record v{};
    assert(records&&view&&report);
    while(records.read((char*)&v,sizeof v)){
        V eye{},gaze{};if(!wrist)assert(view.read((char*)&eye,12)&&view.read((char*)&gaze,12));
        Input input{};Gait g{};Pose p{};Shape s{};
        input.height=v.height;g.posture.owner=g.owner=input.owner=1;
        g.posture.mode=mode;g.posture.frame=g.frame=input.frame=1;
        g.posture.tick=g.tick=input.tick=1000;
        float lo=40,hi=78,c=ramp((555-input.height)/296.39f);
        for(int n=0;n<20;n++){
            float d=.5f*(lo+hi);
            if(ramp((d-40)/38)*(1-ramp((c-.17f)/.65f))<v.look)lo=d;
            else hi=d;
        }
        input.down=(lo+hi)*.5f;
        for(int j=0;j<2;j++){
            const auto a=v.joints[j],h=v.palm[j];
            input.palms[j]=Frame{h[0],h[1],h[2],{}}.at(m.bind[j?101:130],a[2]);
            g.posture.bend[j]=pole(unit(a[2]-a[0]),a[1]-a[0]);
            // The recording contains the old wrist fit. Derive roll from the palm.
            g.ankle[j]=a[5];
        }
        float best=1e8f;
        for(int k=0;k<=(mode==1?0:24)&&best>.04f;k++){
            auto state=g;state.speed=1750+550*(float(k)/24);
            Pose q{};
            if(!solve(m.bind.data(),input,state,mode,q))continue;
            float err=0;
            for(int j=0;j<2;j++){
                auto a=v.joints[j];auto& b=q.arm[j];
                err=std::max({err,len(b.shoulder-a[0]),len(b.elbow-a[1]),len(b.wrist-a[2]),mode==1?0.f:len(q.hip[j]-a[3])});
            }
            if(err<best){p=q;best=err;}
        }

        ++frames;
        if(best>=1e8f||!shape(m,input,p,s)){failed++;continue;}
        const auto d=measure(m,s,eye);
        bool both=false;
        assert(d.worst<1.60f&&!d.stretched);
        for(int j=0;j<2;j++){

            auto a=profile(m,s,p.arm[j],j);
            if(wrist)assert(a.offset>=0&&a.offset<10.5f&&a.width>.74f&&a.width<1.15f&&a.narrowest>.70f);
            else assert(a.offset>=0&&a.offset<12&&a.width>.8f&&a.width<1.15f&&a.narrowest>.75f);
            auto cuff=measureCuff(m.cuff[j],s.position);
            // The fitted coat hem changes which panels face out, and which
            // meet the area threshold. Check both exact counts on each arm.
            assert(cuff.panels==(coat?74u:117u)&&cuff.pairs==(coat?92u:135u));
            assert(cuff.minimum>=0&&cuff.maximum>=cuff.minimum&&cuff.crease>=0);
            allHalf+=cuff.underHalf;allCreases+=cuff.over60;
            auto broad=measureCuff(large[j],s.position);
            assert(broad.panels==(coat?38u:14u)&&broad.pairs==(coat?41u:7u));
            half+=broad.underHalf;creases+=broad.over60;
            if(wrist&&((v.sample==48&&j==0)||v.sample==846||(v.sample==1010&&j==0))){
                assert(broad.minimum>.65f&&broad.maximum<1.6f);
                cases++;
            }
            const auto r=d.middle[j];assert(r.count>0);
            both|=r.low<.75f&&r.high>1.25f;
            if(!coat&&mode==2&&int(v.sample)==372){
                assert(a.offset<5&&a.width>.95f&&a.width<1.05f);
            }
            checkCollar(m,input,p,s,j,maxSeam);
            assert(a.tipOffset>=0&&a.tipOffset<4&&std::abs(a.tipSlide)<(coat?17.f:2.f));
            if(wrist){
                report<<v.sample<<','<<v.frame<<','<<j<<','<<cuff.minimum<<','<<cuff.maximum<<','<<cuff.crease<<','
                      <<cuff.underHalf<<','<<cuff.over60<<','<<a.offset/3<<','<<a.width<<','<<a.narrowest<<'\n';
                continue;
            }
            float nearEye=999,angle=180;
            if(mode==1){
                const V at=eye+unit(cross(gaze,V{0,0,1}))*(j?9.6f:-9.6f);
                unsigned k=unsigned(m.nodes.size()-m.trim.size());
                for(auto cut:m.trim){
                    V end=s.position[k];
                    V moved=end-lerp(s.position[cut.lo],s.position[cut.hi],cut.t);
                    assert(len(moved)<.001f);
                    assert(s.rotation[k].rigid());
                    // Low seam clearance and near clipping of the higher
                    // collar are separate checks. The latter can be inside the
                    // near plane, but only away from the center of this view.
                    if(m.nodes[k].rest.z<480)hemDistance=std::min(hemDistance,len(end-at)/3);
                    const float depth=dot(end-at,gaze);
                    const float off=std::acos(std::clamp(dot(unit(end-at),gaze),-1.f,1.f))/rad;
                    nearEye=std::min(nearEye,len(end-at)/3);
                    angle=std::min(angle,off);
                    const float lo=dot(s.position[cut.lo]-at,gaze);
                    const float hi=dot(s.position[cut.hi]-at,gaze);
                    assert(depth>=std::min(lo,hi)-.001f&&depth<=std::max(lo,hi)+.001f);
                    if(depth<40)clippedAngle=std::min(clippedAngle,off);
                    ++k;
                }
                closest=std::min(closest,nearEye);
                minAngle=std::min(minAngle,angle);
            }
            report<<v.sample<<','<<v.frame<<','<<j<<','<<a.offset/3<<','<<a.width<<','<<a.narrowest<<','<<r.low<<','<<r.high<<','<<r.rms()<<','<<nearEye<<','<<angle<<','<<d.worst<<'\n';
        }
        pinched+=both;
    }
    printf("%s %u frames %u failed %u max profile above rims %.5f units\n",coat?"coat":"shirt",mode,frames,failed,maxSeam);
    printf("  broad below half area %u, folds over 60 degrees %u, key wrists %u, expanded %u and %u\n",half,creases,cases,allHalf,allCreases);
    if(mode==1&&!wrist){
        printf("  closest chest edge %.3f cm, %.3f degrees from gaze\n",closest,minAngle);
        printf("  lower hem %.3f cm, nearest clipped edge angle %.3f degrees\n",hemDistance,clippedAngle);
        assert(hemDistance>13.34f&&hemDistance<100);
        assert(closest>0&&closest<100&&clippedAngle>15);
    }
    assert(!failed&&maxSeam<1.8f&&pinched<10&&allHalf==0);
    if(wrist){
        assert(frames==(mode==1?539:647)&&cases==(mode==1?1:3));
        assert(half<5&&creases<(mode==1?1500u:400u));
    }else{
        assert(frames==1312);
        if(!coat)assert(half==0&&creases==0);
    }
}
int main(){
    setvbuf(stdout,nullptr,_IONBF,0);
    for(bool coat:{true,false})for(unsigned mode:{1u,2u})test(coat,mode);
    for(unsigned mode:{1u,2u})test(true,mode,true);
}
