#pragma once

#include <cstdint>
#include <memory>

#include <Compucolor/Intel8080/IIntel8080Bus.h>
#include <Compucolor/Joystick/IJoystickEmulator.h>
#include <Compucolor/Smc5027/ISmc5027Emulator.h>
#include <Compucolor/Tms5501/ITms5501Emulator.h>

namespace Compucolor::Impl::CompucolorII
{
    // Decodes 8080 I/O ports: 0x00-0x1F go to the TMS5501 (masked to 0x0F),
    // writes 0x60-0x7F go to the SMC5027 (masked to 0x0F), reads
    // 0x80-0x9F come from the CRT timing PROM, and the optional joystick
    // add-on answers on 0x20/0xA0 (X), 0x21/0xA1 (Y) and 0x30/0xB0 (status).
    // Other reads return the port number.
    class CompucolorIntel8080Bus: public Intel8080::IIntel8080Bus
    {
        public:
            CompucolorIntel8080Bus(
                std::shared_ptr<Compucolor::Smc5027::ISmc5027Emulator> smc5027,
                std::shared_ptr<Compucolor::Tms5501::ITms5501Emulator> tms5501,
                std::shared_ptr<Compucolor::Joystick::IJoystickEmulator> joystick = nullptr
            );
    
            uint8_t Read(uint8_t port) override;

            void Write(uint8_t port, uint8_t data) override;

            void SetDebugSink(std::shared_ptr<Compucolor::Debug::IDebugSink> sink) override;

        private:
            std::shared_ptr<Compucolor::Smc5027::ISmc5027Emulator> _smc5027;
            std::shared_ptr<Compucolor::Tms5501::ITms5501Emulator> _tms5501;
            std::shared_ptr<Compucolor::Joystick::IJoystickEmulator> _joystick;
            std::shared_ptr<Compucolor::Debug::IDebugSink> _debugSink;
    };
}
