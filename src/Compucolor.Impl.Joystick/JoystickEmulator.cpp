#include "JoystickEmulator.h"

#include <stdexcept>
#include <string>
#include <utility>

namespace
{
    std::uint8_t ReadByte(const boost::json::object& state, const char* key)
    {
        const boost::json::value& value = state.at(key);
        std::uint64_t number = 0;

        if (value.is_uint64())
        {
            number = value.as_uint64();
        }
        else if (value.is_int64() && value.as_int64() >= 0)
        {
            number = static_cast<std::uint64_t>(value.as_int64());
        }
        else
        {
            throw std::runtime_error(
                std::string("Invalid joystick state field: ") + key
            );
        }

        if (number > 255)
        {
            throw std::runtime_error(
                std::string("Joystick state field out of range: ") + key
            );
        }

        return static_cast<std::uint8_t>(number);
    }
}

void Compucolor::Impl::Joystick::JoystickEmulator::Start()
{
}

void Compucolor::Impl::Joystick::JoystickEmulator::Stop()
{
    Reset();
}

std::unique_ptr<boost::json::value>
Compucolor::Impl::Joystick::JoystickEmulator::SaveState()
{
    std::lock_guard lock(_mutex);

    boost::json::object state;
    state["x"] = static_cast<std::uint64_t>(_state.x);
    state["y"] = static_cast<std::uint64_t>(_state.y);
    state["fire"] = _state.fire;

    return std::make_unique<boost::json::value>(std::move(state));
}

void Compucolor::Impl::Joystick::JoystickEmulator::LoadState(
    std::shared_ptr<boost::json::value> value
)
{
    if (!value || !value->is_object())
    {
        throw std::runtime_error("Invalid joystick emulator state");
    }

    const auto& state = value->as_object();

    const std::uint8_t x = ReadByte(state, "x");
    const std::uint8_t y = ReadByte(state, "y");

    if (!state.at("fire").is_bool())
    {
        throw std::runtime_error("Invalid joystick state field: fire");
    }

    const bool fire = state.at("fire").as_bool();

    std::lock_guard lock(_mutex);
    _state = { x, y, fire };
}

void Compucolor::Impl::Joystick::JoystickEmulator::Reset()
{
    std::lock_guard lock(_mutex);
    _state = {};
}

void Compucolor::Impl::Joystick::JoystickEmulator::SetEnabled(const bool enabled)
{
    std::lock_guard lock(_mutex);
    _enabled = enabled;

    if (!enabled)
    {
        _state.fire = false;
    }
}

bool Compucolor::Impl::Joystick::JoystickEmulator::IsEnabled() const
{
    std::lock_guard lock(_mutex);
    return _enabled;
}

void Compucolor::Impl::Joystick::JoystickEmulator::SetState(
    const std::uint8_t x,
    const std::uint8_t y,
    const bool fire
)
{
    std::lock_guard lock(_mutex);

    if (!_enabled)
    {
        return;
    }

    _state = { x, y, fire };
}

Compucolor::Joystick::JoystickState
Compucolor::Impl::Joystick::JoystickEmulator::GetState() const
{
    std::lock_guard lock(_mutex);
    return _state;
}

std::shared_ptr<Compucolor::Joystick::IJoystickEmulator>
Compucolor::Impl::Joystick::JoystickEmulator::Creator(
    Compucolor::Common::IPluginManager* manager
)
{
    (void)manager;

    return std::make_shared<JoystickEmulator>();
}
