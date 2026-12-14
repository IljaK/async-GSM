#include "SocketWriteSlot.h"

template<class Command>
Command *SocketWriteSlot::prepare(uint8_t id, size_t length, const char *name, unsigned long timeout) {
    static_assert(sizeof(Command) <= sizeof(Storage), "Socket command too large");
    static_assert(alignof(Command) <= alignof(Storage), "Socket command alignment");
    if (busy() || !length || length > reserved) return nullptr;
    Command *cmd = new (storage) Command(id, data(), length, name, timeout);
    active = cmd;
    return cmd;
}

template SocketStreamWriteModemCMD *SocketWriteSlot::prepare<SocketStreamWriteModemCMD>(
    uint8_t, size_t, const char *, unsigned long);

template SocketHEXWriteModemCMD *SocketWriteSlot::prepare<SocketHEXWriteModemCMD>(
    uint8_t, size_t, const char *, unsigned long);
