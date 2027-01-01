#ifndef XFER_GUI_JSON_H
#define XFER_GUI_JSON_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define XFER_GUI_JSON_MAX_DEPTH 8u
typedef struct {
  char *buf;
  size_t cap, len;
  bool overflow;
} GuiJsonBuf;
void guiJsonInit(GuiJsonBuf *jb, char *b, size_t c);
void guiJsonRaw(GuiJsonBuf *jb, const char *s);
void guiJsonStr(GuiJsonBuf *jb, const char *s);
void guiJsonU64(GuiJsonBuf *jb, uint64_t v);
void guiJsonI64(GuiJsonBuf *jb, int64_t v);
void guiJsonBool(GuiJsonBuf *jb, bool v);
bool guiJsonCheckDepth(const char *j, size_t md);
bool guiJsonGetStr(const char *j, const char *k, char *o, size_t c);
bool guiJsonGetU64(const char *j, const char *k, uint64_t *o);
bool guiJsonGetBool(const char *j, const char *k, bool *o);
#endif
