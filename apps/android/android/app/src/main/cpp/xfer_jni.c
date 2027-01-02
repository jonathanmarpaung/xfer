#include "xfer_jni.h"

#include <android/log.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define XFER_JNI_TAG "XFER-JNI"
#define XFER_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, XFER_JNI_TAG, __VA_ARGS__)

static JavaVM *g_jvm = NULL;
static pthread_key_t g_env_key;
static bool g_key_created = false;

static jmethodID g_mid_on_event = NULL;
static jmethodID g_mid_open_fd = NULL;
static jmethodID g_mid_on_vault_progress = NULL;

static void jniThreadExit(void *env_ptr) {
  (void)env_ptr;
  if (g_jvm != NULL) {
    (void)(*g_jvm)->DetachCurrentThread(g_jvm);
  }
}

static JNIEnv *jniGetEnv(void) {
  JNIEnv *env = NULL;
  jint rc;
  if (g_jvm == NULL) {
    return NULL;
  }
  rc = (*g_jvm)->GetEnv(g_jvm, (void **)&env, JNI_VERSION_1_6);
  if (rc == JNI_OK) {
    return env;
  }
  if (rc == JNI_EDETACHED) {
    if ((*g_jvm)->AttachCurrentThread(g_jvm, &env, NULL) != JNI_OK) {
      return NULL;
    }
    if (g_key_created) {
      (void)pthread_setspecific(g_env_key, env);
    }
    return env;
  }
  return NULL;
}

static void jniClearExc(JNIEnv *env) {
  if (env != NULL && (*env)->ExceptionCheck(env)) {
    (*env)->ExceptionDescribe(env);
    (*env)->ExceptionClear(env);
  }
}

static char *jniDupUtf8(JNIEnv *env, jbyteArray arr, size_t *out_len) {
  jsize n;
  char *buf;
  size_t i;
  if (out_len != NULL) {
    *out_len = 0u;
  }
  if (arr == NULL) {
    return NULL;
  }
  n = (*env)->GetArrayLength(env, arr);
  if (n < 0) {
    return NULL;
  }
  buf = (char *)malloc((size_t)n + 1u);
  if (buf == NULL) {
    return NULL;
  }
  if (n > 0) {
    (*env)->GetByteArrayRegion(env, arr, 0, n, (jbyte *)buf);
  }
  buf[n] = '\0';
  for (i = 0u; i < (size_t)n; ++i) {
    if (buf[i] == '\0') {
      xferSecureZero(buf, (size_t)n);
      free(buf);
      return NULL;
    }
  }
  if (out_len != NULL) {
    *out_len = (size_t)n;
  }
  return buf;
}

static uint8_t *jniDupBytes(JNIEnv *env, jbyteArray arr, size_t *out_len) {
  jsize n;
  uint8_t *buf;
  if (out_len != NULL) {
    *out_len = 0u;
  }
  if (arr == NULL) {
    return NULL;
  }
  n = (*env)->GetArrayLength(env, arr);
  if (n <= 0) {
    return NULL;
  }
  buf = (uint8_t *)malloc((size_t)n);
  if (buf == NULL) {
    return NULL;
  }
  (*env)->GetByteArrayRegion(env, arr, 0, n, (jbyte *)buf);
  if (out_len != NULL) {
    *out_len = (size_t)n;
  }
  return buf;
}

static jbyteArray jniNewByteArray(JNIEnv *env, const uint8_t *data, size_t len) {
  jbyteArray out = (*env)->NewByteArray(env, (jsize)len);
  if (out != NULL && len > 0u) {
    (*env)->SetByteArrayRegion(env, out, 0, (jsize)len, (const jbyte *)data);
  }
  return out;
}

static void jniSessionEventCb(const XferEvent *ev, void *ud) {
  XferJniSession *wrap = (XferJniSession *)ud;
  JNIEnv *env;
  jbyteArray jpath;
  jbyteArray jsas;
  if (wrap == NULL || wrap->cb_ref == NULL || ev == NULL || g_mid_on_event == NULL) {
    return;
  }
  env = jniGetEnv();
  if (env == NULL) {
    return;
  }
  if ((*env)->PushLocalFrame(env, 8) != JNI_OK) {
    jniClearExc(env);
    return;
  }
  jpath = jniNewByteArray(env, (const uint8_t *)ev->path_utf8, strlen(ev->path_utf8));
  jsas = jniNewByteArray(env, (const uint8_t *)ev->sas_code, strlen(ev->sas_code));
  (*env)->CallVoidMethod(env, wrap->cb_ref, g_mid_on_event, (jint)ev->type, (jint)ev->state,
                         (jint)ev->status, (jint)ev->file_id, jpath, jsas);
  jniClearExc(env);
  (*env)->PopLocalFrame(env, NULL);
}

