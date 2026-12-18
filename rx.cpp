#include <regex>
#include <string>
#include "rx.h"

static void set_error(wchar_t *err, int err_len, const char *msg)
{
    int i = 0;
    if (!err || err_len <= 0) return;
    for (; msg[i] && i < err_len - 1; i++) err[i] = (wchar_t)(unsigned char)msg[i];
    err[i] = 0;
}

void *rx_compile(const wchar_t *pattern, int ignore_case, wchar_t *err, int err_len)
{
    try {
        std::regex_constants::syntax_option_type flags = std::regex_constants::ECMAScript;
        if (ignore_case) flags |= std::regex_constants::icase;
        return new std::wregex(pattern, flags);
    } catch (const std::regex_error &e) {
        set_error(err, err_len, e.what());
    } catch (...) {
        set_error(err, err_len, "invalid pattern");
    }
    return nullptr;
}

int rx_search(void *rx, const wchar_t *text)
{
    if (!rx || !text) return 0;
    try {
        return std::regex_search(text, *static_cast<std::wregex *>(rx)) ? 1 : 0;
    } catch (...) {
        return 0;
    }
}

void rx_free(void *rx)
{
    delete static_cast<std::wregex *>(rx);
}
