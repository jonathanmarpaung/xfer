#ifndef XFER_INTERNAL_MATH_SAFE_H
#define XFER_INTERNAL_MATH_SAFE_H
#include "xfer/status.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
XferStatus xferSafeAddSize(size_t *out, size_t a, size_t b);
XferStatus xferSafeSubSize(size_t *out, size_t a, size_t b);
XferStatus xferSafeMulSize(size_t *out, size_t a, size_t b);
XferStatus xferSafeAddU32(uint32_t *out, uint32_t a, uint32_t b);
XferStatus xferSafeMulU32(uint32_t *out, uint32_t a, uint32_t b);
XferStatus xferSafeAddU64(uint64_t *out, uint64_t a, uint64_t b);
XferStatus xferSafeMulU64(uint64_t *out, uint64_t a, uint64_t b);
bool xferIsPow2Size(size_t x);
bool xferIsPow2U32(uint32_t x);
uint32_t xferNextPow2U32(uint32_t x);
XferStatus xferAlignUpSize(size_t *out, size_t x, size_t align);
XferStatus xferAlignDownSize(size_t *out, size_t x, size_t align);
XferStatus xferCeilDivU64(uint64_t *out, uint64_t num, uint64_t den);
uint32_t xferClampU32(uint32_t val, uint32_t min_v, uint32_t max_v);
size_t xferClampSize(size_t val, size_t min_v, size_t max_v);
XferStatus xferMathEntropy(double *out_bits, const uint8_t *data, size_t len);
bool xferMathShouldCompress(const uint8_t *data, size_t len, double threshold);
#endif
