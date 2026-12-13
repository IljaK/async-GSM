#include "GSMUtils.h"

bool GetAddr(const char *addr, IPAddr *ip) {
    if (!ip) return false;
    ip->dword = 0;
    if (!addr) return false;

    IPAddr parsed;
    for (size_t i = 0; i < 4; ++i) {
        unsigned value = 0;
        unsigned digits = 0;
        while (*addr >= '0' && *addr <= '9') {
            if (++digits > 3) return false;
            value = value * 10 + (*addr++ - '0');
        }
        if (!digits || value > 255) return false;
        parsed.octet[i] = static_cast<uint8_t>(value);
        if (i < 3 && *addr++ != '.') return false;
    }
    if (*addr) return false;
    *ip = parsed;
    return true;
}
