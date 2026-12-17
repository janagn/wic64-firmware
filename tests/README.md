# Extended HTTP GET replay

The extended WiC64 header needs a byte count before the Commodore can read
the first payload byte. For unknown lengths the reader keeps the existing
static response up to 65,535 bytes. On byte 65,536 of an extended GET it
packs the buffered prefix and subsequent bytes with raw DEFLATE. It uses
the 64 KiB queue backing storage and the existing 4 KiB scratch block.
No flash writes, HTTP content-encoding negotiation or client changes are
required. On verified completion the service pulls the original bytes out
in 4 KiB blocks. The HTTP response object owns the decoder through delivery
or abort. Fixed-length responses retain their existing delivery paths.

A reply that cannot fit while packing, an incomplete HTTP message or
insufficient heap produces an error and closes the HTTP client. Capacity
depends on the data. Compression requires about 18 KiB of transient heap
in addition to the transfer buffers. The decoder is initialized after
releasing the encoder. Watch the INFO log for "Complete HTTP body" and
"HTTP body rejected". A successful read does not prove user-port delivery.

The first firmware build fetches the hash-pinned zlib source. To use a local
source directory pass -DFETCHCONTENT_SOURCE_DIR_WIC64_ZLIB=/path/to/zlib-1.4
to idf.py. Networking libraries are optimized for size to keep the existing
1 MiB app partitions.

## Timeout behaviour

An unknown-length GET uses the remote request timeout (5 seconds by default,
overridable with command 0x32). Time spent connecting and retrying counts
towards this budget. For a POST with an unknown-length response the clock
starts after the response headers, so the upload is excluded. This guard
applies to reading and packing the body. It does not interrupt DNS, TLS
setup or header parsing. Known-length transfers and user-port replay keep
their existing timeout policies.

ESP-IDF 4.4.6 can wait for multiple transport reads inside one HTTP read.
An endless sequence of short chunks can keep resetting a per-read timeout.
The build redirects esp_transport_read only in the esp_http_client component.
The guard is task-local and active only while buffering an unknown body.
Each transport read gets at most the remaining time. A late completion
discards the reader and returns NETWORK_ERROR before advertising a payload.
The HTTP client is closed on failure. No SDK source changes are required.

## Offline host tests

Run from the firmware root with a C++11 compiler and zlib development files.

    sh tests/run.sh

The default fixture is generated in memory. No firmware build, network,
live API, credentials, hardware or captured data is required. To use the
firmware's zlib sources instead, point ZLIB_SRC at the extracted directory
and provide a C compiler. An optional file argument replaces the generated
fixture with a compressible body larger than 65,535 bytes.

    ZLIB_SRC=build/_deps/wic64_zlib-src sh tests/run.sh
    sh tests/run.sh /path/to/large.json

The tests exercise the production reader and deadline with simulated
decoded reads, a deterministic clock and simulated transport reads.
They check exact replay through 178,808 bytes, the 65,535-byte boundary,
short reads, missing terminators, failed reads, incompressible input,
legacy limits, aborts and subsequent requests. Slow streams are exercised
before and during compression, including a framing-only stall, a custom
timeout and millisecond counter wraparound. These tests do not exercise
ESP-IDF networking, the ESP32 heap or physical user-port timing.
