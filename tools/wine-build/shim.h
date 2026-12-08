/* MSVC has a template _snprintf_s(char (&)[N], ...) overload; Wine's msvcrt headers do not. */
#pragma once
#include <stdio.h>
#include <stdarg.h>
#ifdef __cplusplus
template <size_t N> static inline int _snprintf_s(char (&b)[N], size_t c, const char* f, ...)
{ va_list ap; va_start(ap, f); int r = _vsnprintf_s(b, N, c, f, ap); va_end(ap); return r; }
#endif
