/**
 * @file FramePresenter.cpp
 * @brief Реализация FramePresenter: поток вывода кадров на e-paper.
 */

#include "FramePresenter.hpp"

#include <QElapsedTimer>
#include <QFile>

#include <cstring>
#include <utility>

using Update = Ssd1680Driver::Update;

FramePresenter::FramePresenter(Ssd1680Driver &driver, const RefreshSettings &settings,
                               const QSize &screenSize, int rotation, std::uint8_t threshold,
                               const QString &dumpPath)
    : m_driver(driver)
    , m_policy(settings)
    , m_rotation(rotation)
    , m_threshold(threshold)
    , m_dumpPath(dumpPath)
    , m_width(screenSize.width())
    , m_height(screenSize.height())
    , m_stride(monoStride(m_width))
{
    // показанным считается белый экран, который оставляет initialize()
    const std::size_t frameBytes = static_cast<std::size_t>(m_stride) * m_height;
    m_mono.assign(frameBytes, 0);
    m_shownMono.assign(frameBytes, 0);
    fillMono(m_shownMono.data(), m_stride, m_width, m_height, true);

    // поток запускается последним, когда все буферы готовы
    m_thread = std::thread(&FramePresenter::run, this);
}

FramePresenter::~FramePresenter()
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stopped = true;
    }
    m_wake.notify_all();
    if (m_thread.joinable()) {
        m_thread.join();
    }
}

void FramePresenter::submit(const QImage &frame)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_pending.size() != frame.size() || m_pending.format() != frame.format()) {
            m_pending = QImage(frame.size(), frame.format());
        }
        // bits() при необходимости отсоединяет общий буфер от кадра в потоке вывода
        std::memcpy(m_pending.bits(), frame.constBits(),
                    static_cast<std::size_t>(frame.sizeInBytes()));
        m_hasPending = true;
    }
    m_wake.notify_one();
}

void FramePresenter::run()
{
    QImage frame;
    for (;;) {
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_wake.wait(lock, [this]() {
                return m_stopped || m_hasPending;
            });
            if (m_stopped) {
                return;
            }
            // забираем самый свежий кадр; очередной submit перезапишет
            // m_pending только под мьютексом и в отдельный буфер
            frame = m_pending;
            m_hasPending = false;
        }
        present(frame);
    }
}

void FramePresenter::present(const QImage &frame)
{
    if (frame.format() != QImage::Format_RGB16 || frame.width() != m_width
        || frame.height() != m_height) {
        qWarning("qpassd1680: кадр %dx%d (формат %d) не подходит для экрана %dx%d RGB16",
                 frame.width(), frame.height(), static_cast<int>(frame.format()),
                 m_width, m_height);
        return;
    }

    // 1. чёрно-белое преобразование по порогу яркости
    toMono(reinterpret_cast<const std::uint16_t *>(frame.constBits()),
           static_cast<int>(frame.bytesPerLine()), m_width, m_height, m_threshold,
           m_mono.data(), m_stride);
    // 2. сравнение с показанным кадром: неотличимые оттенки не трогают панель
    const std::size_t total = static_cast<std::size_t>(m_width) * m_height;
    const std::size_t changed = countChanged(m_mono.data(), m_shownMono.data(),
                                             m_width, m_height, m_stride);
    if (changed == 0) {
        return;
    }
    // 3. вид обновления
    const Update update = m_policy.decide(changed, total);
    // 4. упаковка в RAM-образ
    packToRam(m_mono.data(), m_stride, m_rotation, m_ram.data());

    writeDump();

    // 5. вывод; ошибка не должна завершить процесс
    QElapsedTimer timer;
    timer.start();
    try {
        m_driver.display(m_ram.data(), update);
    } catch (const std::exception &error) {
        qWarning("qpassd1680: refresh не удался: %s", error.what());
        return;
    }

    m_mono.swap(m_shownMono);
    m_policy.applied(update);
    qDebug("qpassd1680: refresh: %s, %zu из %zu пикселей, %lld мс",
           update == Update::Full ? "полный" : "частичный", changed, total,
           static_cast<long long>(timer.elapsed()));
}

void FramePresenter::writeDump() const
{
    if (m_dumpPath.isEmpty()) {
        return;
    }
    // пишется во временный файл и переименовывается: читатель не видит
    // наполовину записанный кадр
    QFile file(m_dumpPath + QStringLiteral(".tmp"));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (!m_dumpWarned) {
            m_dumpWarned = true;
            qWarning("qpassd1680: снимок кадра не открылся: %s", qPrintable(m_dumpPath));
        }
        return;
    }
    // PBM P4: 1 = чёрный, в RAM панели 1 = белый
    std::vector<std::uint8_t> inverted(m_ram.size());
    for (std::size_t i = 0; i < m_ram.size(); ++i) {
        inverted[i] = static_cast<std::uint8_t>(~m_ram[i]);
    }
    file.write("P4\n122 250\n");
    file.write(reinterpret_cast<const char *>(inverted.data()),
               static_cast<qint64>(inverted.size()));
    file.close();
    QFile::remove(m_dumpPath);
    if (!file.rename(m_dumpPath) && !m_dumpWarned) {
        m_dumpWarned = true;
        qWarning("qpassd1680: снимок кадра не сохранён: %s", qPrintable(m_dumpPath));
    }
}