static XferStatus jniOpenFdCb(void *ud, size_t entry_index, int *out_fd) {
  XferJniSession *wrap = (XferJniSession *)ud;
  JNIEnv *env;
  jint fd;
  if (wrap == NULL || wrap->opener_ref == NULL || out_fd == NULL || g_mid_open_fd == NULL) {
    return XFER_ERR_INVALID_ARG;
  }
  env = jniGetEnv();
  if (env == NULL) {
    return XFER_ERR_SYS_INTERNAL;
  }
  fd = (*env)->CallIntMethod(env, wrap->opener_ref, g_mid_open_fd, (jint)entry_index);
  if ((*env)->ExceptionCheck(env)) {
    jniClearExc(env);
    return XFER_ERR_IO_OPEN;
  }
  if (fd < 0) {
    return XFER_ERR_IO_OPEN;
  }
  *out_fd = (int)fd;
  return XFER_OK;
}

static void jniVaultProgressCb(uint32_t fd, uint32_t ft, uint64_t bd, uint64_t bt, void *ud) {
  XferJniVaultCtx *ctx = (XferJniVaultCtx *)ud;
  JNIEnv *env;
  if (ctx == NULL || ctx->cb_ref == NULL || g_mid_on_vault_progress == NULL) {
    return;
  }
  env = jniGetEnv();
  if (env == NULL) {
    return;
  }
  (*env)->CallVoidMethod(env, ctx->cb_ref, g_mid_on_vault_progress, (jint)fd, (jint)ft, (jlong)bd,
                         (jlong)bt);
  jniClearExc(env);
}

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *vm, void *reserved) {
  JNIEnv *env = NULL;
  jclass cls_cb;
  jclass cls_op;
  jclass cls_vp;
  (void)reserved;
  g_jvm = vm;
  if ((*vm)->GetEnv(vm, (void **)&env, JNI_VERSION_1_6) != JNI_OK || env == NULL) {
    return JNI_ERR;
  }
  if (pthread_key_create(&g_env_key, jniThreadExit) == 0) {
    g_key_created = true;
  }
  cls_cb = (*env)->FindClass(env, "dev/xfer/android/jni/SessionCallback");
  cls_op = (*env)->FindClass(env, "dev/xfer/android/jni/SourceOpener");
  cls_vp = (*env)->FindClass(env, "dev/xfer/android/jni/VaultProgress");
  if (cls_cb == NULL || cls_op == NULL || cls_vp == NULL) {
    XFER_LOGE("Failed to locate callback interfaces");
    jniClearExc(env);
    return JNI_ERR;
  }
  g_mid_on_event = (*env)->GetMethodID(env, cls_cb, "onEvent", "(IIII[B[B)V");
  g_mid_open_fd = (*env)->GetMethodID(env, cls_op, "openFd", "(I)I");
  g_mid_on_vault_progress = (*env)->GetMethodID(env, cls_vp, "onProgress", "(IIJJ)V");
  (*env)->DeleteLocalRef(env, cls_cb);
  (*env)->DeleteLocalRef(env, cls_op);
  (*env)->DeleteLocalRef(env, cls_vp);
  if (g_mid_on_event == NULL || g_mid_open_fd == NULL || g_mid_on_vault_progress == NULL) {
    XFER_LOGE("Failed to cache callback method IDs");
    jniClearExc(env);
    return JNI_ERR;
  }
  return JNI_VERSION_1_6;
}

JNIEXPORT void JNICALL JNI_OnUnload(JavaVM *vm, void *reserved) {
  (void)vm;
  (void)reserved;
  if (g_key_created) {
    (void)pthread_key_delete(g_env_key);
    g_key_created = false;
  }
  g_jvm = NULL;
}

JNIEXPORT jstring JNICALL Java_dev_xfer_android_jni_XferNative_getVersion(JNIEnv *env,
                                                                          jobject thiz) {
  char buf[32];
  uint32_t mj = 0u, mn = 0u, pt = 0u;
  (void)thiz;
  xferVersionGet(&mj, &mn, &pt);
  (void)snprintf(buf, sizeof(buf), "%u.%u.%u", mj, mn, pt);
  return (*env)->NewStringUTF(env, buf);
}

JNIEXPORT jstring JNICALL Java_dev_xfer_android_jni_XferNative_statusString(JNIEnv *env,
                                                                            jobject thiz,
                                                                            jint code) {
  (void)thiz;
  return (*env)->NewStringUTF(env, xferStatusString((XferStatus)code));
}

JNIEXPORT jstring JNICALL Java_dev_xfer_android_jni_XferNative_statusHint(JNIEnv *env, jobject thiz,
                                                                          jint code) {
  (void)thiz;
  return (*env)->NewStringUTF(env, xferStatusHint((XferStatus)code));
}

