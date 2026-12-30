# SkyNox keeps the JNI entry points and the native-callback bridge reachable.
-keep class com.rocksky.skynox.bridge.SkyNoxBridge { *; }
-keep class com.rocksky.skynox.bridge.** { *; }
-keep class com.rocksky.skynox.launcher.GameHostActivity { *; }
-keep class com.rocksky.skynox.launcher.MainActivity { *; }
-keepclasseswithmembernames class * { native <methods>; }

# ImGui/JSON interop happens through these; keep their names stable.
-keepattributes Signature, *Annotation*, SourceFile, LineNumberTable
