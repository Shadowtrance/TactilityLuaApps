// SPDX-License-Identifier: Apache-2.0
//
// The whole packaged Lua app is this bootstrap. It asks app-module to load the Lua
// runtime package's on-demand module (the module needs LVGL, so it can't load during
// the boot scan), then resolves lua_app_main() from it and hands over the script path:
// argv[0] when the Files app or the companion starts a loose script, or this package's
// own lua/main.lua otherwise. No Lua or LVGL code lives here.
//
// Kept in C on purpose: the ESP app build renames main to app_main for C sources.

#include <stdbool.h>
#include <stdio.h>

#include <app/manager.h>
#include <app/manifest.h>
#include <app/paths.h>
#include <app/scheduler.h>

#include <tactility/error.h>
#include <tactility/log.h>
#include <tactility/module.h>
#include <tactility/paths.h>

#define LUA_RUNTIME_PACKAGE_ID "tactility.luaruntime"

typedef error_t (*LuaAppMainFn)(const char* script_path);

// Exported by app-module; declared locally until the SDK is rebuilt from that firmware.
extern error_t app_manager_get_app_id(AppInstanceId app_instance_id, char* buffer, size_t buffer_size);
extern error_t app_module_load_package(const char* package_id);

static bool packaged_script(char* out, size_t size) {
    AppId app_id;
    if (app_manager_get_app_id(app_scheduler_current_app_id(), app_id, sizeof(app_id)) != ERROR_NONE) {
        return false;
    }

    char install_dir[FILE_MAX_PATH_STRING_LENGTH];
    if (app_paths_get_install_directory(app_id, install_dir, sizeof(install_dir)) != ERROR_NONE) {
        return false;
    }

    const int written = snprintf(out, size, "%s/lua/main.lua", install_dir);
    return written > 0 && (size_t)written < size;
}

int main(int argc, char* argv[]) {
    const error_t load_error = app_module_load_package(LUA_RUNTIME_PACKAGE_ID);
    if (load_error != ERROR_NONE) {
        LOG_E(
            "LuaBootstrap",
            "Lua Runtime package '%s' failed to load: %s",
            LUA_RUNTIME_PACKAGE_ID,
            error_to_string(load_error)
        );
        return 1;
    }

    uintptr_t address = 0;
    if (!module_resolve_symbol_global("lua_app_main", &address) || address == 0) {
        LOG_E("LuaBootstrap", "lua_app_main not found - install the Lua Runtime package");
        return 1;
    }

    char script[FILE_MAX_PATH_STRING_LENGTH] = { 0 };
    const char* path = NULL;
    if (argc > 0 && argv[0] != NULL && argv[0][0] != '\0') {
        path = argv[0];
    } else if (packaged_script(script, sizeof(script))) {
        path = script;
    }

    LOG_I("LuaBootstrap", "calling lua_app_main(%s)", path != NULL ? path : "(no script)");
    const LuaAppMainFn lua_app_main = (LuaAppMainFn)address;
    return lua_app_main(path) == ERROR_NONE ? 0 : 1;
}
