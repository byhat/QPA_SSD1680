/**
 * @file Ssd1680Driver.cpp
 * @brief Реализация драйвера SSD1680: общий скелет и три профиля панели.
 *
 * Последовательности команд и таблицы волн перенесены из кода Waveshare
 * (Pico_ePaper_Code, c/lib/e-Paper/EPD_2in13_V2.c, _V3.c, _V4.c) без
 * изменений; в комментарии у каждой указана функция-источник.
 */

#include "Ssd1680Driver.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <stdexcept>
#include <string>
#include <thread>

namespace {

/// Предел блока данных в одной транзакции: с запасом под стандартный предел spidev в 4096 байт.
constexpr std::size_t kDataChunk = 1024;

/// Период опроса BUSY, мс (как в коде производителя).
constexpr int kBusyPollMs = 10;

/// Пауза после отпускания BUSY, мс (как в коде производителя).
constexpr int kBusySettleMs = 10;

// Значения Display Update Control 2 (0x22): старшие биты загружают
// показания датчика температуры и таблицы волн, бит 4 задаёт частичный
// режим, младшие управляют тактированием и аналоговой частью.

/// Полный refresh V2 и V3: температура, таблица волн, питание включено.
constexpr std::uint8_t kUpdateFull = 0xC7;

/// Полный refresh V4: загружаются обе таблицы волн.
constexpr std::uint8_t kUpdateFullV4 = 0xF7;

/// Частичный refresh V3: без загрузки таблицы.
constexpr std::uint8_t kUpdatePartialV3 = 0x0F;

/// Частичный refresh V4: с загрузкой обеих таблиц волн.
constexpr std::uint8_t kUpdatePartialV4 = 0xFF;

/// Частичный refresh V2: питание остаётся включённым после kUpdateLoadLut.
constexpr std::uint8_t kUpdatePartialV2 = 0x0C;

/// Только загрузить температуру и таблицу волн (вход в частичный режим).
constexpr std::uint8_t kUpdateLoadLut = 0xC0;

/// Выключить тактирование и аналоговую часть перед deep sleep (V2).
constexpr std::uint8_t kUpdatePowerOff = 0xC3;

// Значения BorderWaveform (0x3C).
constexpr std::uint8_t kBorderFullV34 = 0x05;    ///< инициализация V3 и V4
constexpr std::uint8_t kBorderPartial = 0x80;   ///< частичный refresh V3 и V4
constexpr std::uint8_t kBorderFullV2 = 0x03;    ///< полный режим V2
constexpr std::uint8_t kBorderPartialV2 = 0x01; ///< частичный режим V2

// Напряжение VCOM (0x2C) для V2.
constexpr std::uint8_t kVcomFullV2 = 0x55;     ///< полный режим
constexpr std::uint8_t kVcomPartialV2 = 0x26; ///< частичный режим

/// Настройка аналогового блока V2 (0x74).
constexpr std::uint8_t kAnalogBlockV2 = 0x54;

/// Настройка цифрового блока V2 (0x7E).
constexpr std::uint8_t kDigitalBlockV2 = 0x3B;

/// Driver Output Control (0x01): 250 строк, обычное направление развёртки.
constexpr std::uint8_t kDriverOutputControl[] = {0xF9, 0x00, 0x00};

/// Data Entry Mode (0x11): запись RAM растёт по X и по Y (V3, V4).
constexpr std::uint8_t kEntryModeForward = 0x03;

/// Data Entry Mode кода производителя для V2: X убывает, Y растёт.
constexpr std::uint8_t kEntryModeV2 = 0x01;

/// Display Update Control 1 (0x21).
constexpr std::uint8_t kUpdateControl1[] = {0x00, 0x80};

/// Temperature Sensor (0x18): загрузить показания встроенного датчика.
constexpr std::uint8_t kLoadTemperature = 0x80;

/// Диапазон столбцов RAM (0x44): 0..121.
constexpr std::uint8_t kRangeX[] = {0x00, 0x0F};

/// Диапазон строк RAM (0x45) в прямом порядке: 0..249.
constexpr std::uint8_t kRangeYForward[] = {0x00, 0x00, 0xF9, 0x00};

/// Диапазон строк RAM (0x45) в порядке кода производителя для V2: 249..0.
constexpr std::uint8_t kRangeYReversed[] = {0xF9, 0x00, 0x00, 0x00};

/// Стартовый столбец RAM (0x4E): 0.
constexpr std::uint8_t kCursorX = 0x00;

/// Стартовая строка RAM (0x4F) в прямом порядке: 0.
constexpr std::uint8_t kCursorYForward[] = {0x00, 0x00};

/// Стартовая строка RAM (0x4F) в порядке кода производителя для V2: 249.
constexpr std::uint8_t kCursorYReversed[] = {0xF9, 0x00};

/// PreviousImageControl (0x37) V3: RAM ping-pong.
constexpr std::uint8_t kPreviousImageV3[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00};

/// PreviousImageControl (0x37) V2: RAM ping-pong.
constexpr std::uint8_t kPreviousImageV2[] = {
    0x00, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00};

/// Deep Sleep Mode (0x10): режим 1.
constexpr std::uint8_t kDeepSleepMode1 = 0x01;

/// Число байт таблицы волн в регистре LUT у V3.
constexpr std::size_t kV3LutSize = 153;

/// Число байт таблицы волн в регистре LUT у V2.
constexpr std::size_t kV2LutSize = 70;

/**
 * @brief Таблица волн V3 для полного обновления (WS_20_30_2IN13_V3).
 *
 * Первые 153 байта - регистр LUT, затем служебный регистр 0x3F, напряжение
 * затворов, три напряжения источников (VSH, VSH2, VSL) и VCOM.
 */
constexpr std::uint8_t kV3FullLut[] = {
    /*   0 */ 0x80, 0x4A, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /*  12 */ 0x40, 0x4A, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /*  24 */ 0x80, 0x4A, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /*  36 */ 0x40, 0x4A, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /*  48 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /*  60 */ 0x0F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0F, 0x00, 0x00, 0x0F, 0x00,
    /*  72 */ 0x00, 0x02, 0x0F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00,
    /*  84 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /*  96 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* 108 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* 120 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* 132 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* 144 */ 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x00, 0x00, 0x00, 0x22, 0x17, 0x41,
    /* 156 */ 0x00, 0x32, 0x36,
};

/**
 * @brief Таблица волн V3 для частичного обновления (WF_PARTIAL_2IN13_V3).
 *
 * Первые 153 байта - регистр LUT, затем служебный регистр 0x3F, напряжение
 * затворов, три напряжения источников (VSH, VSH2, VSL) и VCOM.
 */
constexpr std::uint8_t kV3PartialLut[] = {
    /*   0 */ 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /*  12 */ 0x80, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /*  24 */ 0x40, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /*  36 */ 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /*  48 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /*  60 */ 0x14, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00,
    /*  72 */ 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /*  84 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /*  96 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* 108 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* 120 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* 132 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* 144 */ 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x00, 0x00, 0x00, 0x22, 0x17, 0x41,
    /* 156 */ 0x00, 0x32, 0x36,
};

/**
 * @brief Таблица волн V2 для полного обновления (EPD_2IN13_V2_lut_full_update).
 *
 * Первые 70 байт - регистр LUT, затем напряжение затворов, три напряжения
 * источников (VSH, VSH2, VSL), период фиктивных строк и время затвора.
 */
constexpr std::uint8_t kV2FullLut[] = {
    /*   0 */ 0x80, 0x60, 0x40, 0x00, 0x00, 0x00, 0x00, // LUT0: BB
    /*   7 */ 0x10, 0x60, 0x20, 0x00, 0x00, 0x00, 0x00, // LUT1: BW
    /*  14 */ 0x80, 0x60, 0x40, 0x00, 0x00, 0x00, 0x00, // LUT2: WB
    /*  21 */ 0x10, 0x60, 0x20, 0x00, 0x00, 0x00, 0x00, // LUT3: WW
    /*  28 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, // VCOM

    /*  35 */ 0x03, 0x03, 0x00, 0x00, 0x02, // TP0
    /*  40 */ 0x09, 0x09, 0x00, 0x00, 0x02, // TP1
    /*  45 */ 0x03, 0x03, 0x00, 0x00, 0x02, // TP2
    /*  50 */ 0x00, 0x00, 0x00, 0x00, 0x00, // TP3
    /*  55 */ 0x00, 0x00, 0x00, 0x00, 0x00, // TP4
    /*  60 */ 0x00, 0x00, 0x00, 0x00, 0x00, // TP5
    /*  65 */ 0x00, 0x00, 0x00, 0x00, 0x00, // TP6

    /*  70 */ 0x15, 0x41, 0xA8, 0x32, 0x30, 0x0A,
};

/**
 * @brief Таблица волн V2 для частичного обновления (EPD_2IN13_V2_lut_partial_update).
 *
 * Первые 70 байт - регистр LUT, затем напряжение затворов, три напряжения
 * источников (VSH, VSH2, VSL), период фиктивных строк и время затвора.
 */
constexpr std::uint8_t kV2PartialLut[] = {
    /*   0 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, // LUT0: BB
    /*   7 */ 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, // LUT1: BW
    /*  14 */ 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, // LUT2: WB
    /*  21 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, // LUT3: WW
    /*  28 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, // VCOM

    /*  35 */ 0x0A, 0x00, 0x00, 0x00, 0x00, // TP0
    /*  40 */ 0x00, 0x00, 0x00, 0x00, 0x00, // TP1
    /*  45 */ 0x00, 0x00, 0x00, 0x00, 0x00, // TP2
    /*  50 */ 0x00, 0x00, 0x00, 0x00, 0x00, // TP3
    /*  55 */ 0x00, 0x00, 0x00, 0x00, 0x00, // TP4
    /*  60 */ 0x00, 0x00, 0x00, 0x00, 0x00, // TP5
    /*  65 */ 0x00, 0x00, 0x00, 0x00, 0x00, // TP6

    /*  70 */ 0x15, 0x41, 0xA8, 0x32, 0x30, 0x0A,
};

static_assert(sizeof(kV3FullLut) == 159, "WS_20_30_2IN13_V3: 159 байт");
static_assert(sizeof(kV3PartialLut) == 159, "WF_PARTIAL_2IN13_V3: 159 байт");
static_assert(sizeof(kV2FullLut) == 76, "EPD_2IN13_V2_lut_full_update: 76 байт");
static_assert(sizeof(kV2PartialLut) == 76, "EPD_2IN13_V2_lut_partial_update: 76 байт");

} // namespace

