#pragma once

#include <stdint.h>
#include <memory>
#include "responseReader.h"

namespace WiC64 {
    // read() returns decoded HTTP bytes. A zero return alone is not EOF.
    struct BodySource {
        virtual int read(uint8_t *out, uint32_t capacity) = 0;
        virtual bool complete() = 0;
    };

    enum class BodyResult { Ok, Incomplete, TooLarge, NoMemory, CodecError };

    bool readExact(BodySource &src, uint8_t *out, uint32_t count);

    // Input and storage belong to the existing transfer buffers. Never use
    // the FreeRTOS queue while its backing memory holds a packed response.
    BodyResult readUnknown(BodySource &src, bool extendedGet,
                           uint8_t *storage, uint8_t *scratch, uint32_t block,
                           uint32_t &size, uint32_t &stored,
                           std::unique_ptr<ResponseReader> &reader);
}
