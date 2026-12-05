// SPDX-License-Identifier: Apache-2.0
#include "bindings_private.h"

#include <json/reader.h>
#include <json/writer.h>

#include <cstring>
#include <string>

extern "C" {
#include <lauxlib.h>
}

/**
 * `tactility.json`
 *
 * Lua tables in, Lua tables out, on top of the json-stream module. Objects become string-keyed
 * tables and arrays become 1-based sequences. JSON `null` is a sentinel
 * (`tactility.json.null`) rather than nil, so array slots and object fields keep their position
 * and existence.
 *
 * json-stream parses and writes incrementally without allocating a document tree, which is why it
 * replaced cJSON: a device should reject a hostile or accidentally huge payload with an error
 * without first materializing it in PSRAM. The depth limit also bounds recursive Lua stack use.
 */

namespace {

constexpr size_t MAX_INPUT_BYTES = 512 * 1024;
constexpr size_t MAX_OUTPUT_BYTES = 512 * 1024;
constexpr int MAX_DEPTH = 60;

/** A unique light userdata value that means JSON null. Also exposed as json.null. */
char NULL_SENTINEL = 0;

int push_failure(lua_State* state, const char* message) {
    lua_pushnil(state);
    lua_pushstring(state, message);
    return 2;
}

void push_null(lua_State* state) {
    lua_pushlightuserdata(state, &NULL_SENTINEL);
}

bool is_null(lua_State* state, int index) {
    return lua_type(state, index) == LUA_TLIGHTUSERDATA &&
           lua_touserdata(state, index) == &NULL_SENTINEL;
}

/** Receives a part of a JSON string. */
void add_string_chunk(void* context, const char* data, size_t size) {
    static_cast<std::string*>(context)->append(data, size);
}

/**
 * Pushes one value from the reader. Returns false on any parse/limit/stack failure; the caller
 * resets the Lua stack to a saved base, so partially built containers don't need unwinding here.
 */
bool push_value(lua_State* state, JsonReader* reader, int depth) {
    if (depth > MAX_DEPTH) {
        return false;
    }

    switch (json_reader_peek(reader)) {
        case JSON_TYPE_OBJECT: {
            if (!json_reader_enter_object(reader)) {
                return false;
            }
            lua_createtable(state, 0, 0);
            const char* key = nullptr;
            size_t key_length = 0;
            while (json_reader_next_key(reader, &key, &key_length)) {
                lua_pushlstring(state, key, key_length);
                if (!push_value(state, reader, depth + 1)) {
                    return false;
                }
                lua_settable(state, -3);
            }
            return true;
        }

        case JSON_TYPE_ARRAY: {
            if (!json_reader_enter_array(reader)) {
                return false;
            }
            lua_createtable(state, 0, 0);
            lua_Integer index = 1;
            while (json_reader_next_item(reader)) {
                if (!push_value(state, reader, depth + 1)) {
                    return false;
                }
                lua_seti(state, -2, index++);
            }
            return true;
        }

        case JSON_TYPE_STRING: {
            std::string value;
            if (!json_reader_read_string_chunks(reader, add_string_chunk, &value)) {
                return false;
            }
            lua_pushlstring(state, value.data(), value.size());
            return true;
        }

        case JSON_TYPE_NUMBER: {
            double value = 0;
            if (!json_reader_read_double(reader, &value)) {
                return false;
            }
            // Keep integers as Lua integers where the double exactly represents them.
            if (value >= -9007199254740992.0 && value <= 9007199254740992.0 &&
                value == static_cast<double>(static_cast<long long>(value))) {
                lua_pushinteger(state, static_cast<lua_Integer>(value));
            } else {
                lua_pushnumber(state, static_cast<lua_Number>(value));
            }
            return true;
        }

        case JSON_TYPE_BOOL: {
            bool value = false;
            if (!json_reader_read_bool(reader, &value)) {
                return false;
            }
            lua_pushboolean(state, value ? 1 : 0);
            return true;
        }

        case JSON_TYPE_NULL:
            if (!json_reader_read_null(reader)) {
                return false;
            }
            push_null(state);
            return true;

        case JSON_TYPE_NONE:
        default:
            return false;
    }
}

/**
 * `tactility.json.decode(text) -> table | nil, reason`
 *
 * Parses JSON into Lua tables. Arrays are 1-based and JSON null is
 * `tactility.json.null`, so array slots keep their position.
 */
int json_decode(lua_State* state) {
    size_t length = 0;
    const char* text = luaL_checklstring(state, 1, &length);
    if (length > MAX_INPUT_BYTES) {
        return push_failure(state, "JSON input is too large");
    }

    if (!lua_checkstack(state, MAX_DEPTH + 8)) {
        return push_failure(state, "not enough stack to decode JSON");
    }

    JsonReader reader;
    json_reader_init_memory(&reader, text, length);

    const int base = lua_gettop(state);
    if (!push_value(state, &reader, 0) || !json_reader_finish(&reader)) {
        lua_settop(state, base);
        const char* message = json_reader_get_error_message(&reader);
        if (message == nullptr || *message == '\0') {
            message = "parse error";
        }
        lua_pushnil(state);
        lua_pushfstring(
            state,
            "invalid JSON near byte %d: %s",
            static_cast<int>(json_reader_get_offset(&reader)),
            message
        );
        return 2;
    }

    return 1;
}

bool is_array_table(lua_State* state, int index, lua_Integer* out_count) {
    const int table_index = lua_absindex(state, index);
    const lua_Integer length = luaL_len(state, table_index);
    if (length > 0) {
        for (lua_Integer i = 1; i <= length; i++) {
            lua_geti(state, table_index, i);
            const bool missing = lua_isnil(state, -1);
            lua_pop(state, 1);
            if (missing) {
                return false;
            }
        }
    }

    lua_pushnil(state);
    while (lua_next(state, table_index) != 0) {
        lua_pop(state, 1); // value
        if (lua_type(state, -1) != LUA_TNUMBER) {
            lua_pop(state, 1); // key
            return false;
        }
        const lua_Number key = lua_tonumber(state, -1);
        if (key != static_cast<lua_Number>(static_cast<lua_Integer>(key)) ||
            key < 1 || key > static_cast<lua_Number>(length)) {
            lua_pop(state, 1);
            return false;
        }
        // Keep the key: lua_next needs it to find the following entry.
    }

    *out_count = length;
    return true;
}

struct JsonSinkState {
    std::string text;
    bool overflow = false;
};

bool write_json_chunk(void* context, const char* data, size_t size) {
    auto* sink = static_cast<JsonSinkState*>(context);
    if (sink->text.size() + size > MAX_OUTPUT_BYTES) {
        sink->overflow = true;
        return false;
    }
    sink->text.append(data, size);
    return true;
}

bool encode_value(lua_State* state, int index, int depth, JsonWriter* writer, const char** error);

bool encode_table(lua_State* state, int index, int depth, JsonWriter* writer, const char** error) {
    const int table_index = lua_absindex(state, index);
    lua_Integer count = 0;
    if (is_array_table(state, table_index, &count)) {
        if (!json_writer_begin_array(writer)) {
            *error = json_writer_get_error_message(writer);
            return false;
        }
        for (lua_Integer i = 1; i <= count; i++) {
            lua_geti(state, table_index, i);
            const bool ok = encode_value(state, -1, depth + 1, writer, error);
            lua_pop(state, 1);
            if (!ok) {
                return false;
            }
        }
        if (!json_writer_end_array(writer)) {
            *error = json_writer_get_error_message(writer);
            return false;
        }
        return true;
    }

    if (!json_writer_begin_object(writer)) {
        *error = json_writer_get_error_message(writer);
        return false;
    }

    lua_pushnil(state);
    while (lua_next(state, table_index) != 0) {
        if (lua_type(state, -2) != LUA_TSTRING) {
            lua_pop(state, 2);
            *error = "object keys must be strings";
            return false;
        }

        size_t key_length = 0;
        const char* key = lua_tolstring(state, -2, &key_length);
        if (key == nullptr || std::memchr(key, '\0', key_length) != nullptr) {
            lua_pop(state, 2);
            *error = "object keys with NUL bytes cannot be encoded as JSON";
            return false;
        }

        if (!json_writer_key(writer, key)) {
            lua_pop(state, 2);
            *error = json_writer_get_error_message(writer);
            return false;
        }

        if (!encode_value(state, -1, depth + 1, writer, error)) {
            lua_pop(state, 2);
            return false;
        }
        lua_pop(state, 1); // value, keep key for lua_next
    }

    if (!json_writer_end_object(writer)) {
        *error = json_writer_get_error_message(writer);
        return false;
    }
    return true;
}

bool encode_value(lua_State* state, int index, int depth, JsonWriter* writer, const char** error) {
    if (depth > MAX_DEPTH) {
        *error = "value is nested too deeply";
        return false;
    }

    switch (lua_type(state, index)) {
        case LUA_TNIL:
            if (!json_writer_null(writer)) break;
            return true;
        case LUA_TBOOLEAN:
            if (!json_writer_bool(writer, lua_toboolean(state, index) != 0)) break;
            return true;
        case LUA_TNUMBER:
            if (lua_isinteger(state, index)) {
                if (!json_writer_int64(writer, static_cast<int64_t>(lua_tointeger(state, index)))) break;
            } else {
                if (!json_writer_double(writer, static_cast<double>(lua_tonumber(state, index)))) break;
            }
            return true;
        case LUA_TSTRING: {
            size_t length = 0;
            const char* text = lua_tolstring(state, index, &length);
            if (text != nullptr && std::memchr(text, '\0', length) != nullptr) {
                *error = "strings with NUL bytes cannot be encoded as JSON";
                return false;
            }
            if (!json_writer_string_n(writer, text, length)) break;
            return true;
        }
        case LUA_TLIGHTUSERDATA:
            if (is_null(state, index)) {
                if (!json_writer_null(writer)) break;
                return true;
            }
            break;
        case LUA_TTABLE:
            return encode_table(state, index, depth, writer, error);
        default:
            break;
    }

    if (*error == nullptr) {
        *error = json_writer_get_error_message(writer);
    }
    if (*error == nullptr || **error == '\0') {
        *error = "only nil, booleans, numbers, strings, json.null and tables can be encoded";
    }
    return false;
}

/**
 * `tactility.json.encode(value) -> string | nil, reason`
 *
 * Serializes Lua tables. A table with only consecutive integer keys becomes a
 * JSON array, any other table becomes an object, and `tactility.json.null`
 * becomes null.
 */
int json_encode(lua_State* state) {
    if (!lua_checkstack(state, MAX_DEPTH + 8)) {
        return push_failure(state, "not enough stack to encode JSON");
    }

    JsonSinkState sink;
    char chunk[256];
    const JsonSink json_sink = { write_json_chunk, &sink };
    JsonWriter writer;
    json_writer_init(&writer, json_sink, chunk, sizeof(chunk));

    const char* error = nullptr;
    const bool encoded = encode_value(state, 1, 0, &writer, &error) && json_writer_finish(&writer);
    if (!encoded) {
        if (sink.overflow) {
            return push_failure(state, "JSON output is too large");
        }
        const char* message = (error != nullptr && *error != '\0')
            ? error
            : json_writer_get_error_message(&writer);
        if (message == nullptr || *message == '\0') {
            message = "could not encode JSON";
        }
        return push_failure(state, message);
    }

    lua_pushlstring(state, sink.text.data(), sink.text.size());
    return 1;
}

const luaL_Reg json_functions[] = {
    { "decode", json_decode },
    { "encode", json_encode },
    { nullptr, nullptr }
};

} // namespace

void lua_bindings_open_json(lua_State* state) {
    luaL_newlib(state, json_functions);
    push_null(state);
    lua_setfield(state, -2, "null");
    lua_setfield(state, -2, "json");
}