Ssd1680Driver::Ssd1680Driver(SpidevBus &bus, WiringGpioLine &dataCommand, WiringGpioLine &reset,
                             WiringGpioInput &busy, const Config &config,
                             WiringGpioLine *chipSelect)
    : bus_(bus)
    , dataCommand_(dataCommand)
    , reset_(reset)
    , busy_(busy)
    , chipSelect_(chipSelect)
    , config_(config)
{
    // Вариант проверяется здесь, до первого обращения к панели
    switch (config_.variant) {
    case Variant::V2:
    case Variant::V3:
    case Variant::V4:
        break;
    default:
        throw std::invalid_argument(
            "Ssd1680Driver: неизвестный вариант панели (" +
            std::to_string(static_cast<int>(config_.variant)) + "), допустимы V2, V3 и V4");
    }
    bus_.setSpeedHz(config_.speedHz);
}

void Ssd1680Driver::initialize()
{
    // экран зачищается всегда, даже если панель осталась от прошлого запуска
    std::array<std::uint8_t, EpdRam::kSize> white;
    white.fill(0xFF);
    initialized_ = false;
    fullRefresh(white.data());
    initialized_ = true;
}

void Ssd1680Driver::display(const std::uint8_t *ram, Update update)
{
    if (!initialized_) {
        throw std::logic_error("Ssd1680Driver: панель не инициализирована, нужен initialize()");
    }
    if (update == Update::Full) {
        fullRefresh(ram);
        return;
    }
    switch (config_.variant) {
    case Variant::V4:
        partialV4(ram);
        break;
    case Variant::V3:
        partialV3(ram);
        break;
    case Variant::V2:
        partialV2(ram);
        break;
    default:
        break; // вариант вне списка отсекается конструктором
    }
}

