/**
 * @file Window.cpp
 * @brief Реализация QpaSsd1680Window.
 */

#include "Window.hpp"
#include "Screen.hpp"

#include <qpa/qwindowsysteminterface.h>

QpaSsd1680Window::QpaSsd1680Window(QWindow *window)
    : QPlatformWindow(window)
{
    QPlatformWindow::initialize();
    setGeometry(screen()->geometry());
}

void QpaSsd1680Window::setGeometry(const QRect &rect)
{
    Q_UNUSED(rect);
    const QRect fullscreen = screen()->geometry();
    QPlatformWindow::setGeometry(fullscreen);
    QWindowSystemInterface::handleGeometryChange(window(), fullscreen);
    if (window()->isVisible()) {
        QWindowSystemInterface::handleExposeEvent(window(), fullscreen);
    }
}

void QpaSsd1680Window::setVisible(bool visible)
{
    if (visible) {
        requestActivateWindow();
        QWindowSystemInterface::handleExposeEvent(window(), screen()->geometry());
    } else {
        QWindowSystemInterface::handleExposeEvent(window(), QRegion());
    }
}

void QpaSsd1680Window::requestUpdate()
{
    deliverUpdateRequest();
}
