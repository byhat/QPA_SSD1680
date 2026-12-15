/**
 * @file RefreshPolicy.hpp
 * @brief Правило выбора вида обновления e-paper: полный или частичный refresh.
 */

#pragma once

#include "Ssd1680Driver.hpp"

#include <cstddef>

/// @brief Режим обновления экрана.
enum class RefreshMode
{
    Auto, ///< частичный refresh, полный - по порогам площади и числа обновлений
    Full  ///< каждое изменение полным refresh
};

/// @brief Настройки правила обновления.
struct RefreshSettings
{
    RefreshMode mode = RefreshMode::Auto; ///< режим обновления
    int fullRefreshAfter = 10;            ///< столько частичных обновлений подряд заменяются полным
    double fullRefreshArea = 0.5;         ///< доля изменившихся пикселей, дающая полный refresh
};

/**
 * @class RefreshPolicy
 * @brief Решает, каким видом refresh вывести изменение.
 *
 * В режиме auto полный refresh выбирается, когда доля изменившихся
 * пикселей достигла fullRefreshArea или число частичных обновлений подряд
 * достигло fullRefreshAfter; иначе обновление частичное. В режиме full
 * каждое изменение выводится полным refresh. После полного refresh счётчик
 * частичных обнуляется.
 */
class RefreshPolicy
{
public:
    /**
     * @brief Создаёт правило с заданными настройками.
     * @param settings настройки правила
     */
    explicit RefreshPolicy(const RefreshSettings &settings = RefreshSettings());

    /**
     * @brief Выбирает вид refresh для изменения; состояние правила не меняет.
     * @param changed число изменившихся пикселей
     * @param total число пикселей экрана
     * @return полный или частичный refresh
     */
    Ssd1680Driver::Update decide(std::size_t changed, std::size_t total) const;

    /**
     * @brief Учитывает успешно выполненный refresh.
     *
     * Вызывается только после успешного вывода кадра: при ошибке показанный
     * кадр не меняется, и счётчик тоже.
     * @param update вид выполненного обновления
     */
    void applied(Ssd1680Driver::Update update);

private:
    RefreshSettings m_settings;  ///< настройки правила
    int m_partialsSinceFull = 0; ///< частичных обновлений после последнего полного
};