void Ssd1680Driver::sleep()
{
    if (!initialized_) {
        throw std::logic_error("Ssd1680Driver: панель не инициализирована, sleep() не нужен");
    }
    if (config_.variant == Variant::V2) {
        // EPD_2IN13_V2_Sleep: питание выключается командой, ожидания BUSY нет
        writeCommand(Command::DisplayUpdateControl2);
        writeData(kUpdatePowerOff);
        writeCommand(Command::MasterActivation);
    }
    // EPD_2in13_V3_Sleep, EPD_2in13_V4_Sleep
    writeCommand(Command::DeepSleepMode);
    writeData(kDeepSleepMode1);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    initialized_ = false;
}

void Ssd1680Driver::transfer(const std::uint8_t *data, std::size_t size)
{
    if (chipSelect_ == nullptr) {
        // CS ведёт контроллер SPI: одна передача - одна транзакция
        bus_.transfer(data, size);
        return;
    }
    chipSelect_->write(false);
    try {
        bus_.transfer(data, size);
    } catch (...) {
        chipSelect_->write(true);
        throw;
    }
    chipSelect_->write(true);
}

void Ssd1680Driver::writeCommand(Command command)
{
    const std::uint8_t byte = static_cast<std::uint8_t>(command);
    dataCommand_.write(false);
    transfer(&byte, 1);
}

