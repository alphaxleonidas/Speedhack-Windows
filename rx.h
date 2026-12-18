#ifndef RX_H
#define RX_H

#include <wchar.h>

#ifdef __cplusplus
extern "C" {
#endif

void *rx_compile(const wchar_t *pattern, int ignore_case, wchar_t *err, int err_len);
int rx_search(void *rx, const wchar_t *text);
void rx_free(void *rx);

#ifdef __cplusplus
}
#endif

#endif
