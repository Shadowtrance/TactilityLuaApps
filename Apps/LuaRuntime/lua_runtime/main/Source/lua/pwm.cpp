// SPDX-License-Identifier: Apache-2.0
#include "bindings_private.h"

#include <tactility/device.h>
#include <tactility/drivers/pwm.h>

#include <cstdint>

extern "C" {
#include <lauxlib.h>
}

namespace {

constexpr auto* PWM_METATABLE = "tactility.pwm.Handle";

struct PwmHandle {
    Device* device;
    bool released;
};

int push_failure(lua_State* state, error_t error) {
    lua_pushnil(state);
    lua_pushstring(state, error_to_string(error));
    return 2;
}

int push_result(lua_State* state, error_t error) {
    if (error == ERROR_NONE) {
        lua_pushboolean(state, 1);
        return 1;
    }
    return push_failure(state, error);
}

PwmHandle* check_handle(lua_State* state, int index) {
    auto* handle = static_cast<PwmHandle*>(luaL_checkudata(state, index, PWM_METATABLE));
    if (handle->released) {
        luaL_error(state, "PWM handle has already been released");
    }
    return handle;
}

Device* check_device(lua_State* state, int index) {
    return check_handle(state, index)->device;
}

void push_handle(lua_State* state, Device* device) {
    auto* handle = static_cast<PwmHandle*>(lua_newuserdatauv(state, sizeof(PwmHandle), 0));
    handle->device = device;
    handle->released = false;
    luaL_setmetatable(state, PWM_METATABLE);
}

int handle_gc(lua_State* state) {
    auto* handle = static_cast<PwmHandle*>(luaL_checkudata(state, 1, PWM_METATABLE));
    if (!handle->released) {
        device_put(handle->device);
        handle->released = true;
    }
    return 0;
}

int handle_release(lua_State* state) {
    auto* handle = check_handle(state, 1);
    device_put(handle->device);
    handle->released = true;
    return 0;
}

/**
 * `tactility.pwm.get([name]) -> handle | nil, reason`
 * Without a name, returns the first active PWM device.
 */
int pwm_get(lua_State* state) {
    const char* name = luaL_optstring(state, 1, nullptr);
    Device* device = nullptr;
    error_t error = name != nullptr
        ? device_get_by_name(name, &device)
        : device_get_first_active_by_type(&PWM_TYPE, &device);
    if (error == ERROR_NONE && device_get_type(device) != &PWM_TYPE) {
        device_put(device);
        error = ERROR_INVALID_ARGUMENT;
    }
    if (error != ERROR_NONE) {
        return push_failure(state, error);
    }

    push_handle(state, device);
    return 1;
}

/** `handle:set_period(nanoseconds)` */
int lua_pwm_set_period(lua_State* state) {
    const lua_Integer period = luaL_checkinteger(state, 2);
    if (period <= 0 || period > UINT32_MAX) {
        return push_failure(state, ERROR_INVALID_ARGUMENT);
    }
    return push_result(state, pwm_set_period(check_device(state, 1), static_cast<uint32_t>(period)));
}

/** `handle:get_period() -> nanoseconds | nil, reason` */
int lua_pwm_get_period(lua_State* state) {
    uint32_t period = 0;
    const error_t error = pwm_get_period(check_device(state, 1), &period);
    if (error != ERROR_NONE) {
        return push_failure(state, error);
    }
    lua_pushinteger(state, period);
    return 1;
}

/** `handle:set_frequency(hertz)` */
int lua_pwm_set_frequency(lua_State* state) {
    const lua_Integer frequency = luaL_checkinteger(state, 2);
    if (frequency <= 0) {
        return push_failure(state, ERROR_INVALID_ARGUMENT);
    }
    const uint32_t period = static_cast<uint32_t>(1000000000LL / frequency);
    if (period == 0) {
        return push_failure(state, ERROR_INVALID_ARGUMENT);
    }
    return push_result(state, pwm_set_period(check_device(state, 1), period));
}

/** `handle:set_duty(nanoseconds)` */
int lua_pwm_set_duty(lua_State* state) {
    const lua_Integer duty = luaL_checkinteger(state, 2);
    if (duty < 0 || duty > UINT32_MAX) {
        return push_failure(state, ERROR_INVALID_ARGUMENT);
    }
    return push_result(state, pwm_set_duty(check_device(state, 1), static_cast<uint32_t>(duty)));
}

/** `handle:get_duty() -> nanoseconds | nil, reason` */
int lua_pwm_get_duty(lua_State* state) {
    uint32_t duty = 0;
    const error_t error = pwm_get_duty(check_device(state, 1), &duty);
    if (error != ERROR_NONE) {
        return push_failure(state, error);
    }
    lua_pushinteger(state, duty);
    return 1;
}

/** `handle:set_duty_percent(percent)` */
int lua_pwm_set_duty_percent(lua_State* state) {
    Device* device = check_device(state, 1);
    const lua_Number percent = luaL_checknumber(state, 2);
    if (percent < 0 || percent > 100) {
        return push_failure(state, ERROR_INVALID_ARGUMENT);
    }
    uint32_t period = 0;
    error_t error = pwm_get_period(device, &period);
    if (error != ERROR_NONE) {
        return push_failure(state, error);
    }
    const uint32_t duty = static_cast<uint32_t>(static_cast<double>(period) * percent / 100.0);
    return push_result(state, pwm_set_duty(device, duty));
}

/** `handle:set_inverted(bool)` */
int lua_pwm_set_inverted(lua_State* state) {
    return push_result(state, pwm_set_inverted(check_device(state, 1), lua_toboolean(state, 2) != 0));
}

/** `handle:is_inverted() -> bool | nil, reason` */
int lua_pwm_is_inverted(lua_State* state) {
    bool inverted = false;
    const error_t error = pwm_is_inverted(check_device(state, 1), &inverted);
    if (error != ERROR_NONE) {
        return push_failure(state, error);
    }
    lua_pushboolean(state, inverted);
    return 1;
}

/** `handle:enable()` */
int lua_pwm_enable(lua_State* state) {
    return push_result(state, pwm_enable(check_device(state, 1)));
}

/** `handle:disable()` */
int lua_pwm_disable(lua_State* state) {
    return push_result(state, pwm_disable(check_device(state, 1)));
}

/** `handle:is_enabled() -> bool | nil, reason` */
int lua_pwm_is_enabled(lua_State* state) {
    bool enabled = false;
    const error_t error = pwm_is_enabled(check_device(state, 1), &enabled);
    if (error != ERROR_NONE) {
        return push_failure(state, error);
    }
    lua_pushboolean(state, enabled);
    return 1;
}

const luaL_Reg pwm_methods[] = {
    { "set_period", lua_pwm_set_period },
    { "get_period", lua_pwm_get_period },
    { "set_frequency", lua_pwm_set_frequency },
    { "set_duty", lua_pwm_set_duty },
    { "get_duty", lua_pwm_get_duty },
    { "set_duty_percent", lua_pwm_set_duty_percent },
    { "set_inverted", lua_pwm_set_inverted },
    { "is_inverted", lua_pwm_is_inverted },
    { "enable", lua_pwm_enable },
    { "disable", lua_pwm_disable },
    { "is_enabled", lua_pwm_is_enabled },
    { "release", handle_release },
    { nullptr, nullptr },
};

const luaL_Reg pwm_functions[] = {
    { "get", pwm_get },
    { nullptr, nullptr },
};

} // namespace

void lua_bindings_open_pwm(lua_State* state) {
    luaL_newmetatable(state, PWM_METATABLE);
    luaL_newlib(state, pwm_methods);
    lua_setfield(state, -2, "__index");
    lua_pushcfunction(state, handle_gc);
    lua_setfield(state, -2, "__gc");
    lua_pushboolean(state, 0);
    lua_setfield(state, -2, "__metatable");
    lua_pop(state, 1);

    luaL_newlib(state, pwm_functions);
    lua_setfield(state, -2, "pwm");
}
