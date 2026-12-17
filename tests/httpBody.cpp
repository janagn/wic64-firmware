// Host test for the production reader, at the ESP-IDF decoded-body boundary.
#include "httpBody.h"
#include "httpDeadline.h"
#include <string>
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

// No live feed, credentials or stored aircraft data needed.
static Bytes fixture() {
    std::string body = "{\"aircraft\":[";
    for (int i = 0; i < 1200; ++i) {
        if (i) body += ',';
        std::string id = std::to_string(100000 + i);
        body += "{\"hex\":\"" + id + "\",\"flight\":\"TEST" + id +
                "\",\"alt_baro\":" + std::to_string(i * 25) +
                ",\"lat\":40.612,\"lon\":-73.781,\"squawk\":\"1200\"}";
    }
    body += "]}";
    return Bytes(body.begin(), body.end());
}

// One HTTP read can perform many underlying transport reads. A peer can
// keep each individual read below the timeout without finishing the body.
struct SlowSource : BodySource {
    uint32_t now, prefix, sent = 0, calls = 0;
    bool framingOnly;
    int lastWait = 0;

    SlowSource(uint32_t start, uint32_t prefix, bool framingOnly)
        : now(start), prefix(prefix), framingOnly(framingOnly) {}
    bool complete() override { return false; }
    int read(uint8_t *out, uint32_t count) override {
        uint32_t n = 0;
        while (n < count) {
            int wait = 5000;
            if (!HttpDeadline::limit(now, wait)) return n ? int(n) : -1;
            assert(++calls < 100); // Fail deterministically if the guard regresses.
            if (sent < prefix) {
                uint32_t take = std::min(count - n, prefix - sent);
                memset(out + n, 'A', take);
                sent += take;
                n += take;
            } else {
                lastWait = wait;
                now += std::min(wait, 700);
                if (wait < 700) return n ? int(n) : -1;
                if (!framingOnly) {
                    out[n++] = 'B';
                    ++sent;
                }
            }
        }
        return int(n);
    }
};

int main(int argc, char **argv) {
    assert(argc <= 2);
    setbuf(stdout, nullptr);
    Bytes sample;
    if (argc == 2) {
        std::ifstream f(argv[1], std::ios::binary);
        sample.assign(std::istreambuf_iterator<char>(f), {});
    } else {
        sample = fixture();
    }
    assert(sample.size() > 65535);
    Bytes storage(65537), scratch(4096);
    uint32_t size, stored;
    std::unique_ptr<ResponseReader> reader;
    auto run = [&](BodySource &src, bool extended = true) {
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
        for (int i=0; i<n; ++i) data[i]=sample[i%sample.size()];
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
    for (uint32_t start : {0u, UINT32_MAX - 1500u}) {
        for (uint32_t prefix : {0u, 65535u, 65536u, 81920u}) {
            for (bool framing : {false, true}) {
                SlowSource slow(start, prefix, framing);
                {
                    HttpDeadline deadline(start, 5000);
                    assert(run(slow) == BodyResult::Incomplete);
                    assert(deadline.expired(slow.now));
                    assert(slow.now - start == 5000 && slow.lastWait == 100);
                    assert(!reader && size == 0 && stored == 0);
                }
                int next = 5000;
                assert(HttpDeadline::limit(slow.now, next) && next == 5000);
                verify(sample, false);
            }
        }
    }
    {
        HttpDeadline custom(100, 12000);
        int wait = 15000;
        assert(HttpDeadline::limit(11000, wait) && wait == 1100);
        wait = 250;
        assert(HttpDeadline::limit(11000, wait) && wait == 250);
        assert(!custom.expired(12099) && custom.expired(12100));
        assert(!HttpDeadline::limit(12100, wait));
    }
    std::puts("Slow body, framing stalls, timer wrap, custom timeout and recovery passed.");
    Source legacy(sample);
    assert(run(legacy,false) == BodyResult::TooLarge);
    Bytes random(100000);
    std::mt19937 rng(42);
    for (auto &c : random) c = rng();
    Source full(random);
    assert(run(full) == BodyResult::TooLarge);
    random.resize(65535);
    verify(random, true);
    for (int repeat=0; repeat < 8; ++repeat) {
        Source abort(sample);
        assert(run(abort) == BodyResult::Ok && reader->read(scratch.data(),4096));
        reader.reset();
        verify(sample, repeat%2);
    }
    std::printf("Fixture %u -> %u bytes. All checks passed.\n", size, stored);
}
