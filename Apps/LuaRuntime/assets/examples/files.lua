-- Files: a browser built on the firmware's lvgl_files widget.
--
-- Tap a directory to enter it, tap a file to show its name, long-press to go up.
-- The runner passes the script's directory as ..., so the example starts there.

local directory = ... or "/"

local root = lvgl.root()
root:set{ flex_flow = lvgl.FLEX_FLOW.COLUMN, pad_all = 0, pad_row = 0 }

local status = lvgl.Statusline(root, { text = "Files" })

local files
files = lvgl.Files(root, {
    path = directory,
    swipe_navigation = true,
    on_loaded = function(path, ok)
        if ok then
            status:set_text(path)
            status:set_level(lvgl.STATUSLINE_LEVEL.OK)
        else
            status:set_text("Could not read " .. path)
            status:set_level(lvgl.STATUSLINE_LEVEL.ERROR)
        end
    end,
    on_clicked = function(name)
        local base = files:path()
        local path = base == "/" and ("/" .. name) or (base .. "/" .. name)
        if tactility.fs.is_directory(path) then
            files:set_path(path)
        else
            status:set_text(name .. "  (" .. tactility.fs.size(path) .. " bytes)")
        end
    end,
    on_long_pressed = function()
        local parent = files:path():match("^(.*)/[^/]+$")
        if parent and parent ~= "" then
            files:set_path(parent)
        end
    end,
})
