/**
 * @file Config.cpp
 * @brief Загрузка конфигурации из JSON и окружения.
 */

#include "Config.hpp"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

#include <climits>

namespace {

QpaConfig defaultConfig()
{
    QpaConfig config;
    // Orange Pi Zero 3: SPI1, аппаратный CS1 (пин 24, PH9)
    config.spiDevice = QStringLiteral("/dev/spidev1.1");
    config.chipSelectPin = -1;  // CS ведёт контроллер SPI
    config.dataCommandPin = 22; // PC7, физический пин 22
    config.resetPin = 18;       // PC14, физический пин 18
    config.busyPin = 16;        // PC15, физический пин 16
    config.panel = Ssd1680Driver::Config(); // V4, 4 МГц, таймаут BUSY 15 с
    config.rotation = 90;
    config.threshold = 128;
    config.refresh = RefreshSettings(); // auto, 10 частичных, порог площади 0.5
    config.sleepOnExit = true;
    config.fontDir = QStringLiteral("/usr/share/fonts/truetype/dejavu");
    return config;
}

/**
 * @brief Возвращает целое значение, если оно в диапазоне, иначе значение по
 *        умолчанию с предупреждением.
 * @param key имя параметра для журнала
 * @param value проверяемое значение
 * @param low нижняя граница
 * @param high верхняя граница
 * @param fallback значение по умолчанию
 */
int boundedInt(const char *key, int value, int low, int high, int fallback)
{
    if (value >= low && value <= high) {
        return value;
    }
    qWarning("qpassd1680: %s: значение %d вне диапазона %d..%d, использовано %d",
             key, value, low, high, fallback);
    return fallback;
}

/**
 * @brief То же для дробного значения.
 * @param key имя параметра для журнала
 * @param value проверяемое значение
 * @param low нижняя граница
 * @param high верхняя граница
 * @param fallback значение по умолчанию
 */
double boundedDouble(const char *key, double value, double low, double high, double fallback)
{
    if (value >= low && value <= high) {
        return value;
    }
    qWarning("qpassd1680: %s: значение %f вне диапазона %f..%f, использовано %f",
             key, value, low, high, fallback);
    return fallback;
}

/**
 * @brief Разбирает вариант панели; неизвестное значение даёт V4.
 * @param name строка из конфигурации
 */
Ssd1680Driver::Variant parseVariant(const QString &name)
{
    using Variant = Ssd1680Driver::Variant;
    if (name == QLatin1String("v2")) {
        return Variant::V2;
    }
    if (name == QLatin1String("v3")) {
        return Variant::V3;
    }
    if (name == QLatin1String("v4")) {
        return Variant::V4;
    }
    qWarning("qpassd1680: panel.variant: неизвестное значение \"%s\", использован v4",
             qPrintable(name));
    return Variant::V4;
}

/**
 * @brief Разбирает поворот; неизвестное значение даёт 90.
 * @param value число из конфигурации
 */
int parseRotation(int value)
{
    if (value == 0 || value == 90 || value == 180 || value == 270) {
        return value;
    }
    qWarning("qpassd1680: panel.rotation: неизвестное значение %d, использован 90", value);
    return 90;
}

/**
 * @brief Разбирает режим обновления; неизвестное значение даёт auto.
 * @param name строка из конфигурации
 */
RefreshMode parseRefreshMode(const QString &name)
{
    if (name == QLatin1String("auto")) {
        return RefreshMode::Auto;
    }
    if (name == QLatin1String("full")) {
        return RefreshMode::Full;
    }
    qWarning("qpassd1680: panel.refresh.mode: неизвестное значение \"%s\", использован auto",
             qPrintable(name));
    return RefreshMode::Auto;
}

void applyJson(QpaConfig &config, const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning("qpassd1680: %s: не открылся", qPrintable(path));
        return;
    }

    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    if (!document.isObject()) {
        qWarning("qpassd1680: %s: не JSON-объект", qPrintable(path));
        return;
    }

    const QJsonObject root = document.object();
    const QJsonObject spi = root.value(QLatin1String("spi")).toObject();
    config.spiDevice = spi.value(QLatin1String("device")).toString(config.spiDevice);
    config.panel.speedHz = static_cast<std::uint32_t>(
        spi.value(QLatin1String("speed")).toInt(static_cast<int>(config.panel.speedHz)));

    const QJsonObject gpio = root.value(QLatin1String("gpio")).toObject();
    // ключ cs необязателен: без него CS ведёт контроллер SPI
    if (gpio.contains(QLatin1String("cs"))) {
        const int pin = gpio.value(QLatin1String("cs")).toInt(-1);
        if (pin >= 0) {
            config.chipSelectPin = pin;
        } else {
            qWarning("qpassd1680: gpio.cs: ожидается номер пина, CS ведёт контроллер SPI");
        }
    }
    config.dataCommandPin = gpio.value(QLatin1String("dc")).toInt(config.dataCommandPin);
    config.resetPin = gpio.value(QLatin1String("rst")).toInt(config.resetPin);
    config.busyPin = gpio.value(QLatin1String("busy")).toInt(config.busyPin);

    const QJsonObject panel = root.value(QLatin1String("panel")).toObject();
    config.panel.variant = parseVariant(
        panel.value(QLatin1String("variant")).toString(QStringLiteral("v4")));
    config.rotation = parseRotation(panel.value(QLatin1String("rotation")).toInt(config.rotation));
    config.threshold = boundedInt("panel.threshold",
                                  panel.value(QLatin1String("threshold")).toInt(config.threshold),
                                  0, 255, 128);
    config.panel.busyTimeoutMs = static_cast<unsigned int>(boundedInt(
        "panel.busyTimeoutMs",
        panel.value(QLatin1String("busyTimeoutMs")).toInt(static_cast<int>(config.panel.busyTimeoutMs)),
        1, INT_MAX, 15000));
    config.sleepOnExit = panel.value(QLatin1String("sleepOnExit")).toBool(config.sleepOnExit);

