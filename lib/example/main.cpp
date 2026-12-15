/**
 * @file main.cpp
 * @brief Демонстрация и диагностика e-paper панели 2.13": тестовый узор,
 *        счётчик частичным refresh и deep sleep.
 *
 * Слои собираются здесь: SpidevBus, WiringGpioLine (DC и RST) и
 * WiringGpioInput (BUSY) передаются в Ssd1680Driver по ссылке. Кадр
 * собирается однобитным, упаковывается в RAM-образ функциями EpdImage и
 * отдаётся драйверу через display() - тот же контракт, что у QPA-плагина.
 *
 * Запуск: ssd1680-example [v2|v3|v4] [0|90|180|270]. Вариант по умолчанию
 * V4, поворот 90.
 *
 * В журнал выводится время каждой операции. Полный refresh реальной панели
 * занимает около двух секунд, частичный - доли секунды: если все операции
 * завершаются почти мгновенно, панель не отвечает по BUSY.
 *
 * Узор: рамка по краям, чёрный квадрат слева сверху (по нему видна
 * зеркальность), шахматная доска справа, стрелка вверх слева снизу (по ней
 * видна ориентация) и пустая рамка счётчика справа снизу.
 */

#include "EpdImage.hpp"
#include "Ssd1680Driver.hpp"
#include "SpidevBus.hpp"
#include "WiringGpioInput.hpp"
#include "WiringGpioLine.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

/// Путь к SPI-устройству панели: SPI1, аппаратный CS1 (пин 24, PH9).
constexpr const char *kSpiDevice = "/dev/spidev1.1";

/// Физические пины разъёма Orange Pi Zero 3 (wiringPiSetupPhys).
constexpr int kDataCommandPin = 22; ///< PC7
constexpr int kResetPin = 18;       ///< PC14
constexpr int kBusyPin = 16;        ///< PC15

/// Параметры панели по умолчанию: вариант V4, SPI 4 МГц, ожидание BUSY до 15 с.
constexpr Ssd1680Driver::Config kPanelConfig = {
    Ssd1680Driver::Variant::V4, 4'000'000, 15'000
};

/// Число частичных обновлений счётчиком.
constexpr int kPartialUpdates = 10;

/// Пауза между частичными обновлениями, мс.
constexpr int kPartialPauseMs = 500;

/// Отступ узора от краёв экрана и от рамки.
constexpr int kMargin = 12;

/// Сторона клетки шахматной доски.
constexpr int kCheckerCell = 8;

