#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

// Запис PNG без сторонніх бібліотек (знімок графіка)
// deflate тут у найпростішому варіанті: блоки без стиснення (stored) до 65535 байтів

namespace PngFile {

// CRC-32: побітове ділення на многочлен 0xEDB88320
inline std::uint32_t crc32(const std::uint8_t* data, std::size_t size, std::uint32_t crc = 0) {
    crc = ~crc;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ ((crc & 1u) ? 0xEDB88320u : 0u);
    }
    return ~crc;
}

// Adler-32 (кінець потоку zlib): дві суми за модулем 65521
inline std::uint32_t adler32(const std::uint8_t* data, std::size_t size) {
    std::uint32_t a = 1, b = 0;
    for (std::size_t i = 0; i < size; ++i) {
        a = (a + data[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16) | a;
}

inline void putU32(std::vector<std::uint8_t>& out, std::uint32_t v) { // старший байт перший
    out.push_back(static_cast<std::uint8_t>(v >> 24));
    out.push_back(static_cast<std::uint8_t>(v >> 16));
    out.push_back(static_cast<std::uint8_t>(v >> 8));
    out.push_back(static_cast<std::uint8_t>(v));
}

// Блок PNG: довжина даних, назва з 4 літер, дані, CRC-32 назви й даних
inline void putChunk(std::vector<std::uint8_t>& out, const char* name, const std::vector<std::uint8_t>& data) {
    putU32(out, static_cast<std::uint32_t>(data.size()));
    std::vector<std::uint8_t> body(name, name + 4);
    body.insert(body.end(), data.begin(), data.end());
    out.insert(out.end(), body.begin(), body.end());
    putU32(out, crc32(body.data(), body.size()));
}

// rgb: рядки згори вниз, 3 байти на піксель. Порожньо, якщо розміри хибні
inline std::vector<std::uint8_t> encode(const std::vector<std::uint8_t>& rgb, int width, int height) {
    std::vector<std::uint8_t> out;
    if (width <= 0 || height <= 0 || rgb.size() != static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3u) return out;

    const std::uint8_t signature[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    out.assign(signature, signature + 8);

    std::vector<std::uint8_t> header;
    putU32(header, static_cast<std::uint32_t>(width));
    putU32(header, static_cast<std::uint32_t>(height));
    header.insert(header.end(), { 8, 2, 0, 0, 0 }); // 8 бітів на канал, тип 2 = RGB, решта стандартні
    putChunk(out, "IHDR", header);

    // перед кожним рядком байт фільтра 0 (пікселі як є)
    const std::size_t rowBytes = static_cast<std::size_t>(width) * 3u;
    std::vector<std::uint8_t> raw;
    raw.reserve((rowBytes + 1u) * static_cast<std::size_t>(height));
    for (int y = 0; y < height; ++y) {
        raw.push_back(0);
        raw.insert(raw.end(), rgb.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(y) * rowBytes),
                   rgb.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(y + 1) * rowBytes));
    }

    // потік zlib: 2 байти заголовка, блоки без стиснення, Adler-32
    std::vector<std::uint8_t> z = { 0x78, 0x01 };
    std::size_t pos = 0;
    do {
        const std::size_t len = std::min<std::size_t>(65535u, raw.size() - pos);
        z.push_back(pos + len == raw.size() ? 1 : 0); // 1 = останній блок
        z.push_back(static_cast<std::uint8_t>(len & 0xFF));
        z.push_back(static_cast<std::uint8_t>(len >> 8));
        z.push_back(static_cast<std::uint8_t>(~len & 0xFF));
        z.push_back(static_cast<std::uint8_t>((~len >> 8) & 0xFF));
        z.insert(z.end(), raw.begin() + static_cast<std::ptrdiff_t>(pos), raw.begin() + static_cast<std::ptrdiff_t>(pos + len));
        pos += len;
    } while (pos < raw.size());
    putU32(z, adler32(raw.data(), raw.size()));
    putChunk(out, "IDAT", z);
    putChunk(out, "IEND", {});
    return out;
}

} // namespace PngFile
