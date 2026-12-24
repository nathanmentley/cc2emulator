#pragma once

#include <atomic>
#include <chrono>
#include <memory>
#include <thread>

#include <Compucolor/Common/IPluginManager.h>
#include <Compucolor/Memory/IMemory.h>
#include <Compucolor/Intel8080/IIntel8080Emulator.h>

#include "Intel8080.h"
#include "Intel8080EmulatorContext.h"

namespace Compucolor::Impl::Intel8080
{
    // Adapter around the vendored i8080 core. Start()/Reset() call i8080_init
    // and install memory/port callbacks; Step() executes one instruction and
    // returns the elapsed cycle count. Writes below 0x4000 are ignored to
    // protect the ROM; port accesses go through the injected IIntel8080Bus.
    class Intel8080Emulator: public Compucolor::Intel8080::IIntel8080Emulator {
        public:
            Intel8080Emulator(
                std::shared_ptr<Compucolor::Memory::IMemory> memory
            );

            void Start() override;

            void Stop() override;

            std::unique_ptr<boost::json::value> SaveState() override;

            void LoadState(std::shared_ptr<boost::json::value>) override;

            void Reset() override;

            void SetBus(std::shared_ptr<Compucolor::Intel8080::IIntel8080Bus> intel8080Bus) override;

            void SetDebugSink(std::shared_ptr<Compucolor::Debug::IDebugSink> sink) override;

            [[nodiscard]] Compucolor::Debug::CpuState GetState() const override;

            void RegisterInterrupt(uint8_t opcode) override;

            void CancelInterrupt(uint8_t opcode) override;

            bool IsInterruptPending() override;

            uint8_t GetPendingInterrupt() override;

            uint64_t Step() override;

            static std::shared_ptr<Compucolor::Intel8080::IIntel8080Emulator> Creator(
                Common::IPluginManager* manager
            );

        private:
            std::unique_ptr<Compucolor::Impl::Intel8080::Intel8080EmulatorContext> _context;
            std::unique_ptr<Compucolor::Impl::Intel8080::i8080> _cpu;
            std::shared_ptr<Compucolor::Memory::IMemory> _memory;
            std::shared_ptr<Compucolor::Debug::IDebugSink> _debugSink;

            static uint8_t ReadByte(void* userdata, uint16_t addr);
            static void WriteByte(void* userdata, uint16_t addr, uint8_t data);
            static uint8_t ReadPort(void* userdata, uint8_t port);
            static void WritePort(void* userdata, uint8_t port, uint8_t data);
    };
}