JNIEXPORT jbyteArray JNICALL Java_dev_xfer_android_jni_XferNative_uriEncode(
  JNIEnv *env, jobject thiz, jbyteArray jhost, jint port, jbyteArray jpk, jbyteArray jpsk,
  jbyteArray jname) {
  char *host = NULL, *name = NULL;
  uint8_t *pk = NULL, *psk = NULL;
  size_t pk_l = 0u, psk_l = 0u, out_l = 0u;
  char uri[513];
  jbyteArray res = NULL;
  (void)thiz;
  host = jniDupUtf8(env, jhost, NULL);
  name = jniDupUtf8(env, jname, NULL);
  pk = jniDupBytes(env, jpk, &pk_l);
  psk = jniDupBytes(env, jpsk, &psk_l);
  if (host != NULL && pk != NULL && psk != NULL && pk_l == 32u && psk_l == 16u && port > 0 &&
      port <= 65535 &&
      xferUriEncode(uri, sizeof(uri), &out_l, host, (uint16_t)port, pk, psk, name) == XFER_OK) {
    res = jniNewByteArray(env, (const uint8_t *)uri, out_l);
  }
  xferSecureZero(uri, sizeof(uri));
  free(host);
  free(name);
  free(pk);
  if (psk != NULL) {
    xferSecureZero(psk, psk_l);
    free(psk);
  }
  return res;
}

static void hexEncode(char *out, const uint8_t *in, size_t len) {
  static const char k_hex[] = "0123456789abcdef";
  size_t i;
  for (i = 0u; i < len; ++i) {
    out[i * 2u] = k_hex[(in[i] >> 4) & 0xFu];
    out[i * 2u + 1u] = k_hex[in[i] & 0xFu];
  }
  out[len * 2u] = '\0';
}

JNIEXPORT jbyteArray JNICALL Java_dev_xfer_android_jni_XferNative_uriDecode(JNIEnv *env,
                                                                            jobject thiz,
                                                                            jbyteArray juri) {
  char *uri = jniDupUtf8(env, juri, NULL);
  XferUriInfo info;
  char out[512], pkh[65], pskh[33];
  int n;
  jbyteArray res = NULL;
  (void)thiz;
  if (uri != NULL && xferUriDecode(&info, uri) == XFER_OK) {
    hexEncode(pkh, info.pubkey, 32u);
    hexEncode(pskh, info.qr_psk, 16u);
    n = snprintf(out, sizeof(out), "%s\t%u\t%s\t%s\t%s", info.host, (unsigned)info.port, pkh, pskh,
                 info.device_name);
    if (n > 0 && (size_t)n < sizeof(out)) {
      res = jniNewByteArray(env, (const uint8_t *)out, (size_t)n);
    }
  }
  xferSecureZero(out, sizeof(out));
  xferSecureZero(pskh, sizeof(pskh));
  xferSecureZero(&info, sizeof(info));
  free(uri);
  return res;
}

/* Discovery */
JNIEXPORT jlong JNICALL Java_dev_xfer_android_jni_XferNative_discoveryCreate(JNIEnv *env,
                                                                             jobject thiz,
                                                                             jint udp_port,
                                                                             jbyteArray jname) {
  XferDiscoveryConfig cfg;
  XferJniDiscovery *w = NULL;
  char *name = jniDupUtf8(env, jname, NULL);
  (void)thiz;
  xferDiscoveryConfigInit(&cfg);
  cfg.udp_port = (udp_port > 0 && udp_port <= 65535) ? (uint16_t)udp_port : XFER_DEFAULT_UDP_PORT;
  cfg.device_name = (name != NULL && name[0] != '\0') ? name : "Android-Device";
  w = (XferJniDiscovery *)calloc(1u, sizeof(*w));
  if (w != NULL) {
    if (xferDiscoveryCreate(&w->disc, &cfg) != XFER_OK) {
      free(w);
      w = NULL;
    }
  }
  free(name);
  return (jlong)(intptr_t)w;
}

