#include "httpBody.h"
#include <cstring>
#include <new>
#include <zlib.h>

namespace WiC64 {
    namespace {
        constexpr uint32_t limit = 0xffff;
        constexpr int window = 11;

        class PackedReader final : public ResponseReader {
            z_stream z{};
            uint32_t remaining = 0;
            uint8_t first = 0;
            bool primed = false;
        public:
            ~PackedReader() override {
                if (z.state) inflateEnd(&z);
            }

            bool start(uint8_t *data, uint32_t bytes, uint32_t length) {
                if (inflateInit2(&z, -window) != Z_OK) return false;
                z.next_in = data;
                z.avail_in = bytes;
                remaining = length;
                // Force zlib's lazy history allocation before advertising
                // success. Hold this byte for the first user-port block.
                z.next_out = &first;
                z.avail_out = 1;
                primed = inflate(&z, Z_NO_FLUSH) == Z_OK && z.avail_out == 0;
                return primed;
            }

            bool read(uint8_t *out, uint32_t count) override {
                if (!count || count > remaining) return false;
                remaining -= count;
                if (primed) {
                    *out++ = first;
                    primed = false;
                    if (!--count) return true;
                }
                z.next_out = out;
                z.avail_out = count;
                int rc = inflate(&z, Z_NO_FLUSH);
                if (z.avail_out) return false;
                if (remaining) return rc == Z_OK;
                return rc == Z_STREAM_END && z.avail_in == 0;
            }
        };

        struct Encoder {
            z_stream z{};
            ~Encoder() {
                if (z.state) deflateEnd(&z);
            }

            // Only overwrite bytes already copied into scratch.
            BodyResult put(uint8_t *data, uint32_t bytes, uint32_t writable) {
                z.next_in = data;
                z.avail_in = bytes;
                z.avail_out = writable - z.total_out;
                if (!z.avail_out) return BodyResult::TooLarge;
                if (deflate(&z, Z_NO_FLUSH) != Z_OK) return BodyResult::CodecError;
                return z.avail_in ? BodyResult::TooLarge : BodyResult::Ok;
            }
        };
    }

    bool readExact(BodySource &src, uint8_t *out, uint32_t count) {
        while (count) {
            int n = src.read(out, count);
            if (n <= 0 || uint32_t(n) > count) return false;
            out += n;
            count -= n;
        }
        return true;
    }

    BodyResult readUnknown(BodySource &src, bool extendedGet,
                           uint8_t *storage, uint8_t *scratch, uint32_t block,
                           uint32_t &size, uint32_t &stored,
                           std::unique_ptr<ResponseReader> &reader) {
        size = stored = 0;
        reader.reset();
        if (!block) return BodyResult::CodecError;

        // Always read once, even when the SDK has already parsed the last
        // chunk while fetching headers. It can still have cached body data.
        uint32_t length = 0;
        do {
            int n = src.read(storage + length, limit - length);
            if (n < 0 || uint32_t(n) > limit - length) return BodyResult::Incomplete;
            length += n;
            if (src.complete()) {
                size = stored = length;
                return BodyResult::Ok;
            }
            if (!n) return BodyResult::Incomplete;
        } while (length < limit);

        // A chunk terminator may follow the exact 65535-byte boundary.
        int extra = src.read(storage + limit, 1);
        if (extra == 0 && src.complete()) {
            size = stored = length;
            return BodyResult::Ok;
        }
        if (extra != 1) return BodyResult::Incomplete;
        if (!extendedGet) return BodyResult::TooLarge;
        ++length;

        {
            Encoder enc;
            if (deflateInit2(&enc.z, 3, Z_DEFLATED, -window, 3, Z_DEFAULT_STRATEGY) != Z_OK)
                return BodyResult::NoMemory;
            enc.z.next_out = storage;
            for (uint32_t pos = 0; pos < length;) {
                uint32_t count = length - pos < block ? length - pos : block;
                memcpy(scratch, storage + pos, count);
                pos += count;
                BodyResult result = enc.put(scratch, count, pos);
                if (result != BodyResult::Ok) return result;
            }
            while (!src.complete()) {
                int n = src.read(scratch, block);
                if (n < 0 || uint32_t(n) > block || (!n && !src.complete()))
                    return BodyResult::Incomplete;
                if (!n) break;
                if (length > INT32_MAX - uint32_t(n)) return BodyResult::TooLarge;
                length += n;
                BodyResult result = enc.put(scratch, n, limit + 1);
                if (result != BodyResult::Ok) return result;
            }
            if (deflate(&enc.z, Z_FINISH) != Z_STREAM_END) return BodyResult::TooLarge;
            stored = enc.z.total_out;
        } // Free the encoder before allocating the reader.
        std::unique_ptr<PackedReader> packed(new(std::nothrow) PackedReader);
        if (!packed || !packed->start(storage, stored, length)) return BodyResult::NoMemory;
        reader = std::move(packed);
        size = length;
        return BodyResult::Ok;
    }
}
