/**
 * @file WiringGpioLine.cpp
 * @brief Реализация WiringGpioLine: выход и запись уровня.
 */

#include "WiringGpioLine.hpp"

#include "WiringGpioSetup.hpp"

WiringGpioLine::WiringGpioLine(int pinNumber)
    : m_pin(pinNumber)
{
    WiringGpioDetail::ensureSetup();
    pinMode(m_pin, OUTPUT);
    digitalWrite(m_pin, LOW);
}

void WiringGpioLine::write(bool high)
{
    digitalWrite(m_pin, high ? HIGH : LOW);
}