JNIEXPORT jint JNICALL Java_dev_xfer_android_jni_XferNative_discoveryStart(JNIEnv *e, jobject t,
                                                                           jlong h) {
  XferJniDiscovery *w = (XferJniDiscovery *)(intptr_t)h;
  (void)e;
  (void)t;
  return w ? (jint)xferDiscoveryStart(w->disc) : (jint)XFER_ERR_INVALID_ARG;
}
JNIEXPORT jint JNICALL Java_dev_xfer_android_jni_XferNative_discoveryStop(JNIEnv *e, jobject t,
                                                                          jlong h) {
  XferJniDiscovery *w = (XferJniDiscovery *)(intptr_t)h;
  (void)e;
  (void)t;
  return w ? (jint)xferDiscoveryStop(w->disc) : (jint)XFER_ERR_INVALID_ARG;
}
JNIEXPORT jint JNICALL Java_dev_xfer_android_jni_XferNative_discoveryProbeNow(JNIEnv *e, jobject t,
                                                                              jlong h) {
  XferJniDiscovery *w = (XferJniDiscovery *)(intptr_t)h;
  (void)e;
  (void)t;
  return w ? (jint)xferDiscoveryProbeNow(w->disc) : (jint)XFER_ERR_INVALID_ARG;
}
JNIEXPORT jint JNICALL Java_dev_xfer_android_jni_XferNative_discoverySetAnnounce(
  JNIEnv *env, jobject t, jlong h, jboolean en, jint tcp_port, jbyteArray jname) {
  XferJniDiscovery *w = (XferJniDiscovery *)(intptr_t)h;
  char *name;
  jint rc;
  (void)t;
  if (w == NULL) {
    return (jint)XFER_ERR_INVALID_ARG;
  }
  name = jniDupUtf8(env, jname, NULL);
  rc = (jint)xferDiscoverySetAnnounce(w->disc, en != JNI_FALSE, (uint16_t)tcp_port, name);
  free(name);
  return rc;
}
JNIEXPORT void JNICALL Java_dev_xfer_android_jni_XferNative_discoveryDestroy(JNIEnv *e, jobject t,
                                                                             jlong h) {
  XferJniDiscovery *w = (XferJniDiscovery *)(intptr_t)h;
  (void)e;
  (void)t;
  if (w != NULL) {
    xferDiscoveryDestroy(w->disc);
    free(w);
  }
}

JNIEXPORT jobjectArray JNICALL Java_dev_xfer_android_jni_XferNative_discoverySnapshot(JNIEnv *env,
                                                                                      jobject t,
                                                                                      jlong h) {
  XferJniDiscovery *w = (XferJniDiscovery *)(intptr_t)h;
  XferPeerInfo peers[64];
  size_t cnt = 0u, i, k;
  uint64_t dropped = 0u;
  jclass cls_ba;
  jobjectArray out;
  (void)t;
  if (w == NULL || xferDiscoverySnapshot(w->disc, peers, 64u, &cnt, &dropped) != XFER_OK) {
    return NULL;
  }
  cls_ba = (*env)->FindClass(env, "[B");
  if (cls_ba == NULL) {
    jniClearExc(env);
    return NULL;
  }
  out = (*env)->NewObjectArray(env, (jsize)cnt, cls_ba, NULL);
  (*env)->DeleteLocalRef(env, cls_ba);
  if (out == NULL) {
    return NULL;
  }
  for (i = 0u; i < cnt; ++i) {
    char nm[129], line[320];
    int n;
    jbyteArray ba;
    for (k = 0u; k < 128u && peers[i].device_name[k] != '\0'; ++k) {
      char c = peers[i].device_name[k];
      nm[k] = (c == '\t' || c == '\n' || c == '\r') ? ' ' : c;
    }
    nm[k] = '\0';
    n = snprintf(line, sizeof(line), "%llu\t%s\t%u\t%u\t%u\t%s",
                 (unsigned long long)peers[i].instance_id, peers[i].ip_str,
                 (unsigned)peers[i].tcp_port, (unsigned)peers[i].os_kind, (unsigned)peers[i].flags,
                 nm);
    if (n > 0 && (size_t)n < sizeof(line)) {
      ba = jniNewByteArray(env, (const uint8_t *)line, (size_t)n);
      (*env)->SetObjectArrayElement(env, out, (jsize)i, ba);
      (*env)->DeleteLocalRef(env, ba);
    }
  }
  return out;
}

