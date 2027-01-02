pluginManagement {
  val flutterSdkPath = run {
    val properties = java.util.Properties()
    file("local.properties").takeIf { it.exists() }?.inputStream()?.use { properties.load(it) }
    val fromProps = properties.getProperty("flutter.sdk")
    fromProps ?: System.getenv("FLUTTER_ROOT") ?: error("flutter.sdk not set in local.properties and FLUTTER_ROOT is unset")
  }
  includeBuild("$flutterSdkPath/packages/flutter_tools/gradle")
  repositories { google(); mavenCentral(); gradlePluginPortal() }
}
plugins {
  id("dev.flutter.flutter-plugin-loader") version "1.0.0"
  id("com.android.application") version "8.7.3" apply false
  id("org.jetbrains.kotlin.android") version "2.0.21" apply false
}
include(":app")
