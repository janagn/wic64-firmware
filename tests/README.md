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

After an idf.py build, run the host test from the firmware root on Linux
with a representative compressible aircraft feed larger than 65,535 bytes.
It must remain compressible when repeated to 178,808 bytes. No feed files
are committed or requested over the network.

    z=build/_deps/wic64_zlib-src
    t=$(mktemp -d)
    for f in adler32 deflate inflate inffast inftrees trees zutil; do
        cc -Os -DZ_PREFIX -DNO_GZIP -c "$z/$f.c" -o "$t/$f.o" || exit 1
    done
    c++ -std=c++11 -Wall -Wextra -fsanitize=address,undefined -DZ_PREFIX -DNO_GZIP \
        -Iwic64 -I"$z" tests/httpBody.cpp wic64/httpBody.cpp "$t"/*.o -o "$t/replay"
    "$t/replay" /path/to/busy-aircraft.json

This exercises the production body reader with simulated SDK reads.
It does not test ESP32 heap fragmentation, TLS timing or the user port.