/* Session */
JNIEXPORT jlong JNICALL Java_dev_xfer_android_jni_XferNative_sessionCreateSender(
  JNIEnv *env, jobject thiz, jbyteArray jhost, jint port, jbyteArray jname, jobjectArray jrel_paths,
  jlongArray jsizes, jlongArray jmtimes, jbooleanArray jis_dirs, jintArray jcfg, jlong rate_bps,
  jbyteArray jpk, jbyteArray jpsk, jbyteArray jpass, jobject jopener, jobject jcb) {
  XferJniSession *w = NULL;
  XferConfig cfg;
  XferSourceEntry *entries = NULL;
  char **paths = NULL;
  char *host = NULL, *name = NULL;
  uint8_t *pk = NULL, *psk = NULL, *pass = NULL;
  size_t pk_l = 0u, psk_l = 0u, pass_l = 0u, i, cnt = 0u;
  jint cvals[10] = {0};
  jlong *sizes = NULL, *mtimes = NULL;
  jboolean *dirs = NULL;
  (void)thiz;

  if (jhost == NULL || jrel_paths == NULL || jsizes == NULL || jmtimes == NULL ||
      jis_dirs == NULL || jcfg == NULL || jopener == NULL) {
    return 0;
  }
  if ((*env)->GetArrayLength(env, jcfg) < 10) {
    return 0;
  }
  (*env)->GetIntArrayRegion(env, jcfg, 0, 10, cvals);
  {
    jsize n = (*env)->GetArrayLength(env, jrel_paths);
    if (n <= 0 || (*env)->GetArrayLength(env, jsizes) != n ||
        (*env)->GetArrayLength(env, jmtimes) != n || (*env)->GetArrayLength(env, jis_dirs) != n) {
      return 0;
    }
    cnt = (size_t)n;
  }

  w = (XferJniSession *)calloc(1u, sizeof(*w));
  entries = (XferSourceEntry *)calloc(cnt, sizeof(XferSourceEntry));
  paths = (char **)calloc(cnt, sizeof(char *));
  host = jniDupUtf8(env, jhost, NULL);
  name = jniDupUtf8(env, jname, NULL);
  pk = jniDupBytes(env, jpk, &pk_l);
  psk = jniDupBytes(env, jpsk, &psk_l);
  pass = jniDupBytes(env, jpass, &pass_l);
  sizes = (*env)->GetLongArrayElements(env, jsizes, NULL);
  mtimes = (*env)->GetLongArrayElements(env, jmtimes, NULL);
  dirs = (*env)->GetBooleanArrayElements(env, jis_dirs, NULL);
  if (w == NULL || entries == NULL || paths == NULL || host == NULL || sizes == NULL ||
      mtimes == NULL || dirs == NULL) {
    goto fail;
  }

  for (i = 0u; i < cnt; ++i) {
    jbyteArray el = (jbyteArray)(*env)->GetObjectArrayElement(env, jrel_paths, (jsize)i);
    paths[i] = jniDupUtf8(env, el, NULL);
    (*env)->DeleteLocalRef(env, el);
    if (paths[i] == NULL) {
      goto fail;
    }
    entries[i].rel_path = paths[i];
    entries[i].file_size = (sizes[i] > 0) ? (uint64_t)sizes[i] : 0u;
    entries[i].mtime_ns = (int64_t)mtimes[i];
    entries[i].mode_flags = (dirs[i] != JNI_FALSE) ? 0755u : 0644u;
    entries[i].is_dir = (dirs[i] != JNI_FALSE);
  }

  w->opener_ref = (*env)->NewGlobalRef(env, jopener);
  w->cb_ref = (jcb != NULL) ? (*env)->NewGlobalRef(env, jcb) : NULL;
  if (w->opener_ref == NULL) {
    goto fail;
  }

  w->provider.struct_size = sizeof(XferSourceProvider);
  w->provider.entries = entries;
  w->provider.entry_count = cnt;
  w->provider.flags = (uint32_t)cvals[7];
  w->provider.open_fd = jniOpenFdCb;
  w->provider.user_data = w;

  xferConfigInitDefault(&cfg);
  cfg.role = XFER_ROLE_SENDER;
  cfg.host = host;
  cfg.port = (port > 0 && port <= 65535) ? (uint16_t)port : XFER_DEFAULT_TCP_PORT;
  cfg.device_name = name;
  cfg.slab_size = (uint32_t)cvals[0];
  if (cvals[1] < 1 || cvals[1] > 512) {
    goto fail;
  }
  cfg.pool_bytes = (size_t)cvals[1] * 1048576u;
  cfg.max_channels = (uint16_t)cvals[2];
  cfg.crypto_mode = (XferCryptoMode)cvals[3];
  cfg.pairing_mode = (XferPairingMode)cvals[4];
  cfg.enable_lz4 = (cvals[5] != 0);
  cfg.enable_resume = (cvals[6] != 0);
  cfg.integrity_mode = (XferIntegrityMode)cvals[8];
  cfg.enable_async_finalize = (cvals[9] != 0);
  cfg.rate_limit_bps = (rate_bps > 0) ? (uint64_t)rate_bps : 0u;
  if (pk != NULL && pk_l == 32u) {
    cfg.expected_peer_pubkey = pk;
  }
  if (psk != NULL && psk_l == 16u) {
    cfg.qr_psk = psk;
  }
  if (pass != NULL && pass_l > 0u) {
    cfg.at_rest_passphrase = pass;
    cfg.at_rest_passphrase_len = pass_l;
  }
  cfg.event_cb = jniSessionEventCb;
  cfg.event_user_data = w;
  cfg.source_provider = &w->provider;

  if (xferSessionCreate(&w->sess, &cfg) != XFER_OK) {
    goto fail;
  }
  goto cleanup;

fail:
  if (w != NULL) {
    if (w->sess != NULL) {
      xferSessionDestroy(w->sess);
    }
    if (w->cb_ref != NULL) {
      (*env)->DeleteGlobalRef(env, w->cb_ref);
    }
    if (w->opener_ref != NULL) {
      (*env)->DeleteGlobalRef(env, w->opener_ref);
    }
    free(w);
    w = NULL;
  }
cleanup:
  if (sizes != NULL) {
    (*env)->ReleaseLongArrayElements(env, jsizes, sizes, JNI_ABORT);
  }
  if (mtimes != NULL) {
    (*env)->ReleaseLongArrayElements(env, jmtimes, mtimes, JNI_ABORT);
  }
  if (dirs != NULL) {
    (*env)->ReleaseBooleanArrayElements(env, jis_dirs, dirs, JNI_ABORT);
  }
  if (paths != NULL) {
    for (i = 0u; i < cnt; ++i) {
      free(paths[i]);
    }
    free(paths);
  }
  free(entries);
  free(host);
  free(name);
  free(pk);
  if (psk != NULL) {
    xferSecureZero(psk, psk_l);
    free(psk);
  }
  if (pass != NULL) {
    xferSecureZero(pass, pass_l);
    free(pass);
  }
  return (jlong)(intptr_t)w;
}

