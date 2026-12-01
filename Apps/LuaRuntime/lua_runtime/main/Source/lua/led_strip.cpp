// SPDX-License-Identifier: Apache-2.0
#include "bindings_private.h"

#include <tactility/device.h>
#include <tactility/drivers/led_strip.h>

extern "C" {
#include <lauxlib.h>
}

namespace {

constexpr auto* LED_STRIP_METATABLE = "tactility.led_strip.Handle";

struct LedStripHandle {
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

LedStripHandle* check_handle(lua_State* state, int index) {
    auto* handle = static_cast<LedStripHandle*>(luaL_checkudata(state, index, LED_STRIP_METATABLE));
    if (handle->released) {
        luaL_error(state, "LED strip handle has already been released");
    }
    return handle;
}

Device* check_device(lua_State* state, int index) {
    return check_handle(state, index)->device;
}

void push_handle(lua_State* state, Device* device) {
    auto* handle = static_cast<LedStripHandle*>(lua_newuserdatauv(state, sizeof(LedStripHandle), 0));
    handle->device = device;
    handle->released = false;
    luaL_setmetatable(state, LED_STRIP_METATABLE);
}

int handle_gc(lua_State* state) {
    auto* handle = static_cast<LedStripHandle*>(luaL_checkudata(state, 1, LED_STRIP_METATABLE));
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

bool check_color_channel(lua_State* state, int index, uint8_t* out_value) {
    const lua_Integer value = luaL_checkinteger(state, index);
    if (value < 0 || value > 255) {
        luaL_error(state, "color channels must be between 0 and 255");
        return false;
    }
    *out_value = static_cast<uint8_t>(value);
    return true;
}

LedRgb read_color(lua_State* state, int first_index) {
    LedRgb color {};
    check_color_channel(state, first_index, &color.r);
    check_color_channel(state, first_index + 1, &color.g);
    check_color_channel(state, first_index + 2, &color.b);
    return color;
}

/** Reads an optional brightness (0..255); returns -1 when it was not passed. */
int read_optional_brightness(lua_State* state, int index) {
    if (lua_gettop(state) < index || lua_isnil(state, index)) {
        return -1;
    }
    const lua_Integer brightness = luaL_checkinteger(state, index);
    if (brightness < 0 || brightness > 255) {
        luaL_error(state, "brightness must be between 0 and 255");
    }
    return static_cast<int>(brightness);
}

/**
 * `tactility.led_strip.get([name]) -> handle | nil, reason`
 * Without a name, returns the first active LED strip.
 */
int led_strip_get(lua_State* state) {
    const char* name = luaL_optstring(state, 1, nullptr);
    Device* device = nullptr;
    error_t error = name != nullptr
        ? device_get_by_name(name, &device)
        : device_get_first_active_by_type(&LED_STRIP_TYPE, &device);
    if (error == ERROR_NONE && device_get_type(device) != &LED_STRIP_TYPE) {
        device_put(device);
        error = ERROR_INVALID_ARGUMENT;
    }
    if (error != ERROR_NONE) {
        return push_failure(state, error);
    }

    push_handle(state, device);
    return 1;
}

/** `handle:length() -> count | nil, reason` */
int lua_led_strip_length(lua_State* state) {
    uint16_t length = 0;
    const error_t error = led_strip_get_length(check_device(state, 1), &length);
    if (error != ERROR_NONE) {
        return push_failure(state, error);
    }
    lua_pushinteger(state, length);
    return 1;
}

/** `handle:set(index, r, g, b [, brightness])` (index is 0-based) */
int lua_led_strip_set(lua_State* state) {
    Device* device = check_device(state, 1);
    const lua_Integer index = luaL_checkinteger(state, 2);
    if (index < 0) {
        return push_failure(state, ERROR_INVALID_ARGUMENT);
    }
    const LedRgb color = read_color(state, 3);
    const int brightness = read_optional_brightness(state, 6);
    const error_t error = brightness < 0
        ? led_strip_set_single_led_color(device, static_cast<size_t>(index), color)
        : led_strip_set_single_led_color_and_brightness(
              device,
              static_cast<size_t>(index),
              color,
              static_cast<uint8_t>(brightness)
          );
    return push_result(state, error);
}

/** `handle:fill(first, count, r, g, b [, brightness])` (first and count are 0-based/count) */
int lua_led_strip_fill(lua_State* state) {
    Device* device = check_device(state, 1);
    const lua_Integer first = luaL_checkinteger(state, 2);
    const lua_Integer count = luaL_checkinteger(state, 3);
    if (first < 0 || count <= 0) {
        return push_failure(state, ERROR_INVALID_ARGUMENT);
    }
    const LedRgb color = read_color(state, 4);
    const int brightness = read_optional_brightness(state, 7);
    const error_t error = brightness < 0
        ? led_strip_fill_led_range_color(device, static_cast<size_t>(first), static_cast<size_t>(count), color)
        : led_strip_fill_led_range_color_and_brightness(
              device,
              static_cast<size_t>(first),
              static_cast<size_t>(count),
              color,
              static_cast<uint8_t>(brightness)
          );
    return push_result(state, error);
}

/** `handle:set_brightness(value)` (0..255) */
int lua_led_strip_set_brightness(lua_State* state) {
    const lua_Integer brightness = luaL_checkinteger(state, 2);
    if (brightness < 0 || brightness > 255) {
        return push_failure(state, ERROR_INVALID_ARGUMENT);
    }
    return push_result(state, led_strip_set_brightness(check_device(state, 1), static_cast<uint8_t>(brightness)));
}

/** `handle:show()` */
int lua_led_strip_show(lua_State* state) {
    return push_result(state, led_strip_show(check_device(state, 1)));
}

/** `handle:clear()` */
int lua_led_strip_clear(lua_State* state) {
    return push_result(state, led_strip_clear(check_device(state, 1)));
}

const luaL_Reg led_strip_methods[] = {
    { "length", lua_led_strip_length },
    { "set", lua_led_strip_set },
    { "fill", lua_led_strip_fill },
    { "set_brightness", lua_led_strip_set_brightness },
    { "show", lua_led_strip_show },
    { "clear", lua_led_strip_clear },
    { "release", handle_release },
    { nullptr, nullptr },
};

const luaL_Reg led_strip_functions[] = {
    { "get", led_strip_get },
    { nullptr, nullptr },
};

} // namespace

void lua_bindings_open_led_strip(lua_State* state) {
    luaL_newmetatable(state, LED_STRIP_METATABLE);
    luaL_newlib(state, led_strip_methods);
    lua_setfield(state, -2, "__index");
    lua_pushcfunction(state, handle_gc);
    lua_setfield(state, -2, "__gc");
    lua_pushboolean(state, 0);
    lua_setfield(state, -2, "__metatable");
    lua_pop(state, 1);

    luaL_newlib(state, led_strip_functions);
    lua_setfield(state, -2, "led_strip");
}
