// SPDX-License-Identifier: Apache-2.0
#include "bindings_private.h"

#include <tactility/bundle.h>

#include <climits>
#include <cstring>
#include <string>

extern "C" {
#include <lauxlib.h>
}

namespace {

constexpr auto* BUNDLE_METATABLE = "tactility.bundle.Handle";

int push_failure(lua_State* state, const char* message) {
    lua_pushnil(state);
    lua_pushstring(state, message);
    return 2;
}

struct BundleHandle {
    Bundle* bundle;
};

Bundle* check_bundle(lua_State* state) {
    auto* handle = static_cast<BundleHandle*>(luaL_checkudata(state, 1, BUNDLE_METATABLE));
    if (handle->bundle == nullptr) {
        luaL_error(state, "bundle has been released");
    }
    return handle->bundle;
}

void push_string_value(lua_State* state, const Bundle* bundle, const char* key) {
    std::string value;
    value.resize(128);
    for (;;) {
        const error_t error = bundle_get_string(bundle, key, value.data(), value.size());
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
void put_value(lua_State* state, Bundle* bundle, const char* key, int value_index) {
    if (lua_isboolean(state, value_index)) {
        bundle_put_bool(bundle, key, lua_toboolean(state, value_index) != 0);
    } else if (lua_isinteger(state, value_index)) {
        const lua_Integer value = lua_tointeger(state, value_index);
        if (value >= INT32_MIN && value <= INT32_MAX) {
            bundle_put_int32(bundle, key, static_cast<int32_t>(value));
        } else {
            bundle_put_int64(bundle, key, static_cast<int64_t>(value));
        }
    } else if (lua_isstring(state, value_index)) {
        bundle_put_string(bundle, key, lua_tostring(state, value_index));
    } else {
        luaL_error(state, "bundle value must be a boolean, integer, or string");
    }
}

/** `tactility.bundle.new([table]) -> bundle` */
int bundle_new(lua_State* state) {
    Bundle* bundle = bundle_alloc();
    if (bundle == nullptr) {
        return push_failure(state, "could not allocate a bundle");
    }

    auto* handle = static_cast<BundleHandle*>(lua_newuserdatauv(state, sizeof(BundleHandle), 0));
    handle->bundle = bundle;
    luaL_setmetatable(state, BUNDLE_METATABLE);

    if (lua_istable(state, 1)) {
        lua_pushnil(state);
        while (lua_next(state, 1) != 0) {
            const char* key = lua_tostring(state, -2);
            if (key == nullptr) {
                luaL_error(state, "bundle keys must be strings");
            }
            put_value(state, bundle, key, -1);
            lua_pop(state, 1);
        }
    }

    return 1;
}

/** `bundle:set(key, value)` */
int bundle_set(lua_State* state) {
    Bundle* bundle = check_bundle(state);
    put_value(state, bundle, luaL_checkstring(state, 2), 3);
    return 0;
}

/** `bundle:get(key [, default]) -> value | default | nil` */
int bundle_get(lua_State* state) {
    const Bundle* bundle = check_bundle(state);
    const char* key = luaL_checkstring(state, 2);

    if (bundle_has_bool(bundle, key)) {
        lua_pushboolean(state, bundle_get_bool(bundle, key));
    } else if (bundle_has_int32(bundle, key)) {
        lua_pushinteger(state, bundle_get_int32(bundle, key));
    } else if (bundle_has_int64(bundle, key)) {
        lua_pushinteger(state, static_cast<lua_Integer>(bundle_get_int64(bundle, key)));
    } else if (bundle_has_string(bundle, key)) {
        push_string_value(state, bundle, key);
    } else {
        if (lua_gettop(state) >= 3) {
            lua_pushvalue(state, 3);
        } else {
            lua_pushnil(state);
        }
    }
    return 1;
}

/** `bundle:has(key) -> bool` */
int bundle_has(lua_State* state) {
    const Bundle* bundle = check_bundle(state);
    const char* key = luaL_checkstring(state, 2);
    lua_pushboolean(
        state,
        bundle_has_bool(bundle, key) || bundle_has_int32(bundle, key) ||
            bundle_has_int64(bundle, key) || bundle_has_string(bundle, key)
    );
    return 1;
}

/** `bundle:type(key) -> "bool" | "int32" | "int64" | "string" | nil` */
int bundle_type(lua_State* state) {
    const Bundle* bundle = check_bundle(state);
    const char* key = luaL_checkstring(state, 2);
    if (bundle_has_bool(bundle, key)) {
        lua_pushliteral(state, "bool");
    } else if (bundle_has_int32(bundle, key)) {
        lua_pushliteral(state, "int32");
    } else if (bundle_has_int64(bundle, key)) {
        lua_pushliteral(state, "int64");
    } else if (bundle_has_string(bundle, key)) {
        lua_pushliteral(state, "string");
    } else {
        lua_pushnil(state);
    }
    return 1;
}

/** `bundle:clone() -> bundle` */
int lua_bundle_clone(lua_State* state) {
    Bundle* clone = ::bundle_clone(check_bundle(state));
    if (clone == nullptr) {
        return push_failure(state, "could not clone the bundle");
    }

    auto* handle = static_cast<BundleHandle*>(lua_newuserdatauv(state, sizeof(BundleHandle), 0));
    handle->bundle = clone;
    luaL_setmetatable(state, BUNDLE_METATABLE);
    return 1;
}

int bundle_gc(lua_State* state) {
    auto* handle = static_cast<BundleHandle*>(luaL_checkudata(state, 1, BUNDLE_METATABLE));
    if (handle->bundle != nullptr) {
        bundle_free(handle->bundle);
        handle->bundle = nullptr;
    }
    return 0;
}

const luaL_Reg bundle_methods[] = {
    { "set", bundle_set },
    { "get", bundle_get },
    { "has", bundle_has },
    { "type", bundle_type },
    { "clone", lua_bundle_clone },
    { nullptr, nullptr },
};

const luaL_Reg bundle_functions[] = {
    { "new", bundle_new },
    { nullptr, nullptr },
};

} // namespace

void lua_bindings_open_bundle(lua_State* state) {
    luaL_newmetatable(state, BUNDLE_METATABLE);
    luaL_newlib(state, bundle_methods);
    lua_setfield(state, -2, "__index");
    lua_pushcfunction(state, bundle_gc);
    lua_setfield(state, -2, "__gc");
    lua_pushboolean(state, 0);
    lua_setfield(state, -2, "__metatable");
    lua_pop(state, 1);

    luaL_newlib(state, bundle_functions);
    lua_setfield(state, -2, "bundle");
}
