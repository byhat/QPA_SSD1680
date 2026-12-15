/**
 * @file Ssd1680Driver.hpp
 * @brief Драйвер 2.13" e-paper панели (SSD1680, Waveshare Pico ePaper 2.13).
 */

#pragma once

#include "EpdImage.hpp"
#include "SpidevBus.hpp"
#include "WiringGpioInput.hpp"
#include "WiringGpioLine.hpp"

#include <cstddef>
#include <cstdint>

/**
 * @class Ssd1680Driver
 * @brief Управляет e-paper панелью 122x250 через шину, линии DC/RST и вход BUSY.
 *
 * Зависимости прокидываются извне по ссылке и должны переживать драйвер.
 *
 * Изображение подаётся готовым образом памяти панели (см. EpdRam): 16 байт
 * на строку, 250 строк, всего 4000 байт; старший бит байта - левый пиксель,
 * единица - белый. Поворот и цвет остаются на вызывающей стороне (EpdImage).
 *
 * Поддерживаются три монохромных варианта панели - V2, V3 и V4 - с разными
 * последовательностями инициализации и refresh. Последовательности взяты
 * из демонстрационного кода Waveshare один в один.
 *
 * Сигнал CS по умолчанию ведёт контроллер SPI (на Orange Pi Zero 3 это
 * вывод PH9, узел /dev/spidev1.1): каждая передача - одна транзакция шины.
 * Если драйверу передана линия CS, он сам прижимает её вокруг каждой
 * передачи.
 *
 * Панель сообщает о готовности выводом BUSY (высокий уровень - «занята»).
 * Каждое ожидание ограничено таймаутом; по его истечении выбрасывается
 * исключение. Ошибки системных вызовов SPI также сообщаются исключением.
 *
 * Состояния драйвера:
 *
 * ```
 *   initialize()
 *        |  сброс + init(вариант) + белый кадр полным refresh
 *        v
 *   [FullReady] --- display(Partial) --> [PartialReady]
 *        ^                                     |
 *        +---------- display(Full) -----------+
 *              реинициализация + обе плоскости
 *
 *   sleep() из любого состояния -> [Sleeping], дальше только initialize()
 * ```
 *
 * До initialize() и после sleep() вызовы display() и sleep() выбрасывают
 * std::logic_error, не обращаясь к панели.
 */
class Ssd1680Driver
{
public:
    /// @brief Вариант панели: определяет последовательности инициализации и refresh.
    enum class Variant
    {
        V2, ///< таблицы волн загружаются из хоста, вход в частичный режим отдельной командой
        V3, ///< таблицы волн загружаются из хоста
        V4  ///< таблицы волн берутся из OTP контроллера
    };

    /// @brief Вид обновления экрана.
    enum class Update
    {
        Full,    ///< полный refresh: около 2 с, убирает тени
        Partial  ///< частичный refresh: около 0.3 с, обновляет только изменения
    };

    /// @brief Параметры панели и шины.
    struct Config
    {
        Variant variant = Variant::V4;        ///< вариант панели
        std::uint32_t speedHz = 4'000'000;    ///< тактовая частота SPI, Гц
        unsigned int busyTimeoutMs = 15'000; ///< предел ожидания готовности панели, мс
    };

    /**
     * @brief Хранит ссылки на шину и линии, ресурсы не создаёт.
     * @param bus SPI-шина для передач
     * @param dataCommand линия DC панели (низкий = команда)
     * @param reset линия аппаратного сброса панели
     * @param busy вход BUSY панели (высокий = занята)
     * @param config параметры панели и шины
     * @param chipSelect линия CS или nullptr, если CS ведёт контроллер SPI
     * @throws std::invalid_argument если вариант панели вне списка V2, V3, V4
     */
    Ssd1680Driver(SpidevBus &bus, WiringGpioLine &dataCommand, WiringGpioLine &reset,
                  WiringGpioInput &busy, const Config &config,
                  WiringGpioLine *chipSelect = nullptr);

    /**
     * @brief Готовит панель к работе: аппаратный сброс, инициализация под
     *        вариант панели, белый экран полным refresh.
     *
     * Переводит драйвер в FullReady. Вызывается после конструирования и
     * после sleep(), до display() и sleep().
     * @throws std::runtime_error если панель не сообщает о готовности
     */
    void initialize();

    /**
     * @brief Выводит RAM-образ на экран и ждёт окончания обновления.
     *
     * Полный refresh заново инициализирует панель и пишет обе плоскости
     * RAM, поэтому его можно звать в любой момент, в том числе после серии
     * частичных обновлений.
     * @param ram образ памяти панели, EpdRam::kSize байт
     * @param update вид обновления
     * @throws std::logic_error если драйвер не инициализирован
     * @throws std::runtime_error если панель не сообщает о готовности
     */
    void display(const std::uint8_t *ram, Update update);

