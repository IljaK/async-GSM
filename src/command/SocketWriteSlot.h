#pragma once
#include <new>
#include "SocketStreamWriteModemCMD.h"
#include "SocketHEXWriteModemCMD.h"

// The modem owns this storage so closing a socket cannot invalidate a queued
// command. Only the modem task may reserve or reuse it.
class SocketWriteSlot {
    union Storage {
        SocketStreamWriteModemCMD stream;
        SocketHEXWriteModemCMD hex;
    };
    alignas(Storage) unsigned char storage[sizeof(Storage)];
    BaseModemCMD *active = nullptr;

public:
    static constexpr size_t capacity = 128;
    uint8_t bytes[capacity];

    bool busy() const { return active != nullptr; }

    template<class Command>
    Command *prepare(uint8_t id, size_t length, const char *name, unsigned long timeout) {
        static_assert(sizeof(Command) <= sizeof(Storage), "Socket command too large");
        static_assert(alignof(Command) <= alignof(Storage), "Socket command alignment");
        if (busy() || !length || length > capacity) return nullptr;
        Command *cmd = new (storage) Command(id, bytes, length, name, timeout);
        active = cmd;
        return cmd;
    }

    void release(BaseModemCMD *cmd) {
        if (cmd && cmd == active) {
            cmd->~BaseModemCMD();
            active = nullptr;
        } else {
            delete cmd;
        }
    }
};
