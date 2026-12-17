idf_component_register(
    INCLUDE_DIRS "."

    SRCS "wic64.cpp"
    SRCS "settings.cpp"
    SRCS "connection.cpp"
    SRCS "httpClient.cpp"
    SRCS "httpBody.cpp"
    SRCS "tcpClient.cpp"
    SRCS "userport.cpp"
    SRCS "service.cpp"
    SRCS "data.cpp"
    SRCS "url.cpp"
    SRCS "auth.cpp"
    SRCS "request.cpp"
    SRCS "protocol.cpp"
    SRCS "protocols/legacy.cpp"
    SRCS "protocols/standard.cpp"
    SRCS "protocols/extended.cpp"
    SRCS "command.cpp"
    SRCS "commands/commands.cpp"
    SRCS "commands/version.cpp"
    SRCS "commands/http.cpp"
    SRCS "commands/ip.cpp"
    SRCS "commands/server.cpp"
    SRCS "commands/scan.cpp"
    SRCS "commands/connect.cpp"
    SRCS "commands/configured.cpp"
    SRCS "commands/connected.cpp"
    SRCS "commands/time.cpp"
    SRCS "commands/timezone.cpp"
    SRCS "commands/ssid.cpp"
    SRCS "commands/rssi.cpp"
    SRCS "commands/mac.cpp"
    SRCS "commands/tcp.cpp"
    SRCS "commands/getAuth.cpp"
    SRCS "commands/test.cpp"
    SRCS "commands/update.cpp"
    SRCS "commands/reboot.cpp"
    SRCS "commands/deprecated.cpp"
    SRCS "commands/undefined.cpp"
    SRCS "commands/status.cpp"
    SRCS "commands/timeout.cpp"
    SRCS "commands/hardware.cpp"
    SRCS "display.cpp"
    SRCS "webserver.cpp"
    SRCS "clock.cpp"
    SRCS "led.cpp"
    SRCS "buttons.cpp"
    SRCS "utilities.cpp"
    SRCS "main.cpp"
    SRCS "../generated-version.h"

    EMBED_TXTFILES "../wic64-net.pem"

    REQUIRES "wic64"
    REQUIRES "esp-tls" # needs to be included *before* arduino, else arduino hijacks esp_tls.h
    REQUIRES "arduino"
    PRIV_REQUIRES "tcp_transport"
    REQUIRES "nghttp" # http_parser.h, used by esp_http_client
    REQUIRES "Adafruit-GFX-Library"
    REQUIRES "Adafruit_BusIO"
    REQUIRES "Adafruit_SSD1306"
    REQUIRES "OneButtonComponent"
)

# Keep this private to the HTTP reader. The ESP32 ROM compressor has a
# fixed workspace too large for WiC64 alongside Wi-Fi and TLS.
include(FetchContent)
FetchContent_Declare(wic64_zlib
    URL https://zlib.net/fossils/zlib-1.4.tar.gz https://zlib.net/zlib-1.4.tar.gz
    URL_HASH SHA256=02dd159783677a749c04adbdd02b55b8a2bcc7e054f51b76b549199a916ad584)
FetchContent_GetProperties(wic64_zlib)
if(NOT wic64_zlib_POPULATED)
    FetchContent_Populate(wic64_zlib)
endif()
set(codec_sources "")
foreach(src adler32 deflate inflate inffast inftrees trees zutil)
    list(APPEND codec_sources "${wic64_zlib_SOURCE_DIR}/${src}.c")
endforeach()
target_sources(${COMPONENT_LIB} PRIVATE ${codec_sources})
set_source_files_properties(${codec_sources} httpBody.cpp PROPERTIES
    COMPILE_DEFINITIONS "Z_PREFIX;NO_GZIP"
    INCLUDE_DIRECTORIES "${wic64_zlib_SOURCE_DIR}"
    COMPILE_OPTIONS "-Os")
