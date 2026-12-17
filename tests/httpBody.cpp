// Host test for the production reader, at the ESP-IDF decoded-body boundary.
#include "httpBody.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <random>
#include <vector>

using namespace WiC64;
using Bytes = std::vector<uint8_t>;
struct Source : BodySource {
    const Bytes &body;
    size_t pos = 0;
    bool eof = false;
    bool terminated = true;
    bool error = false;
    bool delayed = true;
    unsigned step = 0;
    explicit Source(const Bytes &data) : body(data) {}
    bool complete() override { return eof; }
    int read(uint8_t *out, uint32_t capacity) override {
        static const uint32_t chunks[] = {37, 10000, 257, 8191, 19};
        size_t n = std::min<size_t>(std::min(capacity, chunks[step++ % 5]), body.size()-pos);
        if (!n && error) return -1;
        if (n) memcpy(out, body.data()+pos, n);
        pos += n;
        eof = terminated && pos == body.size() && (!delayed || n == 0);
        return n;
    }
};

int main(int argc, char **argv) {
    assert(argc == 2);
    setbuf(stdout, nullptr);
    std::ifstream f(argv[1], std::ios::binary);
    Bytes jfk(std::istreambuf_iterator<char>(f), {});
    assert(!jfk.empty());
    Bytes storage(65537), scratch(4096);
    uint32_t size, stored;
    std::unique_ptr<ResponseReader> reader;
    auto run = [&](Source &src, bool extended = true) {
        storage.back() = 0x5a;
        auto result = readUnknown(src, extended, storage.data(), scratch.data(), 4096,
                                  size, stored, reader);
        assert(storage.back() == 0x5a);
        if (result != BodyResult::Ok) assert(!reader && !size);
        return result;
    };
    auto verify = [&](const Bytes &data, bool delayed) {
        Source src(data);
        src.delayed = delayed;
        auto rc = run(src);
        if (rc != BodyResult::Ok)
            std::fprintf(stderr, "Failure %d at %zu of %zu (delayed %d)\n", int(rc), src.pos, data.size(), delayed);
        assert(rc == BodyResult::Ok);
        assert(size == data.size() && src.complete());
        if (size <= 65535) {
            assert(!reader && std::equal(data.begin(), data.end(), storage.begin()));
        } else {
            assert(reader);
            Bytes out(size);
            for (uint32_t i = 0; i < size; i += 4096)
                assert(reader->read(out.data()+i, std::min(4096u, size-i)));
            assert(out == data);
            assert(!reader->read(scratch.data(), 1));
        }
    };
    for (int n : {0,1,4095,4096,4097,65534,65535,65536,65537,69632,131072,178808}) {
        Bytes data(n);
        for (int i=0; i<n; ++i) data[i]=jfk[i%jfk.size()];
        verify(data, true);
        verify(data, false);
        std::printf("%d -> %u bytes, exact replay\n", n, stored);
        Source missing(data);
        missing.terminated = false;
        assert(run(missing) == BodyResult::Incomplete);
        Source failed(data);
        failed.error = true;
        assert(run(failed) == BodyResult::Incomplete);
        Source fixed(data);
        Bytes copy(n);
        assert(readExact(fixed, copy.data(), n) && copy == data);
        assert(!readExact(fixed, scratch.data(), 1));
    }
    Source legacy(jfk);
    assert(run(legacy,false) == BodyResult::TooLarge);
    Bytes random(100000);
    std::mt19937 rng(42);
    for (auto &c : random) c = rng();
    Source full(random);
    assert(run(full) == BodyResult::TooLarge);
    random.resize(65535);
    verify(random, true);
    for (int repeat=0; repeat < 8; ++repeat) {
        Source abort(jfk);
        assert(run(abort) == BodyResult::Ok && reader->read(scratch.data(),4096));
        reader.reset();
        verify(jfk, repeat%2);
    }
    std::printf("Fixture %u -> %u bytes. All checks passed.\n", size, stored);
}
