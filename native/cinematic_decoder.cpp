// SPDX-License-Identifier: AGPL-3.0-or-later
#include "cinematic_decoder.hpp"
namespace rq {
CinematicDecoder::CinematicDecoder(const std::string &path)
    :stream(path),video(stream.info().width,stream.info().height){}
bool CinematicDecoder::next(CinematicDecodedFrame &output){
    CinematicFrame source;
    if(!stream.next(source))return false;
    CinematicDecodedFrame frame;
    frame.index=source.index;
    frame.timeMicroseconds=uint64_t(frame.index)*info().frameMicroseconds;
    for(const auto &packet:source.packets){
        if(packet.kind==CinematicPacket::Kind::Video)frame.picture=video.decode(packet.data);
        else{
            auto pcm=decodeCinematicAudio(packet.data);
            // The first Wave packet prebuffers roughly 50 movie frames. Later
            // packets append PCM starting at sample zero, as in the SMUSH demuxer;
            // their enclosing FRME is arrival, not an audio presentation offset.
            CinematicAudioBlock block{nextAudioSample,std::move(pcm)};
            nextAudioSample+=block.pcm.frames();
            frame.audio.push_back(std::move(block));
        }
    }
    output=std::move(frame);
    return true;
}
}