void Ssd1680Driver::writeData(const std::uint8_t *data, std::size_t size)
{
    dataCommand_.write(true);
    for (std::size_t offset = 0; offset < size; offset += kDataChunk) {
        transfer(data + offset, std::min(kDataChunk, size - offset));
    }
}

void Ssd1680Driver::writeData(std::uint8_t value)
{
    writeData(&value, 1);
}

void Ssd1680Driver::writeRam(const std::uint8_t *ram)
{
    writeCommand(Command::WriteRam);
    writeData(ram, EpdRam::kSize);
}

void Ssd1680Driver::writeBothPlanes(const std::uint8_t *ram)
{
    // EPD_2in13_V4_Display_Base: текущий и предыдущий кадры совпадают
    writeCommand(Command::WriteRam);
    writeData(ram, EpdRam::kSize);
    writeCommand(Command::WritePreviousRam);
    writeData(ram, EpdRam::kSize);
}

void Ssd1680Driver::setWindowForward()
{
    // EPD_2in13_V4_SetWindows(0, 0, 121, 249), затем SetCursor(0, 0)
    writeCommand(Command::RamXRange);
    writeData(kRangeX, sizeof(kRangeX));
    writeCommand(Command::RamYRange);
    writeData(kRangeYForward, sizeof(kRangeYForward));
    writeCommand(Command::RamXCounter);
    writeData(kCursorX);
    writeCommand(Command::RamYCounter);
    writeData(kCursorYForward, sizeof(kCursorYForward));
}

void Ssd1680Driver::setWindowReversed()
{
    // EPD_2IN13_V2_Init(FULL): X 0..121, Y 249..0
    writeCommand(Command::RamXRange);
    writeData(kRangeX, sizeof(kRangeX));
    writeCommand(Command::RamYRange);
    writeData(kRangeYReversed, sizeof(kRangeYReversed));
}