    /**
     * @brief Переводит панель в deep sleep; изображение остаётся на экране.
     *
     * После sleep вывод возможен только после повторного initialize().
     * @throws std::logic_error если драйвер не инициализирован
     */
    void sleep();

private:
    /// @brief Команды контроллера SSD1680, которые использует драйвер.
    enum class Command : std::uint8_t
    {
        DriverOutputControl = 0x01,   ///< число строк и направление развёртки
        GateVoltage = 0x03,           ///< напряжение затворов
        SourceVoltage = 0x04,         ///< напряжения источников
        DeepSleepMode = 0x10,         ///< вход в deep sleep
        DataEntryMode = 0x11,         ///< направление записи в RAM
        SwReset = 0x12,               ///< программный сброс
        TemperatureSensor = 0x18,     ///< чтение встроенного датчика температуры
        MasterActivation = 0x20,      ///< запуск последовательности обновления
        DisplayUpdateControl1 = 0x21, ///< управление обновлением, часть 1
        DisplayUpdateControl2 = 0x22, ///< управление обновлением, часть 2
        WriteRam = 0x24,              ///< запись текущего кадра в RAM
        WritePreviousRam = 0x26,      ///< запись предыдущего кадра в RAM
        Vcom = 0x2C,                  ///< напряжение VCOM
        WriteLut = 0x32,              ///< запись таблицы волн
        DummyLinePeriod = 0x3A,       ///< период фиктивных строк (V2)
        GateTime = 0x3B,              ///< время затвора (V2)
        BorderWaveform = 0x3C,        ///< форма сигнала рамки
        PreviousImageControl = 0x37,  ///< режим предыдущего кадра (RAM ping-pong)
        VendorRegister3F = 0x3F,      ///< служебный регистр из кода производителя V3
        RamXRange = 0x44,             ///< диапазон столбцов RAM
        RamYRange = 0x45,             ///< диапазон строк RAM
        RamXCounter = 0x4E,           ///< стартовый столбец RAM
        RamYCounter = 0x4F,           ///< стартовая строка RAM
        AnalogBlockControl = 0x74,    ///< настройка аналогового блока (V2)
        DigitalBlockControl = 0x7E,   ///< настройка цифрового блока (V2)
    };

    /**
     * @brief Передаёт буфер одной транзакцией; линия CS прижимается вокруг
     *        передачи, если она задана.
     * @param data буфер
     * @param size размер в байтах
     */
    void transfer(const std::uint8_t *data, std::size_t size);

    /// @brief Отправляет команду контроллера (DC = низкий).
    void writeCommand(Command command);

    /// @brief Отправляет данные (DC = высокий) блоками не больше 1024 байт.
    void writeData(const std::uint8_t *data, std::size_t size);

    /// @brief Отправляет один байт данных.
    void writeData(std::uint8_t value);

    /// @brief Пишет RAM-образ командой записи текущей плоскости.
    void writeRam(const std::uint8_t *ram);

    /// @brief Пишет RAM-образ в обе плоскости (текущую и предыдущую).
    void writeBothPlanes(const std::uint8_t *ram);

    /// @brief Задаёт окно и курсор RAM 0..121 x 0..249 в прямом порядке (V3, V4).
    void setWindowForward();

    /// @brief Задаёт окно RAM в порядке кода производителя для V2.
    void setWindowReversed();

    /// @brief Задаёт курсор RAM на строку 249, как в Init(FULL) варианта V2.
    void setCursorReversed();

    /// @brief Ждёт готовности панели по BUSY не дольше таймаута.
    void waitIdle();

    /**
     * @brief Запускает обновление экрана и ждёт его окончания.
     * @param control значение Display Update Control 2
     */
    void activate(std::uint8_t control);

    /// @brief Аппаратный сброс импульсом на RST с паузами варианта панели.
    void resetHardware();

    /// @brief Короткий импульс RST перед частичным refresh (V3, V4).
    void partialReset();

    /// @brief Полная инициализация под вариант панели (без записи RAM).
    void init();

    /// @brief Реинициализация, образ в обе плоскости, полный refresh (FullReady).
    void fullRefresh(const std::uint8_t *ram);

    /// @brief Инициализация V4: таблицы волн из OTP.
    void initV4();

    /// @brief Инициализация V3 с загрузкой таблицы полного обновления.
    void initV3();

    /// @brief Общие регистры V3 и V4 после программного сброса.
    void initV3V4Registers();

    /// @brief Инициализация V2 в режиме полного обновления.
    void initV2();

    /// @brief Переводит V2 в режим частичного обновления.
    void initV2Partial();

    /// @brief Частичный refresh V4: последовательность Display_Partial целиком.
    void partialV4(const std::uint8_t *ram);

    /// @brief Частичный refresh V3: последовательность Display_Partial целиком.
    void partialV3(const std::uint8_t *ram);

    /// @brief Частичный refresh V2: Init(PART) один раз, затем DisplayPart.
    void partialV2(const std::uint8_t *ram);

    /**
     * @brief Загружает таблицу волн V3: 153 байта в регистр LUT, затем
     *        напряжения из хвоста таблицы.
     * @param lut таблица из 159 байт
     */
    void loadLutV3(const std::uint8_t *lut);

    /// @brief Значение Display Update Control 2 для полного refresh.
    std::uint8_t fullUpdateControl() const;

    SpidevBus &bus_;                    ///< шина передач (не владеется)
    WiringGpioLine &dataCommand_;       ///< линия DC (не владеется)
    WiringGpioLine &reset_;             ///< линия RST (не владеется)
    WiringGpioInput &busy_;             ///< вход BUSY (не владеется)
    WiringGpioLine *chipSelect_;        ///< линия CS или nullptr (не владеется)
    Config config_;                     ///< параметры панели и шины
    bool initialized_ = false;          ///< initialize() выполнен, sleep() не вызван
    bool partialMode_ = false;          ///< V2 переведена в режим частичных обновлений
};