    const QJsonObject refresh = panel.value(QLatin1String("refresh")).toObject();
    config.refresh.mode = parseRefreshMode(
        refresh.value(QLatin1String("mode")).toString(QStringLiteral("auto")));
    config.refresh.fullRefreshAfter = boundedInt(
        "panel.refresh.fullRefreshAfter",
        refresh.value(QLatin1String("fullRefreshAfter")).toInt(config.refresh.fullRefreshAfter),
        1, INT_MAX, 10);
    config.refresh.fullRefreshArea = boundedDouble(
        "panel.refresh.fullRefreshArea",
        refresh.value(QLatin1String("fullRefreshArea")).toDouble(config.refresh.fullRefreshArea),
        0.0, 1.0, 0.5);

    const QJsonObject fonts = root.value(QLatin1String("fonts")).toObject();
    config.fontDir = fonts.value(QLatin1String("dir")).toString(config.fontDir);

    const QJsonObject mouse = root.value(QLatin1String("mouse")).toObject();
    const QString mouseDevice = mouse.value(QLatin1String("device")).toString(config.mouseDevice);
    if (mouseDevice != QLatin1String("auto")) {
        config.mouseDevice = mouseDevice; // "auto" означает автопоиск
    }
    config.mouseEnabled = mouse.value(QLatin1String("enabled")).toBool(config.mouseEnabled);
    config.mouseShowCursor = mouse.value(QLatin1String("showCursor")).toBool(config.mouseShowCursor);

    const QJsonObject keyboard = root.value(QLatin1String("keyboard")).toObject();
    config.keyboardEnabled = keyboard.value(QLatin1String("enabled")).toBool(config.keyboardEnabled);
    const QString keyboardDevice = keyboard.value(QLatin1String("device")).toString(config.keyboardDevice);
    if (keyboardDevice != QLatin1String("auto")) {
        config.keyboardDevice = keyboardDevice; // "auto" означает автопоиск
    }

    qInfo("qpassd1680: config: %s", qPrintable(path));
}

QString findConfigFile()
{
    QString path = qEnvironmentVariable("QPA_SSD1680_CONFIG");
    if (!path.isEmpty()) {
        if (QFileInfo::exists(path)) {
            return path;
        }
        qWarning("qpassd1680: QPA_SSD1680_CONFIG=%s: файл не найден", qPrintable(path));
        return QString();
    }

    const QString candidates[] = {
        QStringLiteral("qpa_ssd1680.json"),
        QStringLiteral("/etc/qpa_ssd1680.json"),
        QStringLiteral("/usr/local/etc/qpa_ssd1680.json"),
        QStringLiteral("/usr/local/share/qpa_ssd1680/qpa_ssd1680.json"),
        QStringLiteral("/usr/share/qpa_ssd1680/qpa_ssd1680.json"),
    };
    for (const QString &candidate : candidates) {
        if (QFileInfo::exists(candidate)) {
            return candidate;
        }
    }
    return QString();
}

void applyEnvironment(QpaConfig &config)
{
    const QString device = qEnvironmentVariable("QT_SPI_DEV");
    if (!device.isEmpty()) {
        config.spiDevice = device;
    }

    config.frameDump = qEnvironmentVariable("QPA_SSD1680_FRAME_DUMP");

    const QString mouseDevice = qEnvironmentVariable("QT_MOUSE_DEV");
    if (!mouseDevice.isEmpty()) {
        config.mouseDevice = mouseDevice;
    }

    if (qEnvironmentVariableIsSet("QT_SPI_SPEED")) {
        bool ok = false;
        const int speed = qEnvironmentVariableIntValue("QT_SPI_SPEED", &ok);
        if (ok && speed > 0) {
            config.panel.speedHz = static_cast<std::uint32_t>(speed);
        }
    }

    struct GpioOverride
    {
        const char *name;
        int *target;
    };
    const GpioOverride overrides[] = {
        {"QT_SPI_GPIO_CS", &config.chipSelectPin},
        {"QT_SPI_GPIO_DC", &config.dataCommandPin},
        {"QT_SPI_GPIO_RST", &config.resetPin},
        {"QT_SPI_GPIO_BUSY", &config.busyPin},
    };
    for (const GpioOverride &override : overrides) {
        if (!qEnvironmentVariableIsSet(override.name)) {
            continue;
        }
        bool ok = false;
        const int value = qEnvironmentVariableIntValue(override.name, &ok);
        if (ok && value >= 0) {
            *override.target = value;
        }
    }
}

} // namespace

QpaConfig loadQpaConfig()
{
    QpaConfig config = defaultConfig();

    const QString path = findConfigFile();
    if (!path.isEmpty()) {
        applyJson(config, path);
    } else {
        qInfo("qpassd1680: config: файл не найден, встроенные значения");
    }
    applyEnvironment(config);

    qInfo("qpassd1680: config: %s @ %u Гц, DC %d, RST %d, BUSY %d, %s, V%d, поворот %d, порог %d",
          qPrintable(config.spiDevice), config.panel.speedHz, config.dataCommandPin,
          config.resetPin, config.busyPin,
          config.chipSelectPin >= 0
              ? qPrintable(QStringLiteral("CS GPIO %1").arg(config.chipSelectPin))
              : "аппаратный CS",
          static_cast<int>(config.panel.variant) + 2, config.rotation, config.threshold);
    return config;
}