/// Шрифт 5x7 для цифр счётчика: по 7 строк из 5 битов, старший бит - левый столбец.
constexpr std::uint8_t kDigitGlyphs[10][7] = {
    {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}, // 0
    {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}, // 1
    {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}, // 2
    {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}, // 3
    {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, // 4
    {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}, // 5
    {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, // 6
    {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}, // 7
    {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, // 8
    {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}, // 9
};

/// Прямоугольник в экранных координатах.
struct Rect
{
    int x;      ///< левый край
    int y;      ///< верхний край
    int width;  ///< ширина
    int height; ///< высота
};

/// Геометрия узора в экранных координатах.
struct Layout
{
    int width;          ///< ширина экрана
    int height;         ///< высота экрана
    Rect square;        ///< чёрный квадрат слева сверху
    Rect checker;       ///< шахматная доска справа сверху
    int arrowX;         ///< ось стрелки
    int arrowTop;       ///< остриё стрелки
    int arrowNeck;      ///< низ наконечника, начало древка
    int arrowBottom;    ///< низ древка
    int arrowHalfWidth; ///< полуширина наконечника
    Rect counterBox;    ///< рамка счётчика
    int counterScale;   ///< размер пикселя шрифта
};

/**
 * @brief Вычисляет геометрию узора для поворота.
 * @param rotation поворот: 0, 90, 180 или 270
 */
Layout makeLayout(int rotation)
{
    const bool landscape = rotation == 90 || rotation == 270;
    Layout layout;
    layout.width = landscape ? EpdRam::kHeight : EpdRam::kWidth;
    layout.height = landscape ? EpdRam::kWidth : EpdRam::kHeight;

    const int innerWidth = layout.width - 2 * kMargin;
    const int innerHeight = layout.height - 2 * kMargin;
    const int halfWidth = innerWidth / 2;
    // верхний ряд (квадрат и доска) занимает две пятые высоты, нижний - стрелка и счётчик
    const int bandHeight = innerHeight * 2 / 5;

    layout.square.width = layout.square.height = std::min(halfWidth - 8, bandHeight);
    layout.square.x = kMargin;
    layout.square.y = kMargin;

    layout.checker.x = kMargin + halfWidth + 4;
    layout.checker.y = kMargin;
    layout.checker.width = layout.width - kMargin - layout.checker.x;
    layout.checker.height = bandHeight;

    layout.arrowX = layout.width / 4;
    layout.arrowTop = kMargin + bandHeight + 8;
    layout.arrowBottom = layout.height - kMargin;
    layout.arrowNeck = layout.arrowTop + (layout.arrowBottom - layout.arrowTop) * 3 / 5;
    layout.arrowHalfWidth = std::min(layout.arrowX - kMargin,
                                     layout.arrowBottom - layout.arrowTop);

    layout.counterBox.x = layout.width / 2 + 4;
    layout.counterBox.y = layout.arrowTop;
    layout.counterBox.width = layout.width - kMargin - layout.counterBox.x;
    layout.counterBox.height = layout.height - kMargin - layout.counterBox.y;
    layout.counterScale = landscape ? 4 : 3;
    return layout;
}

/**
 * @brief Заполняет прямоугольник кадра одним цветом.
 * @param mono буфер кадра
 * @param strideBytes шаг строки кадра в байтах
 * @param rect прямоугольник
 * @param white true = белый, false = чёрный
 */
void fillRect(std::uint8_t *mono, int strideBytes, const Rect &rect, bool white)
{
    for (int y = rect.y; y < rect.y + rect.height; ++y) {
        for (int x = rect.x; x < rect.x + rect.width; ++x) {
            setMonoPixel(mono, strideBytes, x, y, white);
        }
    }
}

/**
 * @brief Рисует рамку по краям экрана.
 * @param mono буфер кадра
 * @param strideBytes шаг строки кадра в байтах
 * @param layout геометрия узора
 */
void drawFrame(std::uint8_t *mono, int strideBytes, const Layout &layout)
{
    const int edge = 2;
    const int thickness = 3;
    fillRect(mono, strideBytes, {edge, edge, layout.width - 2 * edge, thickness}, false);
    fillRect(mono, strideBytes, {edge, layout.height - edge - thickness,
                                 layout.width - 2 * edge, thickness}, false);
    fillRect(mono, strideBytes, {edge, edge, thickness, layout.height - 2 * edge}, false);
    fillRect(mono, strideBytes, {layout.width - edge - thickness, edge,
                                 thickness, layout.height - 2 * edge}, false);
}

/**
 * @brief Рисует шахматную доску из целых клеток.
 * @param mono буфер кадра
 * @param strideBytes шаг строки кадра в байтах
 * @param area область доски
 */
void drawCheckerboard(std::uint8_t *mono, int strideBytes, const Rect &area)
{
    const int columns = area.width / kCheckerCell;
    const int rows = area.height / kCheckerCell;
    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < columns; ++column) {
            const bool black = (row + column) % 2 == 0;
            if (black) {
                fillRect(mono, strideBytes,
                         {area.x + column * kCheckerCell, area.y + row * kCheckerCell,
                          kCheckerCell, kCheckerCell}, false);
            }
        }
    }
}

/**
 * @brief Рисует стрелку остриём вверх: треугольный наконечник и древко.
 * @param mono буфер кадра
 * @param strideBytes шаг строки кадра в байтах
 * @param layout геометрия узора
 */
void drawArrow(std::uint8_t *mono, int strideBytes, const Layout &layout)
{
    const int headHeight = layout.arrowNeck - layout.arrowTop;
    for (int y = layout.arrowTop; y < layout.arrowNeck; ++y) {
        // от острия к основанию полуширина растёт линейно
        const int half = (y - layout.arrowTop) * layout.arrowHalfWidth / headHeight;
        fillRect(mono, strideBytes, {layout.arrowX - half, y, 2 * half + 1, 1}, false);
    }
    const int stemHalfWidth = std::max(2, layout.arrowHalfWidth / 4);
    fillRect(mono, strideBytes, {layout.arrowX - stemHalfWidth, layout.arrowNeck,
                                 2 * stemHalfWidth + 1, layout.arrowBottom - layout.arrowNeck},
             false);
}

/**
 * @brief Рисует число шрифтом 5x7; левый верхний угол - позиция первой цифры.
 * @param mono буфер кадра
 * @param strideBytes шаг строки кадра в байтах
 * @param x левый край числа
 * @param y верхний край числа
 * @param scale размер пикселя шрифта
 * @param value число от 0 до 99
 */
void drawNumber(std::uint8_t *mono, int strideBytes, int x, int y, int scale, int value)
{
    const std::string digits = std::to_string(value);
    int penX = x;
    for (const char digit : digits) {
        const std::uint8_t *glyph = kDigitGlyphs[digit - '0'];
        for (int row = 0; row < 7; ++row) {
            for (int column = 0; column < 5; ++column) {
                if ((glyph[row] >> (4 - column)) & 1) {
                    fillRect(mono, strideBytes, {penX + column * scale, y + row * scale,
                                                 scale, scale}, false);
                }
            }
        }
        penX += 6 * scale;
    }
}

/**
 * @brief Рисует тестовый узор: рамку, квадрат, доску, стрелку и рамку счётчика.
 * @param mono буфер кадра, уже заполненный белым
 * @param strideBytes шаг строки кадра в байтах
 * @param layout геометрия узора
 */
void drawTestPattern(std::uint8_t *mono, int strideBytes, const Layout &layout)
{
    drawFrame(mono, strideBytes, layout);
    fillRect(mono, strideBytes, layout.square, false);
    drawCheckerboard(mono, strideBytes, layout.checker);
    drawArrow(mono, strideBytes, layout);
    // рамка счётчика: контур в один пиксель, внутри белый
    fillRect(mono, strideBytes, layout.counterBox, false);
    fillRect(mono, strideBytes, {layout.counterBox.x + 2, layout.counterBox.y + 2,
                                 layout.counterBox.width - 4, layout.counterBox.height - 4},
             true);
}

/**
 * @brief Стирает счётчик и рисует новое число в центре рамки.
 * @param mono буфер кадра с тестовым узором
 * @param strideBytes шаг строки кадра в байтах
 * @param layout геометрия узора
 * @param value число от 1 до 99
 */
void drawCounter(std::uint8_t *mono, int strideBytes, const Layout &layout, int value)
{
    const int scale = layout.counterScale;
    const int digitCount = value >= 10 ? 2 : 1;
    const int numberWidth = (6 * digitCount - 1) * scale;
    const int numberHeight = 7 * scale;
    fillRect(mono, strideBytes, {layout.counterBox.x + 2, layout.counterBox.y + 2,
                                 layout.counterBox.width - 4, layout.counterBox.height - 4},
             true);
    drawNumber(mono, strideBytes,
               layout.counterBox.x + (layout.counterBox.width - numberWidth) / 2,
               layout.counterBox.y + (layout.counterBox.height - numberHeight) / 2,
               scale, value);
}

/// @brief Параметры запуска.
struct Options
{
    Ssd1680Driver::Variant variant = Ssd1680Driver::Variant::V4; ///< вариант панели
    int rotation = 90;                                           ///< поворот
};

/**
 * @brief Разбирает аргументы командной строки.
 * @param argc число аргументов
 * @param argv аргументы
 * @param options заполненные параметры
 * @return false, если аргументы недопустимы
 */
bool parseOptions(int argc, char **argv, Options &options)
{
    if (argc > 3) {
        return false;
    }
    if (argc >= 2) {
        const std::string variant = argv[1];
        if (variant == "v2") {
            options.variant = Ssd1680Driver::Variant::V2;
        } else if (variant == "v3") {
            options.variant = Ssd1680Driver::Variant::V3;
        } else if (variant == "v4") {
            options.variant = Ssd1680Driver::Variant::V4;
        } else {
            return false;
        }
    }
    if (argc == 3) {
        const std::string rotation = argv[2];
        if (rotation != "0" && rotation != "90" && rotation != "180" && rotation != "270") {
            return false;
        }
        options.rotation = std::stoi(rotation);
    }
    return true;
}

/**
 * @brief Печатает подсказку по запуску.
 * @param program имя программы
 */
void printUsage(const char *program)
{
    std::cerr << "Использование: " << program << " [v2|v3|v4] [0|90|180|270]" << std::endl;
    std::cerr << "  v2, v3, v4 - вариант панели (по умолчанию v4);" << std::endl;
    std::cerr << "  0, 90, 180, 270 - поворот изображения (по умолчанию 90)." << std::endl;
}

/**
 * @brief Выполняет действие и печатает его длительность.
 * @param what название операции
 * @param action действие
 */
template <typename Action>
void timed(const std::string &what, Action action)
{
    const auto start = Clock::now();
    action();
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start);
    std::cout << what << ": " << elapsed.count() << " мс" << std::endl;
}

