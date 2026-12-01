-- Calculator: a small four-function calculator with a 4x5 button grid.

-- @version 0.1.0
-- @code 1

local root = lvgl.root()
root:set{ flex_flow = lvgl.FLEX_FLOW.COLUMN, pad_all = 8, pad_row = 8 }

local display = lvgl.Object(root, {
    w = lvgl.PCT(100),
    h = 44,
    bg_color = 0x1d2030,
    radius = 10,
    border_width = 0,
    pad_all = 10,
})
local display_label = lvgl.Label(display, {
    text = "0",
    w = lvgl.PCT(100),
    text_align = lvgl.TEXT_ALIGN.RIGHT,
    text_font = "small",
})

local grid = lvgl.Object(root, {
    w = lvgl.PCT(100),
    flex_grow = 1,
    layout = lvgl.LAYOUT.GRID,
    pad_all = 0,
    pad_row = 2,
    pad_column = 2,
})
local columns = {}
local rows = {}
for _ = 1, 4 do
    columns[#columns + 1] = lvgl.GRID_FR(1)
end
for _ = 1, 5 do
    rows[#rows + 1] = lvgl.GRID_FR(1)
end
grid:grid(columns, rows)

local current = "0"
local stored = 0
local pending = nil
local fresh = true

local function format(value)
    if value ~= value or value == math.huge or value == -math.huge then
        return "Error"
    end
    if math.type(value) == "integer" then
        return tostring(value)
    end
    return string.format("%.10g", value)
end

local function show(text)
    display_label:set{ text = text }
end

local function value()
    return tonumber(current) or 0
end

local function apply(left, right, operation)
    if operation == "+" then
        return left + right
    elseif operation == "-" then
        return left - right
    elseif operation == "*" then
        return left * right
    elseif operation == "/" then
        return right == 0 and math.huge or left / right
    end
    return right
end

local function press(key)
    if key >= "0" and key <= "9" then
        if fresh then
            current = key
            fresh = false
        elseif current == "0" then
            current = key
        else
            current = current .. key
        end
        show(format(tonumber(current) or 0))
        return
    end

    if key == "." then
        if fresh then
            current = "0."
            fresh = false
        elseif not current:find(".", 1, true) then
            current = current .. "."
        end
        show(current)
        return
    end

    if key == "C" then
        current = "0"
        stored = 0
        pending = nil
        fresh = true
        show("0")
        return
    end

    if key == "DEL" then
        current = #current > 1 and current:sub(1, -2) or "0"
        show(current)
        return
    end

    if key == "+/-" then
        if current:sub(1, 1) == "-" then
            current = current:sub(2)
        elseif current ~= "0" then
            current = "-" .. current
        end
        show(current)
        return
    end

    if key == "%" then
        current = format(value() / 100)
        show(current)
        return
    end

    if key == "=" then
        if pending then
            stored = apply(stored, value(), pending)
            current = format(stored)
            show(current)
            pending = nil
            fresh = true
        end
        return
    end

    -- +, -, *, /
    if pending then
        stored = apply(stored, value(), pending)
    else
        stored = value()
    end
    pending = key
    current = format(stored)
    show(current)
    fresh = true
end

local keys = {
    { "C", "+/-", "%", "/" },
    { "7", "8", "9", "*" },
    { "4", "5", "6", "-" },
    { "1", "2", "3", "+" },
    { "0", ".", "DEL", "=" },
}

for row_index, row_keys in ipairs(keys) do
    for column_index, key in ipairs(row_keys) do
        local pressed_key = key
        local button = lvgl.Button(grid, {
            radius = 8,
            border_width = 0,
        })
        button:grid_cell(
            lvgl.GRID_ALIGN.STRETCH, column_index - 1, 1,
            lvgl.GRID_ALIGN.STRETCH, row_index - 1, 1
        )
        lvgl.Label(button, {
            text = key,
            align = lvgl.ALIGN.CENTER,
            text_font = "small",
        })
        button:on(lvgl.EVENT.CLICKED, function()
            press(pressed_key)
        end)
    end
end
