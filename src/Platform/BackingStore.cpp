/**
 * @file BackingStore.cpp
 * @brief Реализация QpaSsd1680BackingStore.
 */

#include "BackingStore.hpp"
#include "Cursor.hpp"
#include "FramePresenter.hpp"
#include "Integration.hpp"

#include <QPainter>

#include <cstring>

QpaSsd1680BackingStore::QpaSsd1680BackingStore(QWindow *window,
                                               FramePresenter *presenter,
                                               QpaSsd1680Cursor *cursor,
                                               QpaSsd1680Integration *integration)
    : QPlatformBackingStore(window)
    , m_presenter(presenter)
    , m_cursor(cursor)
    , m_integration(integration)
{
}

QpaSsd1680BackingStore::~QpaSsd1680BackingStore()
{
    if (m_integration != nullptr) {
        m_integration->forgetBackingStore(this);
    }
}

void QpaSsd1680BackingStore::resize(const QSize &size, const QRegion &)
{
    if (m_image.size() == size) {
        return;
    }
    m_image = QImage(size, QImage::Format_RGB16);
}

void QpaSsd1680BackingStore::flush(QWindow *window, const QRegion &region,
                                  const QPoint &offset)
{
    Q_UNUSED(window);
    Q_UNUSED(region);
    Q_UNUSED(offset);

    if (m_image.isNull()) {
        return;
    }
    presentFrame();
}

void QpaSsd1680BackingStore::presentFrame()
{
    if (m_image.isNull() || m_presenter == nullptr) {
        return;
    }

    if (m_composite.size() != m_image.size()) {
        m_composite = QImage(m_image.size(), m_image.format());
    }
    std::memcpy(m_composite.bits(), m_image.constBits(),
                static_cast<std::size_t>(m_image.sizeInBytes()));

    if (m_cursor != nullptr) {
        QPainter painter(&m_composite);
        m_cursor->paint(&painter);
    }

    m_presenter->submit(m_composite);
}
