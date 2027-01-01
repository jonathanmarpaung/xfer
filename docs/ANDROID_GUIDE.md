# XFER Android Guide (v1.1.0)

XFER for Android lives in the monorepo under `apps/android/` and compiles the exact same C11 `libxfer` engine as Windows and Linux via Android NDK + CMake + JNI.

## Requirements

- **JDK 17**
- **Android SDK:** `compileSdk 35`, `targetSdk 35`, `minSdk 26` (Android 8.0–15)
- **Android NDK:** `27.2.12479018` (NDK r27)
- **CMake:** `3.22.1` (installed via Android SDK Manager)
- **Gradle:** `8.9` (or Android Studio Ladybug+)
- **ABIs:** `arm64-v8a`, `x86_64`

## Project Layout

```text
apps/android/
├── build.gradle.kts, settings.gradle.kts, gradle.properties
├── gradle/libs.versions.toml         # Pinned versions (AGP 8.7.3, Kotlin 2.0.21, Compose BOM 2024.12.01)
└── app/
    ├── build.gradle.kts              # NDK, CMake, signingConfigs, R8 minify/shrink
    ├── proguard-rules.pro            # Keeps dev.xfer.android.jni.** for JNI_OnLoad
    └── src/main/
        ├── AndroidManifest.xml       # Permissions, Share Sheet, exported=false service
        ├── cpp/
        │   ├── CMakeLists.txt        # add_subdirectory("../../../../../..") + 16 KB alignment
        │   ├── xfer_jni.h
        │   └── xfer_jni.c            # Procedural C11 JNI bridge
        └── java/dev/xfer/android/
            ├── XferApp.kt            # Manual dependency wiring
            ├── MainActivity.kt       # Single-Activity Compose UI, Share Sheet, FLAG_SECURE
            ├── jni/                  # XferNative.kt, XferCallbacks.kt (@Keep)
            ├── model/                # Immutable state & models
            ├── data/                 # SettingsStore.kt (Preferences DataStore; no passphrases)
            ├── net/                  # NetworkHelper.kt (ConnectivityManager + hotspot fallback)
            ├── storage/              # StorageManager.kt (SAF DocumentsContract + MediaStore)
            ├── service/              # XferTransferService.kt, LockManager.kt
            └── ui/                   # Theme, formatters, QR util/scanner, dialogs
```

## JNI Bridge Rules (`xfer_jni.c`)

- **Thread attachment:** `JNI_OnLoad` stores `JavaVM *` and creates a `pthread_key_t` destructor. Native worker pthreads attach **once** via `jniGetEnv()` and auto-detach on exit.
- **Method ID caching:** `SessionCallback.onEvent`, `SourceOpener.openFd`, and `VaultProgress.onProgress` are cached in `JNI_OnLoad` (never call `FindClass()` from background pthreads).
- **UTF-8 safety:** Strings cross JNI as raw `ByteArray` (`Charsets.UTF_8`) instead of JNI Modified UTF-8 so 4-byte characters (emoji) are preserved and passphrases can be wiped with `xferSecureZero()`.
- **Destruction order:** `sessionDestroy()` calls `xferSessionDestroy()` (joining all worker threads) **before** calling `DeleteGlobalRef()` and `free()`.
- **16 KB page alignment:** Linked with `-Wl,-z,max-page-size=16384` (required for Android 15) and `-Wl,--exclude-libs,ALL`.

## Building Locally

```bash
# 1. Fetch core C dependencies from repository root
./scripts/bootstrap_deps.sh --core-only

# 2. Build debug APK
cd apps/android
gradle :app:assembleDebug
```

*(Note: The source ZIP omits `gradle-wrapper.jar` to stay pure text. Use Android Studio, system `gradle`, or run `gradle wrapper` locally.)*

## Signed Releases in GitHub Actions

Push a version tag (e.g. `git tag v1.1.0 && git push origin v1.1.0`) to trigger `.github/workflows/release.yml`. To produce a signed release APK, configure these 4 repository secrets under **Settings → Secrets and variables → Actions**:

- `ANDROID_KEYSTORE_BASE64`
- `ANDROID_KEYSTORE_PASSWORD`
- `ANDROID_KEY_ALIAS`
- `ANDROID_KEY_PASSWORD`

If omitted, the workflow automatically publishes `xfer-<tag>-android-debug.apk`.
