// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <android_native_app_glue.h>
namespace rq {
// NativeActivity's UI thread waits for glue acknowledgements of pause/stop/
// destroy. Keep processing them after an exception has destroyed App.
inline void finishNativeActivityAfterFailure(android_app *app,
        void (*finish)(ANativeActivity *)=ANativeActivity_finish) {
    app->userData=nullptr;app->onAppCmd=nullptr;app->onInputEvent=nullptr;
    finish(app->activity);
    while(!app->destroyRequested) {
        int events=0;android_poll_source *source=nullptr;
        const int id=ALooper_pollOnce(-1,nullptr,&events,reinterpret_cast<void **>(&source));
        if(id==ALOOPER_POLL_ERROR)break;
        if(id>=0&&source)source->process(app,source);
    }
}
} // namespace rq