JNIEXPORT jlong JNICALL Java_dev_xfer_android_jni_XferNative_sessionCreateReceiver(
  JNIEnv *env, jobject thiz, jbyteArray jbind, jint port, jbyteArray jdest, jbyteArray jname,
  jintArray jcfg, jobject jcb) {
  XferJniSession *w = NULL;
  XferConfig cfg;
  char *bind_ip = NULL, *dest = NULL, *name = NULL;
  jint cvals[9] = {0};
  (void)thiz;
  if (jdest == NULL || jcfg == NULL || (*env)->GetArrayLength(env, jcfg) < 9) {
    return 0;
  }
  (*env)->GetIntArrayRegion(env, jcfg, 0, 9, cvals);
  bind_ip = jniDupUtf8(env, jbind, NULL);
  dest = jniDupUtf8(env, jdest, NULL);
  name = jniDupUtf8(env, jname, NULL);
  w = (XferJniSession *)calloc(1u, sizeof(*w));
  if (w == NULL || dest == NULL) {
    goto fail;
  }
  w->cb_ref = (jcb != NULL) ? (*env)->NewGlobalRef(env, jcb) : NULL;

  xferConfigInitDefault(&cfg);
  cfg.role = XFER_ROLE_RECEIVER;
  cfg.host = (bind_ip != NULL && bind_ip[0] != '\0') ? bind_ip : NULL;
  cfg.port = (port >= 0 && port <= 65535) ? (uint16_t)port : XFER_DEFAULT_TCP_PORT;
  cfg.dest_dir = dest;
  cfg.device_name = name;
  cfg.slab_size = (uint32_t)cvals[0];
  if (cvals[1] < 1 || cvals[1] > 512) {
    goto fail;
  }
  cfg.pool_bytes = (size_t)cvals[1] * 1048576u;
  cfg.max_channels = (uint16_t)cvals[2];
  cfg.crypto_mode = (XferCryptoMode)cvals[3];
  cfg.conflict_policy = (XferConflictPolicy)cvals[4];
  cfg.enable_lz4 = (cvals[5] != 0);
  cfg.enable_resume = (cvals[6] != 0);
  cfg.integrity_mode = (XferIntegrityMode)cvals[7];
  cfg.enable_async_finalize = (cvals[8] != 0);
  cfg.event_cb = jniSessionEventCb;
  cfg.event_user_data = w;

  if (xferSessionCreate(&w->sess, &cfg) != XFER_OK) {
    goto fail;
  }
  goto cleanup;

fail:
  if (w != NULL) {
    if (w->sess != NULL) {
      xferSessionDestroy(w->sess);
    }
    if (w->cb_ref != NULL) {
      (*env)->DeleteGlobalRef(env, w->cb_ref);
    }
    free(w);
    w = NULL;
  }
cleanup:
  free(bind_ip);
  free(dest);
  free(name);
  return (jlong)(intptr_t)w;
}

