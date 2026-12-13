include("$ENV{TACTILITY_SDK_PATH}/TactilitySDK.cmake")

file(GLOB_RECURSE SOURCE_FILES Source/*.c Source/*.cpp)

tactility_component_register(
    SRCS ${SOURCE_FILES}
    INCLUDE_DIRS
        Include
        Private
        ../../lua_runtime/main/Include
        ../../lua_runtime/components/lua/Include
    PRIV_REQUIRES notification-module http-module lvgl-module lvgl-window-manager-module
)

# The runner is loaded into internal RAM on small devices (the whole ELF file is
# allocated before it runs), so optimize for size even in a debug build.
if (ESP_PLATFORM)
    target_compile_options(${COMPONENT_LIB} PRIVATE -Os)
endif ()
