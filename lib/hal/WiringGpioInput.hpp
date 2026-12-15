/**
 * @file WiringGpioInput.hpp
 * @brief Линия ввода GPIO через WiringPi/WiringOP.
 */

#pragma once

/**
 * @class WiringGpioInput
 * @brief Цифровая линия ввода поверх WiringPi/WiringOP.
 *
 * Номер линии - физический номер пина на разъёме платы
 * (wiringPiSetupPhys()), как у WiringGpioLine; инициализация библиотеки
 * общая и выполняется один раз на процесс. Предназначена для сигнала BUSY
 * e-paper панели.
 *
 * WiringOP обращается к регистрам напрямую (/dev/mem на Orange Pi),
 * поэтому на одноплатниках без gpiomem процесс должен работать от root.
 */
class WiringGpioInput
{
public:
    /**
     * @brief Инициализирует WiringPi при первом обращении и переводит
     *        линию в режим входа.
     * @param pinNumber физический номер пина на разъёме платы
     * @throws std::runtime_error если инициализация не удалась
     */
    explicit WiringGpioInput(int pinNumber);

    /**
     * @brief Читает уровень линии.
     * @return true = высокий, false = низкий
     */
    bool read() const;

private:
    int m_pin; ///< физический номер линии
};