JNIEXPORT jint JNICALL Java_dev_xfer_android_jni_XferNative_sessionStart(JNIEnv *e, jobject t,
                                                                         jlong h) {
  XferJniSession *w = (XferJniSession *)(intptr_t)h;
  (void)e;
  (void)t;
  return w ? (jint)xferSessionStart(w->sess) : (jint)XFER_ERR_INVALID_ARG;
}
JNIEXPORT jint JNICALL Java_dev_xfer_android_jni_XferNative_sessionPause(JNIEnv *e, jobject t,
                                                                         jlong h) {
  XferJniSession *w = (XferJniSession *)(intptr_t)h;
  (void)e;
  (void)t;
  return w ? (jint)xferSessionPause(w->sess) : (jint)XFER_ERR_INVALID_ARG;
}
JNIEXPORT jint JNICALL Java_dev_xfer_android_jni_XferNative_sessionResume(JNIEnv *e, jobject t,
                                                                          jlong h) {
  XferJniSession *w = (XferJniSession *)(intptr_t)h;
  (void)e;
  (void)t;
  return w ? (jint)xferSessionResume(w->sess) : (jint)XFER_ERR_INVALID_ARG;
}
JNIEXPORT jint JNICALL Java_dev_xfer_android_jni_XferNative_sessionCancel(JNIEnv *e, jobject t,
                                                                          jlong h, jboolean kp) {
  XferJniSession *w = (XferJniSession *)(intptr_t)h;
  (void)e;
  (void)t;
  return w ? (jint)xferSessionCancel(w->sess, kp != JNI_FALSE) : (jint)XFER_ERR_INVALID_ARG;
}
JNIEXPORT jint JNICALL Java_dev_xfer_android_jni_XferNative_sessionConfirmAuth(JNIEnv *e, jobject t,
                                                                               jlong h,
                                                                               jboolean acc) {
  XferJniSession *w = (XferJniSession *)(intptr_t)h;
  (void)e;
  (void)t;
  return w ? (jint)xferSessionConfirmAuth(w->sess, acc != JNI_FALSE) : (jint)XFER_ERR_INVALID_ARG;
}
JNIEXPORT jint JNICALL Java_dev_xfer_android_jni_XferNative_sessionResolveConflict(
  JNIEnv *e, jobject t, jlong h, jint fid, jint dec) {
  XferJniSession *w = (XferJniSession *)(intptr_t)h;
  (void)e;
  (void)t;
  if (w == NULL || fid < 0) {
    return (jint)XFER_ERR_INVALID_ARG;
  }
  return (jint)xferSessionResolveConflict(w->sess, (uint32_t)fid, (XferConflictPolicy)dec);
}
JNIEXPORT jstring JNICALL
Java_dev_xfer_android_jni_XferNative_sessionGetPeerFingerprint(JNIEnv *env, jobject t, jlong h) {
  XferJniSession *w = (XferJniSession *)(intptr_t)h;
  uint8_t pk[XFER_PUBKEY_BYTES];
  char fp[65];
  bool valid = false;
  (void)t;
  if (w == NULL || xferSessionGetPeerPubkey(w->sess, pk, &valid) != XFER_OK || !valid) {
    return NULL;
  }
  if (xferPubkeyFingerprint(fp, pk) != XFER_OK) {
    return NULL;
  }
  return (*env)->NewStringUTF(env, fp);
}
JNIEXPORT jint JNICALL Java_dev_xfer_android_jni_XferNative_sessionSetRateLimit(JNIEnv *e,
                                                                                jobject t, jlong h,
                                                                                jlong bps) {
  XferJniSession *w = (XferJniSession *)(intptr_t)h;
  (void)e;
  (void)t;
  return w ? (jint)xferSessionSetRateLimit(w->sess, bps > 0 ? (uint64_t)bps : 0u)
           : (jint)XFER_ERR_INVALID_ARG;
}
JNIEXPORT jint JNICALL Java_dev_xfer_android_jni_XferNative_sessionGetBoundPort(JNIEnv *e,
                                                                                jobject t,
                                                                                jlong h) {
  XferJniSession *w = (XferJniSession *)(intptr_t)h;
  uint16_t p = 0u;
  (void)e;
  (void)t;
  if (w == NULL || xferSessionGetBoundPort(w->sess, &p) != XFER_OK) {
    return 0;
  }
  return (jint)p;
}
JNIEXPORT jbyteArray JNICALL Java_dev_xfer_android_jni_XferNative_sessionGetPairingInfo(JNIEnv *env,
                                                                                        jobject t,
                                                                                        jlong h) {
  XferJniSession *w = (XferJniSession *)(intptr_t)h;
  uint8_t buf[48];
  (void)t;
  if (w == NULL || xferSessionGetLocalPairingInfo(w->sess, buf, buf + 32) != XFER_OK) {
    return NULL;
  }
  {
    jbyteArray out = jniNewByteArray(env, buf, 48u);
    xferSecureZero(buf, sizeof(buf));
    return out;
  }
}
JNIEXPORT jboolean JNICALL Java_dev_xfer_android_jni_XferNative_sessionGetStats(JNIEnv *env,
                                                                                jobject t, jlong h,
                                                                                jlongArray jout) {
  XferJniSession *w = (XferJniSession *)(intptr_t)h;
  XferStats st;
  jlong v[16];
  (void)t;
  if (w == NULL || jout == NULL || (*env)->GetArrayLength(env, jout) < 16) {
    return JNI_FALSE;
  }
  if (xferSessionGetStats(w->sess, &st) != XFER_OK) {
    return JNI_FALSE;
  }
  v[0] = (jlong)st.state;
  v[1] = (jlong)st.last_error;
  v[2] = (jlong)st.total_bytes;
  v[3] = (jlong)st.wire_bytes_done;
  v[4] = (jlong)st.disk_bytes_done;
  v[5] = (jlong)st.total_files;
  v[6] = (jlong)st.files_done;
  v[7] = (jlong)st.files_skipped;
  v[8] = (jlong)st.net_bps;
  v[9] = (jlong)st.disk_bps;
  v[10] = (jlong)st.eta_seconds;
  v[11] = (jlong)st.elapsed_ms;
  v[12] = (jlong)(st.pool_used_large + st.pool_used_small);
  v[13] = (jlong)st.pool_total;
  v[14] = (jlong)st.active_channels;
  v[15] = (jlong)((st.sas_valid ? 1 : 0) | (st.is_encrypted ? 2 : 0));
  (*env)->SetLongArrayRegion(env, jout, 0, 16, v);
  return JNI_TRUE;
}
JNIEXPORT jstring JNICALL Java_dev_xfer_android_jni_XferNative_sessionGetSas(JNIEnv *env, jobject t,
                                                                             jlong h) {
  XferJniSession *w = (XferJniSession *)(intptr_t)h;
  XferStats st;
  (void)t;
  if (w == NULL || xferSessionGetStats(w->sess, &st) != XFER_OK || !st.sas_valid) {
    return NULL;
  }
  return (*env)->NewStringUTF(env, st.sas_code);
}
JNIEXPORT jbyteArray JNICALL Java_dev_xfer_android_jni_XferNative_sessionPopLogs(JNIEnv *env,
                                                                                 jobject t,
                                                                                 jlong h) {
  XferJniSession *w = (XferJniSession *)(intptr_t)h;
  char buf[4096];
  size_t pos = 0u;
  int i;
  XferLogEntry e;
  (void)t;
  if (w == NULL || w->sess == NULL) {
    return NULL;
  }
  for (i = 0; i < 32 && pos + 2u < sizeof(buf); ++i) {
    int n;
    if (xferSessionPopLog(w->sess, &e) != XFER_OK) {
      break;
    }
    n = snprintf(buf + pos, sizeof(buf) - pos, "[L%u/M%u] %s (%s = %d)\n", (unsigned)e.level,
                 (unsigned)e.module_id, e.msg, xferStatusString((XferStatus)e.status_code),
                 (int)e.status_code);
    if (n <= 0) {
      break;
    }
    if ((size_t)n >= sizeof(buf) - pos) {
      pos = sizeof(buf) - 1u;
      break;
    }
    pos += (size_t)n;
  }
  if (pos == 0u) {
    return NULL;
  }
  return jniNewByteArray(env, (const uint8_t *)buf, pos);
}
JNIEXPORT void JNICALL Java_dev_xfer_android_jni_XferNative_sessionDestroy(JNIEnv *env, jobject t,
                                                                           jlong h) {
  XferJniSession *w = (XferJniSession *)(intptr_t)h;
  (void)t;
  if (w == NULL) {
    return;
  }
  xferSessionDestroy(w->sess);
  if (w->cb_ref != NULL) {
    (*env)->DeleteGlobalRef(env, w->cb_ref);
  }
  if (w->opener_ref != NULL) {
    (*env)->DeleteGlobalRef(env, w->opener_ref);
  }
  free(w);
}

