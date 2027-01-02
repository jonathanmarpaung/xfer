import org.jetbrains.kotlin.gradle.dsl.JvmTarget
plugins {
  id("com.android.application")
  id("org.jetbrains.kotlin.android")
  id("dev.flutter.flutter-gradle-plugin")
}
android {
  namespace = "dev.xfer.android"
  compileSdk = 35
  ndkVersion = "27.2.12479018"
  defaultConfig {
    applicationId = "dev.xfer.android"
    minSdk = 26; targetSdk = 35; versionCode = 3; versionName = "2.0.0"
    resourceConfigurations += listOf("en")
    externalNativeBuild {
      cmake {
        arguments += listOf(
          "-DXFER_BUILD_SHARED=OFF", "-DXFER_BUILD_CLI=OFF", "-DXFER_BUILD_GUI=OFF",
          "-DXFER_BUILD_BENCH=OFF", "-DXFER_BUILD_TESTS=OFF", "-DXFER_BUILD_FUZZERS=OFF",
          "-DXFER_ENABLE_INSTALL=OFF", "-DXFER_AUTO_SUBMODULE=OFF"
        )
      }
    }
  }
  signingConfigs {
    val ksPath = System.getenv("ANDROID_KEYSTORE_PATH")
    if (!ksPath.isNullOrBlank()) {
      create("release") {
        storeFile = file(ksPath)
        storePassword = System.getenv("ANDROID_KEYSTORE_PASSWORD")
        keyAlias = System.getenv("ANDROID_KEY_ALIAS")
        keyPassword = System.getenv("ANDROID_KEY_PASSWORD")
      }
    }
  }
  buildTypes {
    release {
      isMinifyEnabled = true; isShrinkResources = true
      ndk { debugSymbolLevel = "NONE" }
      proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"), "proguard-rules.pro")
      signingConfig = signingConfigs.findByName("release") ?: signingConfigs.getByName("debug")
    }
  }
  compileOptions { sourceCompatibility = JavaVersion.VERSION_17; targetCompatibility = JavaVersion.VERSION_17 }
  externalNativeBuild { cmake { path = file("src/main/cpp/CMakeLists.txt"); version = "3.22.1" } }
  packaging { jniLibs { useLegacyPackaging = false } }
}
kotlin { compilerOptions { jvmTarget.set(JvmTarget.JVM_17) } }
flutter { source = "../.." }
dependencies {
  implementation("androidx.core:core-ktx:1.15.0")
  implementation("androidx.activity:activity-ktx:1.9.3")
  implementation("androidx.lifecycle:lifecycle-runtime-ktx:2.8.7")
  implementation("androidx.lifecycle:lifecycle-service:2.8.7")
  implementation("org.jetbrains.kotlinx:kotlinx-coroutines-android:1.9.0")
  implementation("androidx.datastore:datastore-preferences:1.1.1")
  implementation("androidx.camera:camera-core:1.4.1")
  implementation("androidx.camera:camera-camera2:1.4.1")
  implementation("androidx.camera:camera-lifecycle:1.4.1")
  implementation("androidx.camera:camera-view:1.4.1")
  implementation("com.google.zxing:core:3.5.3")
}
