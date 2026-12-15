/**
 * @file BackingStore.hpp
 * @brief Backing store: растровое полотно окна и публикация на панель.
 */

#pragma once

#include <QImage>
#include <qpa/qplatformbackingstore.h>

class FramePresenter;
class QpaSsd1680Cursor;
class QpaSsd1680Integration;

/**
 * @class QpaSsd1680BackingStore
 * @brief Qt рисует в QImage Format_RGB16, готовый кадр с курсорным
 *        оверлеем уходит на панель через FramePresenter.
 *
 * Курсор рисуется на отдельной копии кадра: если бы он попал в само
 * полотно окна, инкрементальные перерисовки оставляли бы след.
 *
 * При уничтожении backing store сообщает интеграции, что больше не может
 * принимать кадры с движением курсора.
 */
class QpaSsd1680BackingStore : public QPlatformBackingStore
{
public:
    /**
     * @brief Создаёт backing store и запоминает презентер, курсор и интеграцию.
     * @param window окно верхнего уровня
     * @param presenter поток вывода кадров или nullptr, если панель не работает
     * @param cursor курсор для оверлея; не владеется
     * @param integration интеграция для снятия регистрации; не владеется
     */
    QpaSsd1680BackingStore(QWindow *window, FramePresenter *presenter,
                           QpaSsd1680Cursor *cursor, QpaSsd1680Integration *integration);

    /**
     * @brief Снимает backing store с регистрации в интеграции.
     */
    ~QpaSsd1680BackingStore() override;

    /**
     * @brief Устройство рисования для QPainter.
     * @return указатель на изображение окна
     */
    QPaintDevice *paintDevice() override { return &m_image; }

    /**
     * @brief Меняет размер изображения окна (формат Format_RGB16).
     * @param size новый размер окна
     * @param staticContents неизменяемая область (игнорируется)
     */
    void resize(const QSize &size, const QRegion &staticContents) override;

    /**
     * @brief Публикация: полный кадр уходит в поток вывода.
     *
     * Панель обновляется только по изменившимся пикселям, поэтому dirty-область
     * Qt Quick не используется - всегда отправляется весь кадр, а сравнение с
     * показанным идёт в потоке вывода и не задерживает приложение.
     * @param window окно, чьё содержимое готово
     * @param region грязная область (игнорируется)
     * @param offset смещение вложенных окон (игнорируется)
     */
    void flush(QWindow *window, const QRegion &region, const QPoint &offset) override;

    /**
     * @brief Публикует кадр заново без перерисовки окна.
     *
     * Вызывается при движении курсора: содержимое полотна не меняется,
     * меняется только позиция оверлея.
     */
    void presentFrame();

    /**
     * @brief Отвязывает backing store от разрушаемой интеграции.
     */
    void detachIntegration() { m_integration = nullptr; }

private:
    FramePresenter *m_presenter;          ///< поток вывода кадров; не владеется
    QpaSsd1680Cursor *m_cursor;           ///< курсорный оверлей; не владеется
    QpaSsd1680Integration *m_integration; ///< интеграция; не владеется
    QImage m_image;                       ///< полотно окна Format_RGB16
    QImage m_composite;                   ///< копия кадра с курсором для панели
};
