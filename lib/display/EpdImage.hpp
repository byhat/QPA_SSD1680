/**
 * @file EpdImage.hpp
 * @brief Подготовка изображения к выводу на панель: ч/б порог, сравнение кадров, упаковка в RAM.
 */

#pragma once

#include <cstddef>
#include <cstdint>

/**
 * @namespace EpdRam
 * @brief Геометрия памяти панели: 122 столбца на 250 строк.
 */
namespace EpdRam
{

constexpr int kWidth = 122;                 ///< столбцов памяти
constexpr int kHeight = 250;                ///< строк памяти
constexpr int kStride = (kWidth + 7) / 8;   ///< байт на строку памяти
constexpr std::size_t kSize = static_cast<std::size_t>(kStride) * kHeight; ///< размер RAM-образа, байт

} // namespace EpdRam

/**
 * @brief Число байт в строке однобитного кадра.
 * @param width ширина кадра в пикселях
 * @return байт на строку
 */
constexpr int monoStride(int width)
{
    return (width + 7) / 8;
}

/**
 * @brief Заполняет однобитный кадр одним цветом.
 *
 * Биты заполнения конца строки остаются нулевыми, как требует countChanged.
 * @param mono буфер кадра
 * @param strideBytes шаг строки кадра в байтах
 * @param width ширина в пикселях
 * @param height высота в пикселях
 * @param white true = белый, false = чёрный
 */
void fillMono(std::uint8_t *mono, int strideBytes, int width, int height, bool white);

/**
 * @brief Ставит пиксель однобитного кадра.
 * @param mono буфер кадра
 * @param strideBytes шаг строки кадра в байтах
 * @param x столбец
 * @param y строка
 * @param white true = белый, false = чёрный
 */
void setMonoPixel(std::uint8_t *mono, int strideBytes, int x, int y, bool white);

/**
 * @brief Переводит кадр RGB565 в однобитный по порогу яркости.
 *
 * Пиксели RGB565 - нативный uint16_t (как QImage::Format_RGB16), шаг
 * строки задаётся в байтах. Яркость не ниже порога даёт белый (1), ниже
 * порога - чёрный (0). Биты заполнения конца строки кадра обнуляются.
 * @param rgb буфер кадра RGB565
 * @param rgbStrideBytes шаг строки кадра RGB565 в байтах
 * @param width ширина в пикселях
 * @param height высота в пикселях
 * @param threshold порог яркости 0..255
 * @param mono выходной однобитный кадр
 * @param strideBytes шаг строки выходного кадра в байтах
 */
void toMono(const std::uint16_t *rgb, int rgbStrideBytes, int width, int height,
            std::uint8_t threshold, std::uint8_t *mono, int strideBytes);

/**
 * @brief Считает пиксели, различающиеся в двух однобитных кадрах одного размера.
 *
 * Биты заполнения конца строки в обоих кадрах должны быть нулевыми (так
 * делают fillMono и toMono), иначе они попадут в счёт.
 * @param first первый кадр
 * @param second второй кадр
 * @param width ширина в пикселях
 * @param height высота в пикселях
 * @param strideBytes шаг строки кадра в байтах
 * @return число изменившихся пикселей
 */
std::size_t countChanged(const std::uint8_t *first, const std::uint8_t *second,
                         int width, int height, int strideBytes);

/**
 * @brief Упаковывает однобитный кадр в RAM-образ панели с поворотом.
 *
 * Ориентация повторяет Paint_SetPixel из демонстрационного кода
 * производителя. Кадр 250x122 подаётся с поворотом 90 или 270, кадр
 * 122x250 - с поворотом 0 или 180.
 * @param mono однобитный кадр
 * @param strideBytes шаг строки кадра в байтах
 * @param rotation поворот: 0, 90, 180 или 270
 * @param ram выходной буфер размером EpdRam::kSize
 */
void packToRam(const std::uint8_t *mono, int strideBytes, int rotation, std::uint8_t *ram);
