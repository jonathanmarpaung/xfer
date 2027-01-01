#ifndef XFER_EXPORT_H
#define XFER_EXPORT_H
#ifdef __cplusplus
  #define XFER_C_BEGIN extern "C" {
  #define XFER_C_END }
#else
  #define XFER_C_BEGIN
  #define XFER_C_END
#endif
#if defined(XFER_STATIC)
  #define XFER_API
  #define XFER_LOCAL
#elif defined(_WIN32) || defined(__CYGWIN__)
  #if defined(XFER_BUILDING_LIB)
    #define XFER_API __declspec(dllexport)
  #else
    #define XFER_API __declspec(dllimport)
  #endif
  #define XFER_LOCAL
#elif defined(__GNUC__) || defined(__clang__)
  #define XFER_API __attribute__((visibility("default")))
  #define XFER_LOCAL __attribute__((visibility("hidden")))
#else
  #define XFER_API
  #define XFER_LOCAL
#endif
#endif
