// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "capture_audio.hpp"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <android/log.h>
#include <android/native_window.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaMuxer.h>
#include <sys/statvfs.h>
#include <fcntl.h>
#include <unistd.h>
#include <chrono>
#include <string>
#include <thread>
#include <cstdio>

namespace rq {
class LiveCapture {
    AMediaCodec *codec = nullptr;
    AMediaMuxer *mux = nullptr;
    ANativeWindow *window = nullptr;
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLSurface target = EGL_NO_SURFACE;
    PFNEGLPRESENTATIONTIMEANDROIDPROC timestamp = nullptr;
    std::thread writer;
    std::atomic<bool> failed{false}, ending{false};
    bool started = false, muxing = false;
    int fd = -1, track = -1;
    FILE *wav = nullptr;
    unsigned hz = 0, bytes = 0;
    int64_t first = -1, lastSlot = -1, lastPts = -1;
    int submitted = 0, encoded = 0, gaps = 0;
    std::string path;
    bool high = false, storageLimit = false;
    GLuint frameBuffer = 0, attachments[2]{};
    int64_t nextCheck = 0;
    static bool spaceAvailable(int file) {
        struct statvfs disk{};
        return !fstatvfs(file,&disk) && uint64_t(disk.f_bavail)*disk.f_frsize >= 512000000ULL;
    }
    static int64_t slotAt(int64_t elapsed) {
        return (elapsed*60+250000000)/1000000000;
    }

