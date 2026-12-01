// SPDX-License-Identifier: Apache-2.0
#include "bindings_private.h"

#include <tactility/preferences.h>

#include <climits>
#include <string>

extern "C" {
#include <lauxlib.h>
}

namespace {

constexpr auto* PREFERENCES_METATABLE = "tactility.preferences.Handle";

int push_failure(lua_State* state, const char* message) {
    lua_pushnil(state);
    lua_pushstring(state, message);
    return 2;
}

struct PreferencesHandle {
    Preferences* preferences;
    bool closed;
};

Preferences* check_preferences(lua_State* state) {
    auto* handle = static_cast<PreferencesHandle*>(luaL_checkudata(state, 1, PREFERENCES_METATABLE));
    if (handle->preferences == nullptr || handle->closed) {
        luaL_error(state, "preferences store is closed");
    }
    return handle->preferences;
}

void push_string_value(lua_State* state, const Preferences* preferences, const char* key) {
    std::string value;
    value.resize(128);
    for (;;) {
        const error_t error = preferences_opt_string(preferences, key, value.data(), value.size());
        if (error == ERROR_NONE) {
            lua_pushstring(state, value.c_str());
            return;
        }
        if (error != ERROR_BUFFER_OVERFLOW || value.size() >= 16 * 1024) {
            lua_pushnil(state);
            return;
        }
        value.resize(value.size() * 2);
    }
}

/** Reads the value at @a value_index and stores it. Raises on unsupported types. */
void put_value(lua_State* state, Preferences* preferences, const char* key, int value_index) {
    if (lua_isboolean(state, value_index)) {
        preferences_put_bool(preferences, key, lua_toboolean(state, value_index) != 0);
    } else if (lua_isinteger(state, value_index)) {
        const lua_Integer value = lua_tointeger(state, value_index);
        if (value >= INT32_MIN && value <= INT32_MAX) {
            preferences_put_int32(preferences, key, static_cast<int32_t>(value));
        } else {
            preferences_put_int64(preferences, key, static_cast<int64_t>(value));
        }
    } else if (lua_isstring(state, value_index)) {
        preferences_put_string(preferences, key, lua_tostring(state, value_index));
    } else {
        luaL_error(state, "preference value must be a boolean, integer, or string");
    }
}

/** `tactility.preferences.open(path) -> store | nil, reason` */
int preferences_open_lua(lua_State* state) {
    const char* path = luaL_checkstring(state, 1);
    Preferences* preferences = preferences_open(path);
    if (preferences == nullptr) {
        return push_failure(state, "could not open the preferences file");
    }

    auto* handle = static_cast<PreferencesHandle*>(lua_newuserdatauv(state, sizeof(PreferencesHandle), 0));
    handle->preferences = preferences;
    handle->closed = false;
    luaL_setmetatable(state, PREFERENCES_METATABLE);
    return 1;
}

/** `store:set(key, value)` */
int preferences_set(lua_State* state) {
    Preferences* preferences = check_preferences(state);
    put_value(state, preferences, luaL_checkstring(state, 2), 3);
    return 0;
}

/** `store:get(key [, default]) -> value | default | nil` */
int preferences_get(lua_State* state) {
    const Preferences* preferences = check_preferences(state);
    const char* key = luaL_checkstring(state, 2);

    if (preferences_has_bool(preferences, key)) {
        bool value = false;
        preferences_opt_bool(preferences, key, &value);
        lua_pushboolean(state, value);
    } else if (preferences_has_int32(preferences, key)) {
        int32_t value = 0;
        preferences_opt_int32(preferences, key, &value);
        lua_pushinteger(state, value);
    } else if (preferences_has_int64(preferences, key)) {
        int64_t value = 0;
        preferences_opt_int64(preferences, key, &value);
        lua_pushinteger(state, static_cast<lua_Integer>(value));
    } else if (preferences_has_string(preferences, key)) {
        push_string_value(state, preferences, key);
    } else {
        if (lua_gettop(state) >= 3) {
            lua_pushvalue(state, 3);
        } else {
            lua_pushnil(state);
        }
    }
    return 1;
}

/** `store:has(key) -> bool` */
int preferences_has(lua_State* state) {
    const Preferences* preferences = check_preferences(state);
    const char* key = luaL_checkstring(state, 2);
    lua_pushboolean(
        state,
        preferences_has_bool(preferences, key) || preferences_has_int32(preferences, key) ||
            preferences_has_int64(preferences, key) || preferences_has_string(preferences, key)
    );
    return 1;
}

/** `store:type(key) -> "bool" | "int32" | "int64" | "string" | nil` */
int preferences_type(lua_State* state) {
    const Preferences* preferences = check_preferences(state);
    const char* key = luaL_checkstring(state, 2);
    if (preferences_has_bool(preferences, key)) {
        lua_pushliteral(state, "bool");
    } else if (preferences_has_int32(preferences, key)) {
        lua_pushliteral(state, "int32");
    } else if (preferences_has_int64(preferences, key)) {
        lua_pushliteral(state, "int64");
    } else if (preferences_has_string(preferences, key)) {
        lua_pushliteral(state, "string");
    } else {
        lua_pushnil(state);
    }
    return 1;
}

/** `store:close()` - writes pending changes and releases the store. */
int preferences_close_lua(lua_State* state) {
    auto* handle = static_cast<PreferencesHandle*>(luaL_checkudata(state, 1, PREFERENCES_METATABLE));
    if (handle->preferences != nullptr && !handle->closed) {
        preferences_close(handle->preferences);
        handle->preferences = nullptr;
        handle->closed = true;
    }
    return 0;
}

int preferences_gc(lua_State* state) {
    auto* handle = static_cast<PreferencesHandle*>(luaL_checkudata(state, 1, PREFERENCES_METATABLE));
    if (handle->preferences != nullptr && !handle->closed) {
        preferences_close(handle->preferences);
        handle->preferences = nullptr;
        handle->closed = true;
    }
    return 0;
}

const luaL_Reg preferences_methods[] = {
    { "set", preferences_set },
    { "get", preferences_get },
    { "has", preferences_has },
    { "type", preferences_type },
    { "close", preferences_close_lua },
    { nullptr, nullptr },
};

const luaL_Reg preferences_functions[] = {
    { "open", preferences_open_lua },
    { nullptr, nullptr },
};

} // namespace

void lua_bindings_open_preferences(lua_State* state) {
    luaL_newmetatable(state, PREFERENCES_METATABLE);
    luaL_newlib(state, preferences_methods);
    lua_setfield(state, -2, "__index");
    lua_pushcfunction(state, preferences_gc);
    lua_setfield(state, -2, "__gc");
    lua_pushboolean(state, 0);
    lua_setfield(state, -2, "__metatable");
    lua_pop(state, 1);

    luaL_newlib(state, preferences_functions);
    lua_setfield(state, -2, "preferences");
}
