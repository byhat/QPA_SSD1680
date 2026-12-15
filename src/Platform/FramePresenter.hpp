/**
 * @file FramePresenter.hpp
 * @brief Вывод кадров на e-paper панель из отдельного потока.
 */

#pragma once

#include "EpdImage.hpp"
#include "RefreshPolicy.hpp"
#include "Ssd1680Driver.hpp"

#include <QImage>
#include <QSize>
#include <QString>

#include <array>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

/**
 * @class FramePresenter
 * @brief Единственный владелец обращений к панели после инициализации.
 *
 * Обновление e-paper занимает от 0.3 до 2.5 с, и всё это время панель
 * занята. submit() копирует кадр во внутренний буфер и сразу
 * возвращается, а поток вывода отправляет на панель только самый свежий
 * кадр: промежуточные версии отбрасываются, очередь не растёт.
 *
 * Каждый кадр проходит конвейер: ч/б по порогу яркости, сравнение с
 * показанным кадром, выбор вида refresh по RefreshPolicy, упаковка в
 * RAM-образ и вывод. Неизменённый кадр не выводится. Ошибка вывода
 * попадает в журнал, показанный кадр остаётся прежним.
 */
class FramePresenter
{
public:
    /**
     * @brief Запоминает драйвер, готовит буферы и запускает поток.
     * @param driver драйвер панели; живёт дольше презентера
     * @param settings режим и пороги обновления
     * @param screenSize размер экрана в пикселях
     * @param rotation поворот изображения
     * @param threshold порог яркости ч/б, 0..255
     * @param dumpPath файл PBM для диагностического снимка кадра; пусто = не писать
     */
    FramePresenter(Ssd1680Driver &driver, const RefreshSettings &settings,
                   const QSize &screenSize, int rotation, std::uint8_t threshold,
                   const QString &dumpPath = QString());

    /**
     * @brief Останавливает поток и ждёт его завершения.
     *
     * Дождаться обязательно: поток обращается к драйверу и к буферам,
     * которые разрушаются вместе с презентером.
     */
    ~FramePresenter();

    FramePresenter(const FramePresenter &) = delete;
    FramePresenter &operator=(const FramePresenter &) = delete;

    /**
     * @brief Планирует вывод кадра на панель.
     *
     * Вызывается из главного потока; копирует кадр под мьютексом и
     * будит поток вывода. Окно плагина всегда на весь экран, поэтому
     * кадр уходит с координатами (0, 0).
     * @param frame готовый кадр RGB16 с курсорным оверлеем
     */
    void submit(const QImage &frame);

private:
    /**
     * @brief Цикл потока: ждёт кадр, выводит самый свежий.
     */
    void run();

    /**
     * @brief Проводит кадр через конвейер и выводит его на панель.
     * @param frame кадр RGB16 размером с экран
     */
    void present(const QImage &frame);

    /**
     * @brief Пишет RAM-образ последнего кадра в PBM (диагностика).
     *
     * Файл показывает в точности то, что уходит на панель: 122x250,
     * ориентация памяти панели. Ошибка записи пишется в журнал один раз.
     */
    void writeDump() const;

    Ssd1680Driver &m_driver;              ///< драйвер панели; не владеется
    RefreshPolicy m_policy;               ///< правило выбора вида refresh
    int m_rotation;                       ///< поворот изображения
    std::uint8_t m_threshold;             ///< порог яркости ч/б
    QString m_dumpPath;                   ///< файл снимка кадра; пусто = не писать
    int m_width;                          ///< ширина экрана
    int m_height;                         ///< высота экрана
    int m_stride;                         ///< шаг строки ч/б кадра в байтах
    std::vector<std::uint8_t> m_mono;     ///< новый ч/б кадр; только поток вывода
    std::vector<std::uint8_t> m_shownMono;///< показанный ч/б кадр; только поток вывода
    std::array<std::uint8_t, EpdRam::kSize> m_ram; ///< RAM-образ панели; только поток вывода
    QImage m_pending;                     ///< самый свежий кадр; под m_mutex
    bool m_hasPending = false;            ///< есть необработанный кадр
    bool m_stopped = false;               ///< сигнал остановки потока
    std::mutex m_mutex;                   ///< защита m_pending/m_hasPending/m_stopped
    std::condition_variable m_wake;       ///< будильник потока
    std::thread m_thread;                 ///< поток вывода
    mutable bool m_dumpWarned = false;    ///< ошибка снимка уже в журнале
};
