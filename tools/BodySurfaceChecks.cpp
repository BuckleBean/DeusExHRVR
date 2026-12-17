// Standalone x86. Hold the recorded pose at dt=0. Replay the original shirt
// input in both outfits and modes, then the recorded coat poses in each mode.
#include "BodyGeometry.h"
#include <cstdio>
#include <string>
#include <cassert>
#include <fstream>
#include <iterator>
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
static bool between(V eye,V dir,V a,V b,V c){
    V u=b-a,v=c-a,h=cross(dir,v);
    float det=dot(u,h);if(std::abs(det)<1.e-6f)return false;
    V s=eye-a;float x=dot(s,h)/det;
    if(x<0||x>1)return false;
    V q=cross(s,u);float y=dot(dir,q)/det;
    if(y<0||x+y>1)return false;
    float t=dot(v,q)/det;return t>0&&t<.999;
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
    assert(!m.hem.empty()==(coat&&mode==2));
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
    else report<<"sample,frame,side,offset,width,narrowest,midLo,midHi,midRms,capNear,capAngle,capInView,reverse,area,capDepth,worst\n";
    unsigned frames=0,failed=0,pinched=0;float maxSeam=0;
    float closest=999,minAngle=180;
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
            float nearEye=999,angle=180,area=999,depth=0;unsigned reverse=0,hits=0;
            for(auto& cap:m.caps)if((m.nodes[cap.rim.front()].rest.x>0)==j){
                V center{};
                for(auto k:cap.rim)center=center+s.position[k];
                center=center*(1.f/cap.rim.size());
                V end=s.position[cap.center];
                depth=len(end-center)/3;
                // End near the neck and above the middle of the sleeve,
                // leaving the centre open even on a long cross-body reach.
                const auto& clavicle=p.bone[j?95:124];
                const V inner=p.bone[15].undo(end);
                assert((j?inner.x:-inner.x)>8&&(j?inner.x:-inner.x)<42);
                assert(inner.z>493&&inner.z<523);
                for(unsigned k=cap.first;k<=cap.center;k++){
                    assert(len(s.position[k]-clavicle.apply(m.nodes[k].rest))<.01f);
                    assert(s.rotation[k].rigid());
                }
                for(unsigned k:cap.rim)
                    assert(len(s.position[k]-clavicle.apply(m.nodes[k].rest))<.01f);
                for(int side:{-1,1}){
                    V at=eye+unit(cross(gaze,V{0,0,1}))*float(side*9.6);
                    angle=std::min(angle,std::acos(std::clamp(dot(unit(end-at),gaze),-1.f,1.f))/rad);
                    auto triangle=[&](unsigned a,unsigned b,unsigned c){
                        V x=s.position[a],y=s.position[b],z=s.position[c];
                        V n=cross(y-x,z-x);
                        if(side==1){
                            area=std::min(area,len(n));
                            reverse+=dot(n,(x+y+z)*(1.f/3)-center)<0;
                        }
                        nearEye=std::min({nearEye,len(x-at)/3,len(y-at)/3,len(z-at)/3});
                        if(between(at,gaze*400,x,y,z))hits++;
                    };
                    for(unsigned row=0;row<=Cap::bands;row++)for(unsigned i=0;i<cap.rim.size();i++){
                        unsigned next=(i+1)%unsigned(cap.rim.size());
                        triangle(cap.node(row,next),cap.node(row,i),cap.node(row+1,i));
                        if(row<Cap::bands)triangle(cap.node(row,next),cap.node(row+1,i),cap.node(row+1,next));
                    }
                }
            }
            if(mode==1){
                assert(depth>0);
                closest=std::min(closest,nearEye);
                minAngle=std::min(minAngle,angle);
                assert(area>.1f&&!reverse&&!hits);
            }
            report<<v.sample<<','<<v.frame<<','<<j<<','<<a.offset/3<<','<<a.width<<','<<a.narrowest<<','<<r.low<<','<<r.high<<','<<r.rms()<<','<<nearEye<<','<<angle<<','<<hits<<','<<reverse<<','<<area<<','<<depth<<','<<d.worst<<'\n';
        }
        pinched+=both;
    }
    printf("%s %u frames %u failed %u max profile above rims %.5f units\n",coat?"coat":"shirt",mode,frames,failed,maxSeam);
    printf("  broad below half area %u, folds over 60 degrees %u, key wrists %u, expanded %u and %u\n",half,creases,cases,allHalf,allCreases);
    if(mode==1&&!wrist){
        printf("  closest shoulder %.3f cm, end %.3f degrees from gaze\n",closest,minAngle);
        assert(closest>13.34f&&minAngle>40);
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
