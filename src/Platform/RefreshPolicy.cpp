/**
 * @file RefreshPolicy.cpp
 * @brief Реализация RefreshPolicy: выбор полного или частичного refresh.
 */

#include "RefreshPolicy.hpp"

using Update = Ssd1680Driver::Update;

RefreshPolicy::RefreshPolicy(const RefreshSettings &settings)
    : m_settings(settings)
{
}

Update RefreshPolicy::decide(std::size_t changed, std::size_t total) const
{
    if (m_settings.mode == RefreshMode::Full) {
        return Update::Full;
    }
    // пустой экран считается изменившимся целиком
    const double area = total == 0 ? 1.0 : static_cast<double>(changed) / static_cast<double>(total);
    if (area >= m_settings.fullRefreshArea
        || m_partialsSinceFull >= m_settings.fullRefreshAfter) {
        return Update::Full;
    }
    return Update::Partial;
}

void RefreshPolicy::applied(Update update)
{
    if (update == Update::Full) {
        m_partialsSinceFull = 0;
    } else {
        ++m_partialsSinceFull;
    }
}
