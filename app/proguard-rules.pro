# Engine Preview ships no Java/Kotlin code (the manifest sets
# android:hasCode="false"), so R8 has nothing to keep. This file exists so the
# release build type has a stable, documented configuration.
-keep class android.app.NativeActivity { *; }
