#ifndef XFER_ANDROID_JNI_H
#define XFER_ANDROID_JNI_H

#include <jni.h>
#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <xfer/xfer.h>

typedef struct {
  XferSession *sess;
  jobject cb_ref;
  jobject opener_ref;
  XferSourceProvider provider;
} XferJniSession;

typedef struct {
  XferDiscovery *disc;
} XferJniDiscovery;

typedef struct {
  jobject cb_ref;
} XferJniVaultCtx;

#endif /* XFER_ANDROID_JNI_H */
