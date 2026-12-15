/**
 * @file EpdImage.cpp
 * @brief Реализация подготовки изображения: порог, сравнение, упаковка в RAM.
 */

#include "EpdImage.hpp"

#include <cstring>

namespace
{

/**
 * @brief Маска значащих битов в последнем байте строки.
 * @param width ширина кадра в пикселях
 * @return маска: единицы в позициях пикселей, нули в заполнении
 */
std::uint8_t lastByteMask(int width)
{
    const int rest = width % 8;
    return rest == 0 ? 0xFF : static_cast<std::uint8_t>(0xFFu << (8 - rest));
}

/**
 * @brief Яркость RGB565 (RRRRRGGGGGGBBBBB) по шкале 0..255.
 * @param pixel пиксель в нативном порядке uint16_t
 */
std::uint8_t luma(std::uint16_t pixel)
{
    const unsigned red = (pixel >> 11) & 0x1F;
    const unsigned green = (pixel >> 5) & 0x3F;
    const unsigned blue = pixel & 0x1F;
    // расширение до 8 бит с повторением старших бит, как у QImage
    const unsigned r8 = (red << 3) | (red >> 2);
    const unsigned g8 = (green << 2) | (green >> 4);
    const unsigned b8 = (blue << 3) | (blue >> 2);
    return static_cast<std::uint8_t>((r8 * 19595 + g8 * 38470 + b8 * 7471) >> 16);
}

} // namespace

void fillMono(std::uint8_t *mono, int strideBytes, int width, int height, bool white)
{
    const int used = (width + 7) / 8;
    const std::uint8_t value = white ? 0xFF : 0x00;
    for (int y = 0; y < height; ++y) {
        std::uint8_t *row = mono + y * strideBytes;
        std::memset(row, value, static_cast<std::size_t>(used));
        row[used - 1] &= lastByteMask(width);
        std::memset(row + used, 0, static_cast<std::size_t>(strideBytes - used));
    }
}

void setMonoPixel(std::uint8_t *mono, int strideBytes, int x, int y, bool white)
{
    if (x < 0 || y < 0) {
        return;
    }
    std::uint8_t &byte = mono[y * strideBytes + x / 8];
    const std::uint8_t bit = static_cast<std::uint8_t>(0x80u >> (x % 8));
    if (white) {
        byte |= bit;
    } else {
        byte &= static_cast<std::uint8_t>(~bit);
    }
}

void toMono(const std::uint16_t *rgb, int rgbStrideBytes, int width, int height,
            std::uint8_t threshold, std::uint8_t *mono, int strideBytes)
{
    const int stridePixels = rgbStrideBytes / 2;
    const int used = (width + 7) / 8;
    const std::uint8_t mask = lastByteMask(width);
    for (int y = 0; y < height; ++y) {
        const std::uint16_t *sourceRow = rgb + y * stridePixels;
        std::uint8_t *row = mono + y * strideBytes;
        for (int x = 0; x < width; ++x) {
            const int byte = x / 8;
            if (x % 8 == 0) {
                row[byte] = 0;
            }
            if (luma(sourceRow[x]) >= threshold) {
                row[byte] |= static_cast<std::uint8_t>(0x80u >> (x % 8));
            }
        }
        row[used - 1] &= mask;
        std::memset(row + used, 0, static_cast<std::size_t>(strideBytes - used));
    }
}

std::size_t countChanged(const std::uint8_t *first, const std::uint8_t *second,
                         int width, int height, int strideBytes)
{
    const std::size_t used = static_cast<std::size_t>((width + 7) / 8);
    std::size_t changed = 0;
    for (int y = 0; y < height; ++y) {
        const std::uint8_t *a = first + y * strideBytes;
        const std::uint8_t *b = second + y * strideBytes;
        for (std::size_t i = 0; i < used; ++i) {
            changed += static_cast<std::size_t>(__builtin_popcount(a[i] ^ b[i]));
        }
    }
    return changed;
}

void packToRam(const std::uint8_t *mono, int strideBytes, int rotation, std::uint8_t *ram)
{
    std::memset(ram, 0, EpdRam::kSize);

    // размеры кадра в экранных координатах: 90 и 270 - альбом, 0 и 180 - портрет
    const bool landscape = rotation == 90 || rotation == 270;
    const int width = landscape ? EpdRam::kHeight : EpdRam::kWidth;
    const int height = landscape ? EpdRam::kWidth : EpdRam::kHeight;

    for (int y = 0; y < height; ++y) {
        const std::uint8_t *row = mono + y * strideBytes;
        for (int x = 0; x < width; ++x) {
            const bool white = ((row[x / 8] >> (7 - x % 8)) & 1) != 0;
            if (!white) {
                continue;
            }
            // формулы Paint_SetPixel производителя: (X, Y) - координаты памяти
            int ramX = 0;
            int ramY = 0;
            switch (rotation) {
            case 90:
                ramX = EpdRam::kWidth - y - 1;
                ramY = x;
                break;
            case 180:
                ramX = EpdRam::kWidth - x - 1;
                ramY = EpdRam::kHeight - y - 1;
                break;
            case 270:
                ramX = y;
                ramY = EpdRam::kHeight - x - 1;
                break;
            default: // 0
                ramX = x;
                ramY = y;
                break;
            }
            ram[ramX / 8 + ramY * EpdRam::kStride] |=
                static_cast<std::uint8_t>(0x80u >> (ramX % 8));
        }
    }
}
