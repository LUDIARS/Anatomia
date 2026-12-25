#include "common/js/gzip.hpp"

#define ZLIB_CONST
#include <zlib.h>

#include <algorithm>
#include <array>
#include <bit>
#include <limits>

namespace anatomia::js {
namespace {
constexpr int kGzipWindow = MAX_WBITS + 16;
constexpr std::size_t kChunk = 32 * 1024;
using Result = Expected<std::string, GzipError>;

struct Stream {
    z_stream state{};
    int (*finish)(z_streamp) = nullptr;

    Stream() = default;
    Stream(const Stream&) = delete;
    Stream& operator=(const Stream&) = delete;
    Stream(Stream&&) = delete;
    Stream& operator=(Stream&&) = delete;
    ~Stream() noexcept {
        if (finish) finish(&state);
    }

    bool has_member(std::string_view& input) noexcept {
        supply(input);
        return state.avail_in != 0 && *state.next_in != 0;
    }

    void supply(std::string_view& input) noexcept {
        if (state.avail_in || input.empty()) return;
        const auto count = std::min<std::size_t>(input.size(), std::numeric_limits<uInt>::max());
        state.next_in = std::bit_cast<const Bytef*>(input.data());
        state.avail_in = static_cast<uInt>(count);
        input.remove_prefix(count);
    }
};

// Feed zlib in bounded chunks and drain the gzip trailer before returning.
Result compress(std::string_view input) {
    Stream stream;
    auto& z = stream.state;
    const int init =
        deflateInit2(&z, Z_DEFAULT_COMPRESSION, Z_DEFLATED, kGzipWindow, 8, Z_DEFAULT_STRATEGY);
    if (init != Z_OK)
        return Unexpected{init == Z_MEM_ERROR ? GzipError::ResourceLimit
                                              : GzipError::CompressionFailed};
    stream.finish = deflateEnd;
    std::string output;
    std::array<Bytef, kChunk> block{};
    for (;;) {
        stream.supply(input);
        z.next_out = block.data();
        z.avail_out = kChunk;
        const int status = deflate(&z, input.empty() ? Z_FINISH : Z_NO_FLUSH);
        if (status == Z_MEM_ERROR) return Unexpected{GzipError::ResourceLimit};
        if (status != Z_OK && status != Z_STREAM_END)
            return Unexpected{GzipError::CompressionFailed};
        output.append(std::bit_cast<const char*>(block.data()), kChunk - z.avail_out);
        if (status == Z_STREAM_END) return output;
    }
}

// Check the output budget before every append, including across member boundaries.
Result decompress(std::string_view input, std::size_t limit) {
    Stream stream;
    auto& z = stream.state;
    if (inflateInit2(&z, kGzipWindow) != Z_OK) return Unexpected{GzipError::ResourceLimit};
    stream.finish = inflateEnd;
    std::string output;
    std::array<Bytef, kChunk> block{};
    for (;;) {
        stream.supply(input);
        z.next_out = block.data();
        z.avail_out = kChunk;
        const int status = inflate(&z, Z_NO_FLUSH);
        if (status == Z_MEM_ERROR) return Unexpected{GzipError::ResourceLimit};
        if (status != Z_OK && status != Z_STREAM_END) return Unexpected{GzipError::InvalidData};
        const auto count = kChunk - z.avail_out;
        if (count > limit - output.size()) return Unexpected{GzipError::OutputTooLarge};
        output.append(std::bit_cast<const char*>(block.data()), count);
        if (status != Z_STREAM_END) continue;
        // As in node:zlib, read concatenated members until EOF or zero padding.
        if (!stream.has_member(input)) return output;
        if (inflateReset(&z) != Z_OK) return Unexpected{GzipError::ResourceLimit};
    }
}
} // namespace

std::string_view to_string(GzipError error) noexcept {
    switch (error) {
        case GzipError::InvalidData: return "InvalidData";
        case GzipError::OutputTooLarge: return "OutputTooLarge";
        case GzipError::ResourceLimit: return "ResourceLimit";
        case GzipError::CompressionFailed: return "CompressionFailed";
    }
    return "UnknownGzipError";
}

Result gzip(std::string_view bytes) noexcept {
    try {
        return compress(bytes);
    } catch (...) {
        return Unexpected{GzipError::ResourceLimit};
    }
}

Result gunzip(std::string_view compressed, std::size_t max_output_length) noexcept {
    try {
        return decompress(compressed, max_output_length);
    } catch (...) {
        return Unexpected{GzipError::ResourceLimit};
    }
}
} // namespace anatomia::js
