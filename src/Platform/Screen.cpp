/**
 * @file Screen.cpp
 * @brief Реализация QpaSsd1680Screen.
 */

#include "Screen.hpp"
#include "Cursor.hpp"

QSize screenSizeForRotation(int rotation)
{
    // повороты 90 и 270 дают альбомную ориентацию, 0 и 180 - портретную
    const bool landscape = rotation == 90 || rotation == 270;
    return landscape ? QSize(250, 122) : QSize(122, 250);
}

QpaSsd1680Screen::QpaSsd1680Screen(int width, int height)
    : m_width(width)
    , m_height(height)
    , m_cursor(new QpaSsd1680Cursor(QSize(width, height)))
{
}

QRect QpaSsd1680Screen::geometry() const
{
    return QRect(0, 0, m_width, m_height);
}

QSizeF QpaSsd1680Screen::physicalSize() const
{
    if (m_width > m_height) {
        return QSizeF(48.55, 23.71);
    }
    return QSizeF(23.71, 48.55);
}

QPlatformCursor *QpaSsd1680Screen::cursor() const
{
    return m_cursor;
}