JNIEXPORT jint JNICALL Java_dev_xfer_android_jni_XferNative_vaultRun(JNIEnv *env, jobject t,
                                                                     jint mode, jbyteArray jsrc,
                                                                     jbyteArray jdst,
                                                                     jbyteArray jpass,
                                                                     jobject jprog) {
  char *src = jniDupUtf8(env, jsrc, NULL);
  char *dst = jniDupUtf8(env, jdst, NULL);
  size_t pass_l = 0u;
  uint8_t *pass = jniDupBytes(env, jpass, &pass_l);
  XferVaultOpts opts;
  XferJniVaultCtx ctx = {NULL};
  XferStatus st = XFER_ERR_INVALID_ARG;
  (void)t;
  if (src != NULL && dst != NULL && (pass != NULL || pass_l == 0u)) {
    xferVaultOptsInit(&opts);
    if (jprog != NULL) {
      ctx.cb_ref = (*env)->NewGlobalRef(env, jprog);
      opts.progress_cb = jniVaultProgressCb;
      opts.progress_user_data = &ctx;
    }
    st = xferVaultRun((XferVaultMode)mode, src, dst, pass, pass_l, &opts);
    if (ctx.cb_ref != NULL) {
      (*env)->DeleteGlobalRef(env, ctx.cb_ref);
    }
  }
  free(src);
  free(dst);
  if (pass != NULL) {
    xferSecureZero(pass, pass_l);
    free(pass);
  }
  return (jint)st;
}
