#include "Platform/Android/AndroidApp.h"

#include <android_native_app_glue.h>

extern "C" void android_main(android_app* app) {
    EnginePreview::Platform::Android::RunAndroidApp(app);
}