/**
 * @brief Печатает пойманное исключение и возвращает код ошибки.
 * @param error перехваченное исключение
 * @return код процесса 1
 */
int reportError(const std::exception &error)
{
    std::cerr << "ssd1680-example: " << error.what() << std::endl;
    return 1;
}

} // namespace

int main(int argc, char **argv)
{
    Options options;
    if (!parseOptions(argc, argv, options)) {
        printUsage(argv[0]);
        return 1;
    }
    const Layout layout = makeLayout(options.rotation);
    std::cout << "ssd1680-example: вариант V" << static_cast<int>(options.variant) + 2
              << ", поворот " << options.rotation << ", экран " << layout.width << "x"
              << layout.height << std::endl;

    try {
        SpidevBus spiBus(kSpiDevice);
        WiringGpioLine dataCommand(kDataCommandPin);
        WiringGpioLine reset(kResetPin);
        WiringGpioInput busy(kBusyPin);

        Ssd1680Driver::Config config = kPanelConfig;
        config.variant = options.variant;
        Ssd1680Driver driver(spiBus, dataCommand, reset, busy, config);

        const int stride = monoStride(layout.width);
        std::vector<std::uint8_t> mono(static_cast<std::size_t>(stride) * layout.height, 0);
        std::vector<std::uint8_t> ram(EpdRam::kSize, 0);

        timed("инициализация: белый экран полным refresh", [&] { driver.initialize(); });
        std::cout << "BUSY после инициализации: "
                  << (busy.read() ? "высокий" : "низкий") << std::endl;

        fillMono(mono.data(), stride, layout.width, layout.height, true);
        drawTestPattern(mono.data(), stride, layout);
        packToRam(mono.data(), stride, options.rotation, ram.data());
        timed("тестовый узор полным refresh", [&] {
            driver.display(ram.data(), Ssd1680Driver::Update::Full);
        });

        // счётчик меняет только цифру в рамке справа снизу
        for (int value = 1; value <= kPartialUpdates; ++value) {
            drawCounter(mono.data(), stride, layout, value);
            packToRam(mono.data(), stride, options.rotation, ram.data());
            timed("частичный refresh, счётчик " + std::to_string(value), [&] {
                driver.display(ram.data(), Ssd1680Driver::Update::Partial);
            });
            std::this_thread::sleep_for(std::chrono::milliseconds(kPartialPauseMs));
        }

        timed("deep sleep", [&] { driver.sleep(); });
        std::cout << "готово: изображение остаётся на экране" << std::endl;
    } catch (const std::exception &error) {
        return reportError(error);
    }
    return 0;
}
