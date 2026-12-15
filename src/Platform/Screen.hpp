/**
 * @file Screen.hpp
 * @brief Экран QPA: геометрия и формат e-paper панели.
 */

#pragma once

#include <qpa/qplatformscreen.h>

class QpaSsd1680Cursor;

/**
 * @brief Размер экрана для поворота изображения.
 * @param rotation поворот: 0, 90, 180 или 270
 * @return 250x122 (альбом) для 90 и 270, 122x250 (портрет) для 0 и 180
 */
QSize screenSizeForRotation(int rotation);

/**
 * @class QpaSsd1680Screen
 * @brief Экран 250x122 RGB565; перевод в чёрно-белое и вывод на панель
 *        идут в FramePresenter, собственный композиционный буфер не нужен.
 */
class QpaSsd1680Screen : public QPlatformScreen
{
public:
    /**
     * @brief Запоминает размеры экрана и создаёт программный курсор.
     * @param width ширина экрана в пикселях
     * @param height высота экрана в пикселях
     */
    QpaSsd1680Screen(int width, int height);

    /**
     * @brief Геометрия экрана в пикселях.
     * @return прямоугольник (0, 0, width, height)
     */
    QRect geometry() const override;

    /**
     * @brief Глубина цвета экрана.
     * @return 16 бит (RGB565)
     */
    int depth() const override { return 16; }

    /**
     * @brief Формат экранного изображения.
     * @return QImage::Format_RGB16 (native little-endian)
     */
    QImage::Format format() const override { return QImage::Format_RGB16; }

    /**
     * @brief Физический размер панели в миллиметрах (2.13" диагональ).
     * @return размер по X и Y
     */
    QSizeF physicalSize() const override;

    /**
     * @brief Логический DPI фиксирован на 96.
     *
     * Из реального physicalSize() Qt вывел бы 131 DPI и включил
     * High-DPI фактор 1.36: сцена 250 логических пикселей растянулась
     * бы в 341 физический и обрезалась по краю. Для встраиваемого
     * экрана логический пиксель должен равняться физическому.
     * @return (96, 96)
     */
    QDpi logicalDpi() const override { return QDpi(96, 96); }

    /**
     * @brief Имя экрана, видимое в Qt.
     * @return строка "SSD1680 2.13 e-paper"
     */
    QString name() const override { return QStringLiteral("SSD1680 2.13 e-paper"); }

    /**
     * @brief Программный курсор экрана.
     * @return курсор; владение за экраном
     */
    QPlatformCursor *cursor() const override;

    /**
     * @brief Доступ к курсору с типом плагина.
     * @return курсор для композиции и синхронизации позиции
     */
    QpaSsd1680Cursor *ssd1680Cursor() const { return m_cursor; }

private:
    int m_width;                ///< ширина экрана в пикселях
    int m_height;               ///< высота экрана в пикселях
    QpaSsd1680Cursor *m_cursor; ///< программный курсор; владение здесь
};
