/**
 * @file Integration.hpp
 * @brief Платформенная интеграция QPA для e-paper панели 2.13" (SSD1680).
 */

#pragma once

#include "Config.hpp"

#include <qpa/qplatformintegration.h>

#include <QSet>

#include <memory>

class FramePresenter;
class KeyboardDevice;
class MouseDevice;
class QpaSsd1680BackingStore;
class QpaSsd1680Screen;
class QPlatformFontDatabase;
class Ssd1680Driver;
class SpidevBus;
class WiringGpioInput;
class WiringGpioLine;

/**
 * @class QpaSsd1680Integration
 * @brief Собирает платформу: HAL из lib, драйвер панели, экран, окна,
 *        backing store, шрифты, мышь, клавиатура, event loop.
 *
 * Если инициализация панели не удалась (нет spidev, нет прав, панель не
 * отвечает по BUSY), экран всё равно создаётся, а вывод игнорируется -
 * приложение остаётся живым.
 */
class QpaSsd1680Integration : public QPlatformIntegration
{
public:
    /**
     * @brief Загружает конфигурацию, инициализирует панель, регистрирует экран.
     */
    QpaSsd1680Integration();

    /**
     * @brief Снимает экран с регистрации, останавливает вывод кадров и
     *        усыпляет панель, если это разрешено конфигурацией.
     */
    ~QpaSsd1680Integration() override;

    /**
     * @brief Сообщает Qt о возможностях платформы.
     * @param cap проверяемая возможность
     * @return true только для MultipleWindows
     */
    bool hasCapability(Capability cap) const override;

    /**
     * @brief Создаёт платформенное окно, растянутое на весь экран.
     * @param window объект QWindow верхнего уровня
     * @return новое окно; владение переходит Qt
     */
    QPlatformWindow *createPlatformWindow(QWindow *window) const override;

    /**
     * @brief Создаёт растровый backing store для окна.
     * @param window объект QWindow верхнего уровня
     * @return новый backing store; владение переходит Qt
     */
    QPlatformBackingStore *createPlatformBackingStore(QWindow *window) const override;

    /**
     * @brief Создаёт unix event dispatcher.
     * @return новый диспетчер; владение переходит Qt
     */
    QAbstractEventDispatcher *createEventDispatcher() const override;

    /**
     * @brief Возвращает базу шрифтов согласно fonts.dir из конфигурации.
     * @return база шрифтов, живёт столько же, сколько интеграция
     */
    QPlatformFontDatabase *fontDatabase() const override;

    /**
     * @brief Предлагает стандартную unix-тему Qt.
     * @return список из одной темы "generic"
     */
    QStringList themeNames() const override;

    /**
     * @brief Снимает backing store с регистрации: он уничтожается.
     *
     * После закрытия окна движение мыши не должно обращаться к его
     * backing store.
     * @param store уничтожаемый backing store
     */
    void forgetBackingStore(QpaSsd1680BackingStore *store);

private:
    /**
     * @brief Собирает HAL и драйвер, инициализирует панель, запускает
     *        вывод кадров. При отказе освобождает ресурсы панели.
     */
    void initializeDisplay();

    QpaConfig m_config;                            ///< конфигурация плагина
    std::unique_ptr<SpidevBus> m_bus;              ///< SPI-шина
    std::unique_ptr<WiringGpioLine> m_chipSelect;   ///< линия CS (запасной вариант) или nullptr
    std::unique_ptr<WiringGpioLine> m_dataCommand;  ///< линия DC
    std::unique_ptr<WiringGpioLine> m_reset;        ///< линия RST
    std::unique_ptr<WiringGpioInput> m_busy;        ///< вход BUSY
    std::unique_ptr<Ssd1680Driver> m_driver;       ///< драйвер панели
    // m_presenter объявлен после m_driver и разрушается раньше него:
    // поток вывода кадров обязан остановиться до освобождения шины
    std::unique_ptr<FramePresenter> m_presenter;   ///< поток вывода кадров
    mutable std::unique_ptr<QPlatformFontDatabase> m_fontDatabase; ///< создаётся лениво
    QpaSsd1680Screen *m_screen = nullptr;           ///< экран; владение передано Qt
    mutable std::unique_ptr<MouseDevice> m_mouseDevice; ///< мышь evdev; создаётся при первом окне
    mutable std::unique_ptr<KeyboardDevice> m_keyboardDevice; ///< клавиатура evdev; создаётся при первом окне
    mutable QSet<QpaSsd1680BackingStore *> m_backingStores; ///< живые backing store; владение у Qt
    mutable QpaSsd1680BackingStore *m_activeBackingStore = nullptr; ///< последнее созданное
    bool m_driverReady = false;                    ///< панель инициализирована
};