    void drainAudio() {
        if (!wav) return;
        auto &a = captureAudio;
        unsigned r = a.read.load(), end = a.written.load();
        while (r != end) {
            unsigned offset = r % a.capacity;
            unsigned n = std::min(end-r, a.capacity-offset);
            if (fwrite(a.samples+offset,2,n,wav)!=n) failed = true;
            bytes += n*2;
            r += n;
        }
        a.read = r;
    }
    void drain() {
        int idle = 0;
        while (!failed) {
            drainAudio();
            AMediaCodecBufferInfo info{};
            auto index = AMediaCodec_dequeueOutputBuffer(codec,&info,10000);
            if (index == AMEDIACODEC_INFO_TRY_AGAIN_LATER) {
                if (ending && ++idle > 100) failed = true;
                continue;
            }
            idle = 0;
            if (index == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
                auto *fmt = AMediaCodec_getOutputFormat(codec);
                track = AMediaMuxer_addTrack(mux,fmt);
                AMediaFormat_delete(fmt);
                muxing = track >= 0 && AMediaMuxer_start(mux)==AMEDIA_OK;
                if (!muxing) failed = true;
            } else if (index >= 0) {
                if (info.size && !(info.flags & AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG)) {
                    size_t size = 0;
                    auto *data = AMediaCodec_getOutputBuffer(codec,index,&size);
                    if (!data || !muxing || AMediaMuxer_writeSampleData(mux,track,data,&info)!=AMEDIA_OK)
                        failed = true;
                    else {
                        if (lastPts >= 0 && info.presentationTimeUs-lastPts > 20000) ++gaps;
                        lastPts = info.presentationTimeUs;
                        if (++encoded == 1) firstWritten = true;
                    }
                }
                AMediaCodec_releaseOutputBuffer(codec,index,false);
                if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) break;
            } else if (index != AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) failed = true;
        }
        drainAudio();
    }
    bool setup(EGLConfig config) {
        timestamp = reinterpret_cast<PFNEGLPRESENTATIONTIMEANDROIDPROC>(eglGetProcAddress("eglPresentationTimeANDROID"));
        codec = AMediaCodec_createEncoderByType("video/avc");
        if (!codec || !timestamp) return false;
        auto *f = AMediaFormat_new();
        AMediaFormat_setString(f,"mime","video/avc");
        AMediaFormat_setInt32(f,"width",videoWidth());
        AMediaFormat_setInt32(f,"height",videoHeight());
        AMediaFormat_setInt32(f,"color-format",0x7f000789); // COLOR_FormatSurface
        AMediaFormat_setInt32(f,"bitrate",high ? 64000000 : 40000000);
        AMediaFormat_setInt32(f,"frame-rate",60);
        AMediaFormat_setInt32(f,"i-frame-interval",1);
        AMediaFormat_setInt32(f,"max-bframes",0);
        auto result = AMediaCodec_configure(codec,f,nullptr,nullptr,AMEDIACODEC_CONFIGURE_FLAG_ENCODE);
        AMediaFormat_delete(f);
        if (result!=AMEDIA_OK || AMediaCodec_createInputSurface(codec,&window)!=AMEDIA_OK) return false;
        target = eglCreateWindowSurface(display,config,window,nullptr);
        if (!target || AMediaCodec_start(codec)!=AMEDIA_OK) return false;
        started = true;
        mux = AMediaMuxer_new(fd,AMEDIAMUXER_OUTPUT_FORMAT_MPEG_4);
        if (!mux) return false;
        if (hz) {
            wav = fopen((path+".wav").c_str(),"wb");
            if (!wav || fseek(wav,44,SEEK_SET)) return false;
        }
        writer = std::thread(&LiveCapture::drain,this);
        return true;
    }
public:
    std::atomic<bool> firstWritten{false};
    bool saved = false;
    bool armed = false;
    int videoWidth() const { return high ? 2560 : 1920; }
    int videoHeight() const { return high ? 1440 : 1080; }
    bool due(int64_t now) const {
        return active() && (failed || first < 0 || slotAt(now-first) > lastSlot);
    }
    // Independent mono render target. Neither eye swapchain is modified.
    bool bindCamera() {
        if (!frameBuffer) {
            glGenFramebuffers(1,&frameBuffer);
            glBindFramebuffer(GL_FRAMEBUFFER,frameBuffer);
            glGenTextures(2,attachments);
            for (int i=0;i<2;++i) {
                glBindTexture(GL_TEXTURE_2D,attachments[i]);
                glTexStorage2D(GL_TEXTURE_2D,1,i ? GL_DEPTH_COMPONENT24 : GL_RGBA8,videoWidth(),videoHeight());
                glFramebufferTexture2D(GL_FRAMEBUFFER,i ? GL_DEPTH_ATTACHMENT : GL_COLOR_ATTACHMENT0,
                                       GL_TEXTURE_2D,attachments[i],0);
            }
            glBindTexture(GL_TEXTURE_2D,0);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE) {
                glBindFramebuffer(GL_FRAMEBUFFER,0);
                failed = true;
                return false;
            }
        } else glBindFramebuffer(GL_FRAMEBUFFER,frameBuffer);
        glViewport(0,0,videoWidth(),videoHeight());
        glScissor(0,0,videoWidth(),videoHeight());
        return true;
    }
    std::string report = "off";
    bool active() const { return writer.joinable(); }
    ~LiveCapture() { stop(); }
    bool start(EGLDisplay d, EGLConfig config, const std::string &directory, unsigned sampleRate, bool use1440 = false) {
        if (active()) return false;
        armed = false;
        firstWritten = false;
        saved = false;
        high = use1440;
        storageLimit = false;
        nextCheck = 0;
        report = "start failed";
        struct statvfs disk{};
        if (statvfs(directory.c_str(),&disk) || uint64_t(disk.f_bavail)*disk.f_frsize < 1200000000ULL) {
            report = "check folder / free 1.2 GB";
            return false;
        }
        path = directory+"/Race-"+std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count());
        fd = open((path+".mp4").c_str(),O_CREAT|O_EXCL|O_RDWR,0660);
        if (fd<0) return false;
        display = d;
        hz = sampleRate;
        failed = false;
        ending = false;
        first = lastSlot = lastPts = -1;
        bytes = submitted = encoded = gaps = 0;
        captureAudio.read = captureAudio.written.load();
        captureAudio.lost = false;
        if (!setup(config)) { failed = true; stop(); return false; }
        report = "recording";
        return true;
    }
    void frame(int64_t timeNs, int width, int height) {
        if (!active()) return;
        if (failed) { stop(); return; }
        // Reserve room for MP4 finalization and keep PCM within RIFF's size limit.
        if (timeNs >= nextCheck) {
            nextCheck = timeNs + 2000000000LL;
            if (!spaceAvailable(fd) || (wav && ftello(wav) >= 4200000000LL)) {
                storageLimit = true;
                stop();
                return;
            }
        }
        if (first<0) {
            first = timeNs;
            captureAudio.rate = hz;
        }
        // Nearest real display frame per 60 Hz interval. Preserve elapsed time
        // across missed intervals instead of copying or synthesising frames.
        int64_t slot = slotAt(timeNs-first);
        if (slot<=lastSlot) return;
        lastSlot = slot;
        auto ctx = eglGetCurrentContext();
        auto prev = eglGetCurrentSurface(EGL_DRAW);
        GLint source;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING,&source);
        if (!eglMakeCurrent(display,target,target,ctx)) { failed = true; return; }
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);
        GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
        glDisable(GL_SCISSOR_TEST);
        int w = std::min(width,height*16/9), h = w*9/16;
        int x = (width-w)/2, y = (height-h)/2;
        glBlitFramebuffer(x,y,x+w,y+h,0,0,videoWidth(),videoHeight(),GL_COLOR_BUFFER_BIT,GL_LINEAR);
        if (scissor) glEnable(GL_SCISSOR_TEST);
        glBindFramebuffer(GL_FRAMEBUFFER,source);
        if (!timestamp(display,target,slot*1000000000/60) || !eglSwapBuffers(display,target)) failed = true;
        else ++submitted;
        if (!eglMakeCurrent(display,prev,prev,ctx)) failed = true;
    }
    void stop() {
        if (fd<0) return;
        captureAudio.rate = 0;
        if (active()) {
            ending = true;
            if (AMediaCodec_signalEndOfInputStream(codec)!=AMEDIA_OK) failed = true;
            writer.join();
        }
        if (muxing && AMediaMuxer_stop(mux)!=AMEDIA_OK) failed = true;
        if (mux) AMediaMuxer_delete(mux);
        if (frameBuffer) {
            glDeleteFramebuffers(1,&frameBuffer);
            glDeleteTextures(2,attachments);
            frameBuffer = 0;
        }
        if (target) eglDestroySurface(display,target);
        if (window) ANativeWindow_release(window);
        if (started) AMediaCodec_stop(codec);
        if (codec) AMediaCodec_delete(codec);
        if (wav) {
            uint32_t header[] = {0x46464952,bytes+36,0x45564157,0x20746d66,16,0x20001,hz,hz*4,
                                 0x100004,0x61746164,bytes};
            rewind(wav);
            if (fwrite(header,1,44,wav)!=44) failed = true;
            if (fclose(wav)) failed = true;
        }
        if (close(fd)) failed = true;
        saved = encoded > 0 && !failed;
        if (!encoded) { unlink((path+".mp4").c_str()); if(wav) unlink((path+".wav").c_str()); }
        report = failed || !encoded ? "failed" : std::to_string(encoded)+" frames, "+
            std::to_string(lastSlot+1-encoded)+" missed";
        if (storageLimit) report += " / storage limit";
        if (captureAudio.lost || !bytes) report += " / check audio";
        __android_log_print(ANDROID_LOG_INFO,"RacerQuest","CAPTURE %s %s submitted=%d gaps=%d audioBytes=%u",
                            path.c_str(),report.c_str(),submitted,gaps,bytes);
        fd=-1; codec=nullptr; mux=nullptr; window=nullptr; target=EGL_NO_SURFACE;
        started=muxing=false; wav=nullptr;
    }
};
}
