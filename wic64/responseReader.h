#pragma once

#include <stdint.h>

namespace WiC64 {
    // A response source owned by Data until delivery or abort.
    class ResponseReader {
    public:
        virtual ~ResponseReader() = default;
        virtual bool read(uint8_t *out, uint32_t size) = 0;
    };
}