void Ssd1680Driver::setCursorReversed()
{
    // EPD_2IN13_V2_Init(FULL): курсор (0, 249) задаётся в конце последовательности
    writeCommand(Command::RamXCounter);
    writeData(kCursorX);
    writeCommand(Command::RamYCounter);
    writeData(kCursorYReversed, sizeof(kCursorYReversed));
}

void Ssd1680Driver::waitIdle()
{
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(config_.busyTimeoutMs);
    const auto poll = std::chrono::milliseconds(kBusyPollMs);
    while (busy_.read()) {
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) {
            throw std::runtime_error("Ssd1680Driver: панель не освободила BUSY за " +
                                     std::to_string(config_.busyTimeoutMs) + " мс");
        }
        // пауза не выходит за предел таймаута
        std::this_thread::sleep_until(std::min(deadline, now + poll));
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(kBusySettleMs));
}

void Ssd1680Driver::activate(std::uint8_t control)
{
    // Display Update Control 2, затем Master Activation и ожидание BUSY
    writeCommand(Command::DisplayUpdateControl2);
    writeData(control);
    writeCommand(Command::MasterActivation);
    waitIdle();
}

void Ssd1680Driver::resetHardware()
{
    // EPD_2in13_V3_Reset и EPD_2in13_V4_Reset держат уровни по 20 мс,
    // EPD_2IN13_V2_Reset - по 200 мс
    const int holdMs = config_.variant == Variant::V2 ? 200 : 20;
    reset_.write(true);
    std::this_thread::sleep_for(std::chrono::milliseconds(holdMs));
    reset_.write(false);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    reset_.write(true);
    std::this_thread::sleep_for(std::chrono::milliseconds(holdMs));
}

void Ssd1680Driver::partialReset()
{
    // Reset в начале EPD_2in13_V3_Display_Partial и EPD_2in13_V4_Display_Partial
    reset_.write(false);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    reset_.write(true);
}

void Ssd1680Driver::init()
{
    switch (config_.variant) {
    case Variant::V4:
        initV4();
        break;
    case Variant::V3:
        initV3();
        break;
    case Variant::V2:
        initV2();
        break;
    default:
        break; // вариант вне списка отсекается конструктором
    }
}

void Ssd1680Driver::fullRefresh(const std::uint8_t *ram)
{
    init();
    writeBothPlanes(ram);
    activate(fullUpdateControl());
    partialMode_ = false;
}

void Ssd1680Driver::initV4()
{
    // EPD_2in13_V4_Init
    resetHardware();
    waitIdle();
    writeCommand(Command::SwReset);
    waitIdle();
    initV3V4Registers();
    waitIdle();
}

void Ssd1680Driver::initV3()
{
    // EPD_2in13_V3_Init: отличается от V4 паузой после сброса и таблицей волн
    resetHardware();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    waitIdle();
    writeCommand(Command::SwReset);
    waitIdle();
    initV3V4Registers();
    waitIdle();
    loadLutV3(kV3FullLut);
}

void Ssd1680Driver::initV3V4Registers()
{
    writeCommand(Command::DriverOutputControl);
    writeData(kDriverOutputControl, sizeof(kDriverOutputControl));
    writeCommand(Command::DataEntryMode);
    writeData(kEntryModeForward);
    setWindowForward();
    writeCommand(Command::BorderWaveform);
    writeData(kBorderFullV34);
    writeCommand(Command::DisplayUpdateControl1);
    writeData(kUpdateControl1, sizeof(kUpdateControl1));
    writeCommand(Command::TemperatureSensor);
    writeData(kLoadTemperature);
}

