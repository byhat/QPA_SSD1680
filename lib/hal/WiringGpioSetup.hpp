/**
 * @file WiringGpioSetup.hpp
 * @brief Однократная инициализация WiringPi/WiringOP, общая для линий ввода и вывода.
 */

#pragma once

#include <mutex>
#include <stdexcept>

#include <wiringPi.h>

namespace WiringGpioDetail
{

/**
 * @brief Вызывает wiringPiSetupPhys() один раз на процесс.
 * @throws std::runtime_error при неудаче
 */
inline void ensureSetup()
{
    static std::once_flag setupOnce;
    std::call_once(setupOnce, []() {
        if (wiringPiSetupPhys() < 0) {
            throw std::runtime_error(
                "wiringPi: wiringPiSetupPhys() не удался (нет прав на /dev/mem?)");
        }
    });
}

} // namespace WiringGpioDetail
