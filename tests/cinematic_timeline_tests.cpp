// SPDX-License-Identifier: AGPL-3.0-or-later
#include "cinematic_decoder.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool ok){if(!ok)throw std::runtime_error("Cinematic timeline check failed");}
int main(int argc,char **argv){
    try{
        check(argc==2);
        rq::CinematicDecoder decoder(argv[1]);
        rq::CinematicDecodedFrame frame;
        uint32_t frames=0,held=0,audioPackets=0;
        uint64_t nextSample=0,firstAudio=0,totalAudio=0;
        unsigned firstAudioContainerFrame=0;
        bool picture=false;
        while(decoder.next(frame)){
            check(frame.index==frames++);
            check(frame.timeMicroseconds==uint64_t(frame.index)*decoder.info().frameMicroseconds);
            if(frame.picture.empty()){
                check(picture);++held;
            }else{
                check(frame.picture.size()==size_t(decoder.info().width)*decoder.info().height);
                picture=true;
            }
            for(const auto &audio:frame.audio){
                if(!audioPackets){
                    firstAudio=audio.startSample;
                    firstAudioContainerFrame=frame.index;
                    check(firstAudio==0);
                }
                else check(audio.startSample==nextSample);
                check(audio.pcm.channels==decoder.info().channels);
                nextSample=audio.startSample+audio.pcm.frames();
                totalAudio+=audio.pcm.frames();++audioPackets;
            }
        }
        check(frames==decoder.info().frames && held>0 && audioPackets>1);
        const uint64_t audioEnd=nextSample*1000000/decoder.info().sampleRate;
        check(audioEnd<=decoder.durationMicroseconds());
        check(!decoder.next(frame));
        std::cout<<"PASS frames="<<frames<<" held_pictures="<<held<<" audio_packets="<<audioPackets
                 <<" first_audio_sample="<<firstAudio<<" total_audio_frames="<<totalAudio
                 <<" first_audio_container_frame="<<firstAudioContainerFrame
                 <<" duration_us="<<decoder.durationMicroseconds()
                 <<" audio_tail_past_video_us="<<(audioEnd>decoder.durationMicroseconds()?
                                                  audioEnd-decoder.durationMicroseconds():0)<<"\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<"\n";return 1;}
}