void Ssd1680Driver::initV2()
{
    // EPD_2IN13_V2_Init(EPD_2IN13_V2_FULL)
    resetHardware();
    waitIdle();
    writeCommand(Command::SwReset);
    waitIdle();
    writeCommand(Command::AnalogBlockControl);
    writeData(kAnalogBlockV2);
    writeCommand(Command::DigitalBlockControl);
    writeData(kDigitalBlockV2);
    writeCommand(Command::DriverOutputControl);
    writeData(kDriverOutputControl, sizeof(kDriverOutputControl));
    writeCommand(Command::DataEntryMode);
    writeData(kEntryModeV2);
    setWindowReversed();
    writeCommand(Command::BorderWaveform);
    writeData(kBorderFullV2);
    writeCommand(Command::Vcom);
    writeData(kVcomFullV2);
    // хвост таблицы: напряжение затворов, три напряжения источников,
    // период фиктивных строк и время затвора
    writeCommand(Command::GateVoltage);
    writeData(kV2FullLut[kV2LutSize]);
    writeCommand(Command::SourceVoltage);
    writeData(kV2FullLut + kV2LutSize + 1, 3);
    writeCommand(Command::DummyLinePeriod);
    writeData(kV2FullLut[kV2LutSize + 4]);
    writeCommand(Command::GateTime);
    writeData(kV2FullLut[kV2LutSize + 5]);
    writeCommand(Command::WriteLut);
    writeData(kV2FullLut, kV2LutSize);
    setCursorReversed();
    waitIdle();
}

void Ssd1680Driver::initV2Partial()
{
    // EPD_2IN13_V2_Init(EPD_2IN13_V2_PART): начинается с аппаратного сброса
    resetHardware();
    writeCommand(Command::Vcom);
    writeData(kVcomPartialV2);
    waitIdle();
    writeCommand(Command::WriteLut);
    writeData(kV2PartialLut, kV2LutSize);
    writeCommand(Command::PreviousImageControl);
    writeData(kPreviousImageV2, sizeof(kPreviousImageV2));
    activate(kUpdateLoadLut);
    writeCommand(Command::BorderWaveform);
    writeData(kBorderPartialV2);
}

void Ssd1680Driver::partialV4(const std::uint8_t *ram)
{
    // EPD_2in13_V4_Display_Partial
    partialReset();
    writeCommand(Command::BorderWaveform);
    writeData(kBorderPartial);
    writeCommand(Command::DriverOutputControl);
    writeData(kDriverOutputControl, sizeof(kDriverOutputControl));
    writeCommand(Command::DataEntryMode);
    writeData(kEntryModeForward);
    setWindowForward();
    writeRam(ram);
    activate(kUpdatePartialV4);
}

void Ssd1680Driver::partialV3(const std::uint8_t *ram)
{
    // EPD_2in13_V3_Display_Partial
    partialReset();
    loadLutV3(kV3PartialLut);
    writeCommand(Command::PreviousImageControl);
    writeData(kPreviousImageV3, sizeof(kPreviousImageV3));
    writeCommand(Command::BorderWaveform);
    writeData(kBorderPartial);
    activate(kUpdateLoadLut);
    setWindowForward();
    writeRam(ram);
    activate(kUpdatePartialV3);
}

void Ssd1680Driver::partialV2(const std::uint8_t *ram)
{
    // EPD_2IN13_V2_DisplayPart; в режим панель вводит Init(PART) один раз
    if (!partialMode_) {
        initV2Partial();
        partialMode_ = true;
    }
    writeRam(ram);
    activate(kUpdatePartialV2);
}

void Ssd1680Driver::loadLutV3(const std::uint8_t *lut)
{
    // EPD_2IN13_V3_LUT и EPD_2IN13_V3_LUT_by_host
    writeCommand(Command::WriteLut);
    writeData(lut, kV3LutSize);
    waitIdle();
    writeCommand(Command::VendorRegister3F);
    writeData(lut[kV3LutSize]);
    writeCommand(Command::GateVoltage);
    writeData(lut[kV3LutSize + 1]);
    writeCommand(Command::SourceVoltage);
    writeData(lut + kV3LutSize + 2, 3);
    writeCommand(Command::Vcom);
    writeData(lut[kV3LutSize + 5]);
}

std::uint8_t Ssd1680Driver::fullUpdateControl() const
{
    return config_.variant == Variant::V4 ? kUpdateFullV4 : kUpdateFull;
}
