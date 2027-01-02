# XFER Android Guide (Flutter + Thin Kotlin + JNI)

XFER for Android lives under `apps/android/` as a Material 3 Flutter app backed by a thin Kotlin `ForegroundService` (`dataSync`) and the C11 `xfer_jni.c` bridge compiling `libxfer` via NDK r27 + CMake (7 levels up to root `CMakeLists.txt`). Zero third-party `pub.dev` runtime plugins are used.

## Requirements

- **Flutter SDK:** `>= 3.27.0` (Dart `>= 3.4.0`). CI pins **`3.29.3`** to match Gradle `8.9` / AGP `8.7.3` (newer Flutter 3.47+ releases require Gradle 9.x).
- **JDK:** 17 (Temurin)
- **Android SDK:** `compileSdk 35`, `targetSdk 35`, `minSdk 26`
- **Android NDK:** `27.2.12479018`, **CMake:** `3.22.1`

## Building Locally

```bash
./scripts/bootstrap_deps.sh --core-only
cd apps/android
flutter pub get
flutter analyze --no-fatal-infos
flutter build apk --debug
```

## Signed Releases in GitHub Actions

Set `ANDROID_KEYSTORE_BASE64`, `ANDROID_KEYSTORE_PASSWORD`, `ANDROID_KEY_ALIAS`, and `ANDROID_KEY_PASSWORD` in repository secrets; otherwise `release.yml` automatically publishes a debug APK.
