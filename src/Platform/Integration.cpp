/**
 * @file Integration.cpp
 * @brief Реализация QpaSsd1680Integration.
 */

#include "Integration.hpp"
#include "BackingStore.hpp"
#include "Cursor.hpp"
#include "FramePresenter.hpp"
#include "KeyboardDevice.hpp"
#include "MouseDevice.hpp"
#include "Screen.hpp"
#include "Window.hpp"
#include "SpidevBus.hpp"
#include "Ssd1680Driver.hpp"
#include "WiringGpioInput.hpp"
#include "WiringGpioLine.hpp"

#include <QTimer>

#include <QtGui/private/qgenericunixeventdispatcher_p.h>
#include <QtGui/private/qgenericunixfontdatabase_p.h>
#include <QtGui/private/qfreetypefontdatabase_p.h>
#include <qpa/qwindowsysteminterface.h>

QpaSsd1680Integration::QpaSsd1680Integration()
    : m_config(loadQpaConfig())
{
    initializeDisplay();

    const QSize size = screenSizeForRotation(m_config.rotation);
    m_screen = new QpaSsd1680Screen(size.width(), size.height());
    QWindowSystemInterface::handleScreenAdded(m_screen);
    m_screen->ssd1680Cursor()->setShowCursor(m_config.mouseShowCursor);
}

QpaSsd1680Integration::~QpaSsd1680Integration()
{
    QWindowSystemInterface::handleScreenRemoved(m_screen);
    // живые backing store не должны обращаться к разрушаемой интеграции
    const QSet<QpaSsd1680BackingStore *> stores = m_backingStores;
    m_backingStores.clear();
    m_activeBackingStore = nullptr;
    for (QpaSsd1680BackingStore *store : stores) {
        store->detachIntegration();
    }
    // сначала поток вывода: он должен остановиться до освобождения панели
    m_presenter.reset();
    if (m_driverReady && m_config.sleepOnExit) {
        try {
            m_driver->sleep();
        } catch (const std::exception &error) {
            qWarning("qpassd1680: deep sleep не удался: %s", error.what());
        }
    }
}

void QpaSsd1680Integration::initializeDisplay()
{
    try {
        m_bus = std::make_unique<SpidevBus>(m_config.spiDevice.toStdString());
        m_dataCommand = std::make_unique<WiringGpioLine>(m_config.dataCommandPin);
        m_reset = std::make_unique<WiringGpioLine>(m_config.resetPin);
        m_busy = std::make_unique<WiringGpioInput>(m_config.busyPin);
        if (m_config.chipSelectPin >= 0) {
            // запасной вариант: CS ведёт обычный выход GPIO вокруг каждой передачи
            m_chipSelect = std::make_unique<WiringGpioLine>(m_config.chipSelectPin);
        }
        m_driver = std::make_unique<Ssd1680Driver>(
            *m_bus, *m_dataCommand, *m_reset, *m_busy, m_config.panel,
            m_chipSelect.get());
        m_driver->initialize();
        const QSize size = screenSizeForRotation(m_config.rotation);
        m_presenter = std::make_unique<FramePresenter>(
            *m_driver, m_config.refresh, size, m_config.rotation,
            static_cast<std::uint8_t>(m_config.threshold), m_config.frameDump);
        m_driverReady = true;
        qInfo("qpassd1680: панель инициализирована, экран %dx%d", size.width(), size.height());
    } catch (const std::exception &error) {
        // приложение продолжает работать без экрана
        qWarning("qpassd1680: init failed: %s", error.what());
        m_presenter.reset();
        m_driver.reset();
        m_chipSelect.reset();
        m_busy.reset();
        m_reset.reset();
        m_dataCommand.reset();
        m_bus.reset();
    }
}

bool QpaSsd1680Integration::hasCapability(Capability cap) const
{
    if (cap == MultipleWindows) {
        return true;
    }
    return QPlatformIntegration::hasCapability(cap);
}

QPlatformWindow *QpaSsd1680Integration::createPlatformWindow(QWindow *window) const
{
    if (m_mouseDevice == nullptr && m_config.mouseEnabled) {
        // создаём здесь, а не в конструкторе: интеграция строится до
        // event dispatcher, и notifier/timer, созданные раньше него,
        // не регистрируются и никогда не срабатывают
        m_mouseDevice = std::make_unique<MouseDevice>(m_config.mouseDevice,
                                                      m_screen->ssd1680Cursor());
        // события мыши обрабатываются сразу, а кадры с курсором
        // коалесцируются: не чаще раза в 33 мс, иначе каждое движение
        // мыши ставит в очередь новый кадр
        QTimer *cursorRefresh = new QTimer(m_mouseDevice.get());
        cursorRefresh->setSingleShot(true);
        cursorRefresh->setInterval(33);
        QObject::connect(cursorRefresh, &QTimer::timeout, m_mouseDevice.get(), [this]() {
            if (m_activeBackingStore != nullptr) {
                m_activeBackingStore->presentFrame();
            }
        });
        QObject::connect(m_mouseDevice.get(), &MouseDevice::cursorMoved,
                         m_mouseDevice.get(), [cursorRefresh]() {
            if (!cursorRefresh->isActive()) {
                cursorRefresh->start();
            }
        });
    }
    if (m_keyboardDevice == nullptr && m_config.keyboardEnabled) {
        m_keyboardDevice = std::make_unique<KeyboardDevice>(m_config.keyboardDevice);
    }
    return new QpaSsd1680Window(window);
}

QPlatformBackingStore *QpaSsd1680Integration::createPlatformBackingStore(QWindow *window) const
{
    // метод объявлен const в базовом классе, но создаёт и регистрирует объекты:
    // сама интеграция не константна
    QpaSsd1680BackingStore *store = new QpaSsd1680BackingStore(
        window, m_presenter.get(), m_screen->ssd1680Cursor(),
        const_cast<QpaSsd1680Integration *>(this));
    m_backingStores.insert(store);
    m_activeBackingStore = store;
    return store;
}

void QpaSsd1680Integration::forgetBackingStore(QpaSsd1680BackingStore *store)
{
    m_backingStores.remove(store);
    if (m_activeBackingStore == store) {
        // остальному окну курсорный оверлей продолжает обновляться
        m_activeBackingStore = m_backingStores.isEmpty() ? nullptr : *m_backingStores.begin();
    }
}

QAbstractEventDispatcher *QpaSsd1680Integration::createEventDispatcher() const
{
    return createUnixEventDispatcher();
}

QPlatformFontDatabase *QpaSsd1680Integration::fontDatabase() const
{
    if (!m_fontDatabase) {
        const QString fontDir = m_config.fontDir;
        if (!fontDir.isEmpty()) {
            qputenv("QT_QPA_FONTDIR", fontDir.toLocal8Bit());
        }
#if QT_CONFIG(fontconfig)
        if (fontDir.isEmpty()) {
            m_fontDatabase.reset(new QGenericUnixFontDatabase);
        } else {
            m_fontDatabase.reset(new QFreeTypeFontDatabase);
        }
#else
        m_fontDatabase.reset(new QFreeTypeFontDatabase);
#endif
    }
    return m_fontDatabase.get();
}

QStringList QpaSsd1680Integration::themeNames() const
{
    return { QStringLiteral("generic") };
}
