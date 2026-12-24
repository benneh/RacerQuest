// SPDX-License-Identifier: AGPL-3.0-or-later
#include "local_engine_audio.hpp"
#include "audio_mixer.hpp"
#include "player_pod_motion.hpp"
#include "pod_view.hpp"
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
static Mesh box(Vec3 centre) {
    Mesh mesh;for(auto p:{Vec3{-1,-2,-1},Vec3{1,-2,-1},Vec3{1,2,1},Vec3{-1,2,1}})mesh.vertices.push_back(Vertex{gameToVR(p+centre)});
    mesh.indices={0,1,2,0,2,3};return mesh;
}
int main(int argc,char **argv){try{
    require(argc==3,"local_engine_audio_tests executable assets");
    PodModel synthetic;synthetic.partNodes={true,true,true,false,false};
    synthetic.rightEngine.meshes.push_back(box({4,10,0}));synthetic.leftEngine.meshes.push_back(box({-4,10,0}));
    synthetic.rightEngine.meshes[0].vertices.push_back(Vertex{gameToVR({1e6f,1e6f,1e6f})}); // Unreferenced cache data.
    auto plume=box({0,10000,0});plume.effect.plume=true;synthetic.rightEngine.meshes.push_back(plume);
    auto emitter=prepareLocalEngineEmitter(synthetic);std::array<Mat4,5> parts{};Vec3 point;
    require(emitter.count==2&&emitter.position(parts,point)&&length(point-Vec3{0,10,0})<1e-5f,"Emitter included exhaust/unreferenced geometry or lost coordinate scale");
    synthetic.partNodes[3]=synthetic.partNodes[4]=true;
    synthetic.rightSecondaryEngine.meshes.push_back(box({6,20,2}));synthetic.leftSecondaryEngine.meshes.push_back(box({-6,20,2}));
    emitter=prepareLocalEngineEmitter(synthetic);require(emitter.count==4&&emitter.position(parts,point)&&length(point-Vec3{0,15,1})<1e-5f,"Secondary pair omitted from aggregate emitter");
    parts[0].m[12]=NAN;require(!emitter.position(parts,point),"Invalid display transform became an audio source");
    synthetic.rightEngine.meshes[0].indices[0]=999;
    require(prepareLocalEngineEmitter(synthetic).count==0,"Invalid geometry failed to retain stereo fallback");
    const auto models=Bytes::read(std::string(argv[2])+"/out_modelblock.bin"),textures=Bytes::read(std::string(argv[2])+"/out_textureblock.bin");
    unsigned poses=0;
    for(unsigned pilot=0;pilot<23;++pilot) {
        const auto ids=readPodModelIds(argv[1],pilot);
        const auto pod=parsePodModel(models.asset(ids.detailed,2,1),textures);
        const auto anchor=prepareLocalEngineEmitter(pod);
        if(anchor.count!=(pilot==19?4u:2u))throw std::runtime_error("Missing solid engine emitter for pilot "+std::to_string(pilot));
        auto motion=preparePlayerPodMotion(argv[1],pilot,pod);
        for(bool stable:{false,true})for(float yaw:{-2.f,0.f,2.f}) {
            PodPoseInput sample;sample.body=vrTransformToGame(podBodyPose({100,200,30},{std::sin(yaw),std::cos(yaw),0},{0,0,1}));
            sample.motion.flags0=2;sample.motion.speed=300;sample.motion.bodyPosition={100,200,30};
            motion.reset(sample);for(unsigned tick=0;tick<120;++tick)motion.update(sample,1./120);
            motion.present(sample.body,stable);
            Vec3 world;require(anchor.position(motion.parts,world)&&length(world-Vec3{100,200,30})<500,"Engine emitter escaped displayed craft");
            const Vec3 shift{400,-300,100};auto translated=motion.parts;for(auto &part:translated)part=Mat4::translation(shift)*part;
            require(anchor.position(translated,point)&&length(point-world-shift)<.0002f,"Audio source did not follow the displayed part transforms");
            ++poses;
        }
        std::cout<<"ENGINE_EMITTER pilot="<<pilot<<" engines="<<anchor.count<<'\n';
    }
    EngineAudioState state;EngineAudioInput input;input.speed=100;input.throttle=1;OriginalRandom random;
    const auto original=updateOriginalEngineAudio(state,input,1./120,random);require(original.count==2,"Expected original gear and thrust layers");
    auto spatial=original;applyLocalEngineHeadphones(spatial,{0,40,0},{},true);
    for(unsigned i=0;i<original.count;++i){const auto &a=original.sounds[i],&b=spatial.sounds[i];require(a.sound==b.sound&&a.pitch==b.pitch&&a.volume==b.volume&&a.pan==b.pan&&a.priority==b.priority&&b.headphones&&b.worldPositioned&&b.sourceVolume<0,"Local spatial metadata changed authored sample/gain/pitch/pan");}
    auto stereo=original;applyLocalEngineHeadphones(stereo,{0,40,0},{},false);require(!stereo.sounds[0].worldPositioned&&!stereo.sounds[0].headphones,"Stereo unexpectedly became positional");
    SoundEvents unrelated;unrelated.emit({114,7,.25f,1,false});unrelated.emit({166,4,.25f,1,true});unrelated.emit({143,7,.25f,1,true});applyLocalEngineHeadphones(unrelated,{0,40,0},{},true);for(unsigned i=0;i<unrelated.count;++i)require(!unrelated.sounds[i].worldPositioned,"Non-local-loop sound entered local engine adaptation");
    EngineSoundBank bank;auto pcm=std::make_shared<PcmSound>();pcm->channels=1;pcm->sampleRate=48000;
    uint32_t seed=5;for(unsigned n=0;n<48000;++n){seed=seed*1664525u+1013904223u;pcm->samples.push_back((int(seed>>16)-32768)*(.15f/32768));}
    for(unsigned id:{170u,174u})bank.sounds[id]=pcm;
    auto mixer=std::make_unique<AudioMixer>(bank,48000),dry=std::make_unique<AudioMixer>(bank,48000);
    AudioFrame frame;frame.active=frame.listenerValid=frame.headphoneMode=true;frame.volume=1;frame.events=spatial;
    auto plain=frame;plain.headphoneMode=false;plain.events=original;
    std::array<float,512> a{},b{};frame.listener.forward={1,0,0};double left=0,right=0;
    for(unsigned tick=0;tick<100;++tick){mixer->submit(frame);dry->submit(plain);mixer->render(a.data(),256);dry->render(b.data(),256);if(tick>50)for(unsigned n=0;n<256;++n){left+=a[2*n]*a[2*n];right+=a[2*n+1]*a[2*n+1];}}
    require(left>right*2&&mixer->activeVoices()==original.count,"Turned head did not hear original engine group on its world side");
    frame=plain;
    for(unsigned tick=0;tick<100;++tick){mixer->submit(frame);dry->submit(plain);mixer->render(a.data(),256);dry->render(b.data(),256);}
    for(unsigned n=0;n<a.size();++n)require(std::abs(a[n]-b[n])<1e-6f,"Disabling local spatial audio changed original stereo PCM");
    frame.events={};for(unsigned tick=0;tick<100;++tick){mixer->submit(frame);mixer->render(a.data(),256);}require(!mixer->activeVoices(),"Local engine loops survived missing requests");
    std::cout<<"PASS23craft engine groups and "<<poses<<" displayed poses;two/four/shared-root geometry,FX/unreferenced exclusion,invalid fallback,authored layer/gain/pitch preservation,head turn,stereo PCM restoration and loop termination;no live VR/AAudio claim\n";
    return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
