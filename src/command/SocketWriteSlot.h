#pragma once
#include <new>
#include <memory>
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
    static constexpr size_t defaultCapacity = 128;

private:
    uint8_t internal[defaultCapacity];
    std::unique_ptr<uint8_t[]> extended;
    size_t reserved = defaultCapacity;

public:
    // Called only during manager construction. Never move an active payload.
    size_t reserve(size_t requested) {
        if (!requested) return defaultCapacity;
        if (requested <= reserved) return requested;
        if (busy()) return reserved;
        auto buffer = new (std::nothrow) uint8_t[requested];
        if (!buffer) return reserved;
        extended.reset(buffer);
        reserved = requested;
        return reserved;
    }

    uint8_t *data() { return extended ? extended.get() : internal; }

    bool busy() const { return active != nullptr; }

    template<class Command>
    Command *prepare(uint8_t id, size_t length, const char *name, unsigned long timeout);

    void release(BaseModemCMD *cmd) {
        if (cmd && cmd == active) {
            cmd->~BaseModemCMD();
            active = nullptr;
        } else {
            delete cmd;
        }
    }
};
