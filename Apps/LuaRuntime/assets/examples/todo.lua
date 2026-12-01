-- Todo: a persistent task list with checkboxes and an add field.
--
-- Tasks live in the app's own settings (appdata), so they survive restarts.
-- Tap a checkbox to mark a task done, Delete to remove it.

-- @version 0.1.0
-- @code 1

local NAMESPACE = "todo"

local tasks = {}
local count = tonumber(tactility.settings.get(NAMESPACE, "count", "0")) or 0
for index = 1, count do
    local text = tactility.settings.get(NAMESPACE, "item." .. index .. ".text", "")
    if text ~= "" then
        tasks[#tasks + 1] = {
            text = text,
            done = tactility.settings.get(NAMESPACE, "item." .. index .. ".done", "0") == "1",
        }
    end
end

local function save()
    tactility.settings.set(NAMESPACE, "count", tostring(#tasks))
    for index, task in ipairs(tasks) do
        tactility.settings.set(NAMESPACE, "item." .. index .. ".text", task.text)
        tactility.settings.set(NAMESPACE, "item." .. index .. ".done", task.done and "1" or "0")
    end
end

local root = lvgl.root()
root:set{ flex_flow = lvgl.FLEX_FLOW.COLUMN, pad_all = 4, pad_row = 4 }

local gap = lvgl.theme_lerp(2, 6)

local header = lvgl.Object(root, {
    w = lvgl.PCT(100), h = lvgl.SIZE_CONTENT,
    flex_flow = lvgl.FLEX_FLOW.ROW,
    flex_align = { main = lvgl.FLEX_ALIGN.START, cross = lvgl.FLEX_ALIGN.CENTER, track = lvgl.FLEX_ALIGN.CENTER },
    pad_all = 0, pad_column = gap,
    bg_opa = lvgl.OPA.TRANSP, border_width = 0,
})
lvgl.Label(header, { text = "Todo", text_font = "large", flex_grow = 1 })
local summary = lvgl.Label(header, { text = "", text_font = "small" })

local input_row = lvgl.Object(root, {
    w = lvgl.PCT(100), h = lvgl.theme_lerp(32, 40),
    flex_flow = lvgl.FLEX_FLOW.ROW,
    flex_align = { main = lvgl.FLEX_ALIGN.START, cross = lvgl.FLEX_ALIGN.CENTER, track = lvgl.FLEX_ALIGN.CENTER },
    pad_all = 0, pad_column = gap,
    bg_opa = lvgl.OPA.TRANSP, border_width = 0,
})
local input = lvgl.TextArea(input_row, {
    flex_grow = 1,
    h = lvgl.theme_lerp(40, 52),
    one_line = true,
    max_length = 80,
    placeholder = "What needs doing?",
})
local add_button = lvgl.Button(root, {
    w = lvgl.PCT(100), h = lvgl.theme_lerp(28, 34),
    radius = lvgl.theme_lerp(6, 10), border_width = 0,
})
lvgl.Label(add_button, { text = "Add task", align = lvgl.ALIGN.CENTER })

local list = lvgl.Object(root, {
    w = lvgl.PCT(100), flex_grow = 1,
    flex_flow = lvgl.FLEX_FLOW.COLUMN,
    flex_align = { main = lvgl.FLEX_ALIGN.START, cross = lvgl.FLEX_ALIGN.STRETCH, track = lvgl.FLEX_ALIGN.START },
    pad_all = 0, pad_row = gap,
    scroll_dir = lvgl.DIR.VER,
    bg_opa = lvgl.OPA.TRANSP, border_width = 0,
})

-- With a real keyboard attached there is no need to spend screen space on the
-- on-screen one; otherwise it is created the first time the field is tapped.
local hardware_keyboard = lvgl.hardware_keyboard_available()
local keyboard
local add

local function show_keyboard()
    if hardware_keyboard then
        return
    end
    if keyboard == nil then
        keyboard = lvgl.Keyboard(root, {
            w = lvgl.PCT(100),
            h = lvgl.theme_lerp(90, 130),
            textarea = input,
            popovers = true,
        })
        keyboard:on(lvgl.EVENT.READY, function()
            add()
        end)
    end
end

if hardware_keyboard then
    local key_group = lvgl.Group()
    key_group:add(input)
    key_group:attach_input()
else
    input:on(lvgl.EVENT.CLICKED, show_keyboard)
end

local function refresh_summary()
    local done = 0
    for _, task in ipairs(tasks) do
        if task.done then
            done = done + 1
        end
    end
    if #tasks == 0 then
        summary:set{ text = "Nothing to do" }
    else
        summary:set{ text = done .. "/" .. #tasks .. " done" }
    end
end

local function render()
    list:clean()
    for index, task in ipairs(tasks) do
        local row = lvgl.Card(list, {
            w = lvgl.PCT(100), h = lvgl.SIZE_CONTENT,
            flex_flow = lvgl.FLEX_FLOW.ROW,
            flex_align = { main = lvgl.FLEX_ALIGN.START, cross = lvgl.FLEX_ALIGN.CENTER, track = lvgl.FLEX_ALIGN.CENTER },
            pad_all = gap, pad_column = gap,
        })

        local checkbox = lvgl.Checkbox(row, {
            text = task.text,
            checked = task.done,
            flex_grow = 1,
        })
        checkbox:on(lvgl.EVENT.VALUE_CHANGED, function()
            task.done = checkbox:is_checked()
            save()
            refresh_summary()
        end)

        local delete_button = lvgl.Button(row, {
            w = lvgl.theme_lerp(60, 76), h = lvgl.theme_lerp(32, 40),
            radius = lvgl.theme_lerp(4, 8), border_width = 0,
        })
        lvgl.Label(delete_button, { text = "Delete", align = lvgl.ALIGN.CENTER })
        delete_button:on(lvgl.EVENT.CLICKED, function()
            table.remove(tasks, index)
            save()
            render()
        end)
    end
    refresh_summary()
end

add = function()
    local text = input:text():match("^%s*(.-)%s*$")
    if text == "" then
        return
    end
    table.insert(tasks, 1, { text = text, done = false })
    input:set{ text = "" }
    if keyboard then
        keyboard:delete()
        keyboard = nil
    end
    save()
    render()
end

add_button:on(lvgl.EVENT.CLICKED, add)

render()
