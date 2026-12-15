/**
 * @file Plugin.cpp
 * @brief Реализация фабрики плагина.
 */

#include "Plugin.hpp"
#include "Integration.hpp"

QPlatformIntegration *QpaSsd1680Plugin::create(const QString &key,
                                              const QStringList &parameters)
{
    Q_UNUSED(key);
    Q_UNUSED(parameters);
    return new QpaSsd1680Integration();
}
