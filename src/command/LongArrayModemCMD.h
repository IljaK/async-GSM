#pragma once
#include "BaseModemCMD.h"

struct LongArrayModemCMD: public BaseModemCMD
{

    long *values = nullptr;
    uint8_t valuesCount;

    LongArrayModemCMD(long *values, uint8_t valuesCount, const char *cmd, unsigned long timeout = MODEM_COMMAND_TIMEOUT):BaseModemCMD(cmd, timeout, false, true, false, false) {
        this->valuesCount = values ? valuesCount : 0;
        if (this->valuesCount > 0) {
            this->values = (long*)malloc((size_t)valuesCount * sizeof(long));
            if (!this->values) {
                this->valuesCount = 0;
                return;
            }
            for (uint8_t i = 0; i < valuesCount; i++) {
                this->values[i] = values[i];
            }
        }
    }

    LongArrayModemCMD(const LongArrayModemCMD &) = delete;
    LongArrayModemCMD &operator=(const LongArrayModemCMD &) = delete;
    ~LongArrayModemCMD() override { free(values); }

    void WriteStream(Print *stream) override {
        for (uint8_t i = 0; i < valuesCount; i++) {
            if (i > 0) {
                stream->print(',');
            }
            stream->print(this->values[i], 10);
        }
    }
};