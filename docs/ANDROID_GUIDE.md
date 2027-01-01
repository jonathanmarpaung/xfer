# XFER Android Guide (v1.1.0)

XFER for Android shares the exact same C11 `libxfer` engine and `RFC-001` wire protocol (v1.0) as Windows and Linux via Android NDK + JNI.

## Requirements

- **JDK 17**
- **Android SDK** (API 35 / Android 15) & **Android NDK r27** (`27.2.12479018`)
- **CMake 3.22.1+** & **Gradle 8.9** (or Android Studio Ladybug+)
- **Min SDK:** API 26 (Android 8.0) · **ABIs:** `arm64-v8a`, `x86_64`

## Building Locally

```bash
# 1. Fetch core C dependencies from repository root
./scripts/bootstrap_deps.sh --core-only

# 2. Build debug APK
cd apps/android
gradle :app:assembleDebug
```

*(Note: The source ZIP omits `gradle-wrapper.jar` to stay pure text; use Android Studio, system `gradle`, or `gradle wrapper` to generate it.)*

## Signed Releases in GitHub Actions

Push a version tag (e.g. `git tag v1.1.0 && git push origin v1.1.0`) to trigger `.github/workflows/release.yml`. To produce a signed Android release APK, set these 4 repository secrets:

- `ANDROID_KEYSTORE_BASE64`
- `ANDROID_KEYSTORE_PASSWORD`
- `ANDROID_KEY_ALIAS`
- `ANDROID_KEY_PASSWORD`

If omitted, the workflow automatically publishes `xfer-<tag>-android-debug.apk`.
