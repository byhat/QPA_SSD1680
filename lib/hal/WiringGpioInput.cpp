/**
 * @file WiringGpioInput.cpp
 * @brief Реализация WiringGpioInput: вход и чтение уровня.
 */

#include "WiringGpioInput.hpp"

#include "WiringGpioSetup.hpp"

WiringGpioInput::WiringGpioInput(int pinNumber)
    : m_pin(pinNumber)
{
    WiringGpioDetail::ensureSetup();
    pinMode(m_pin, INPUT);
}

bool WiringGpioInput::read() const
{
    return digitalRead(m_pin) == HIGH;
}
