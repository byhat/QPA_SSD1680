/**
 * @file Config.hpp
 * @brief Конфигурация плагина: JSON-файл и переменные окружения.
 */

#pragma once

#include "RefreshPolicy.hpp"
#include "Ssd1680Driver.hpp"

#include <QString>

/**
 * @struct QpaConfig
 * @brief Полная конфигурация плагина: шина, пины, панель, обновление, шрифты.
 */
struct QpaConfig
{
    QString spiDevice;           ///< путь к spidev, например /dev/spidev1.1
    int chipSelectPin = -1;      ///< CS: физический пин или -1, если CS ведёт контроллер SPI
    int dataCommandPin;          ///< DC: физический пин разъёма
    int resetPin;                ///< RST: физический пин разъёма
    int busyPin;                 ///< BUSY: физический пин разъёма
    Ssd1680Driver::Config panel; ///< вариант панели, скорость SPI, таймаут BUSY
    int rotation;                ///< поворот изображения: 0, 90, 180 или 270
    int threshold;               ///< порог яркости ч/б, 0..255
    RefreshSettings refresh;     ///< режим и пороги обновления
    bool sleepOnExit = true;     ///< переводить панель в deep sleep при выходе
    QString frameDump;           ///< файл PBM для последнего кадра; пусто = не писать
    QString fontDir;             ///< каталог шрифтов; пустая строка = fontconfig
    bool mouseEnabled = true;    ///< читать мышь и доставлять события
    bool mouseShowCursor = true; ///< рисовать программный курсор
    QString mouseDevice;         ///< evdev-устройство мыши; пустая строка = автопоиск
    bool keyboardEnabled = true; ///< читать клавиатуру и доставлять события
    QString keyboardDevice;      ///< evdev-устройство клавиатуры; пустая строка = автопоиск
};

/**
 * @brief Собирает конфигурацию: встроенные значения + JSON + переменные окружения.
 *
 * JSON ищется в первом существующем месте: $QPA_SSD1680_CONFIG,
 * ./qpa_ssd1680.json, /etc/qpa_ssd1680.json, /usr/local/etc/qpa_ssd1680.json,
 * /usr/local/share/qpa_ssd1680/qpa_ssd1680.json, /usr/share/qpa_ssd1680/
 * qpa_ssd1680.json. Отсутствие файла не ошибка. Значения вне допустимого
 * диапазона заменяются значениями по умолчанию с предупреждением.
 * Переменные QT_SPI_DEV, QT_SPI_SPEED, QT_SPI_GPIO_CS/DC/RST/BUSY,
 * QT_MOUSE_DEV и QPA_SSD1680_FRAME_DUMP имеют приоритет над JSON.
 * @return итоговая конфигурация
 */
QpaConfig loadQpaConfig();
