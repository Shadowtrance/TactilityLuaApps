-- Fireworks: a no-asset animation demo for the Lua runner.
--
-- Rockets climb from the bottom, burst into fading particles with gravity, and a
-- starfield sits behind them. Everything is plain LVGL objects moved by one timer.

-- @version 0.1.0
-- @code 1

local screen = lvgl.root()
screen:set{ bg_color = 0x05060f, pad_all = 0, scrollbar_mode = lvgl.SCROLLBAR.OFF }
screen:update_layout()
local width, height = screen:size()
if not width or width <= 0 or not height or height <= 0 then
    width = tactility.display.size() or 320
    height = math.floor(width * 3 / 4) - 40
end
width = math.floor(width)
height = math.floor(height)

local palette = {
    0xff5c8a, 0xffd166, 0x7bdff2, 0xb388ff, 0x89f7a8, 0xff9f1c, 0xffffff,
}

local sky = lvgl.Object(screen, {
    x = 0, y = 0, w = width, h = height,
    bg_opa = 0, border_width = 0, pad_all = 0,
})
sky:add_flag(lvgl.FLAG.IGNORE_LAYOUT)

local function random_between(minimum, maximum)
    return minimum + math.random() * (maximum - minimum)
end

-- A sparse, still starfield.
for _ = 1, 46 do
    local size = math.random(1, 2)
    lvgl.Object(sky, {
        x = math.random(0, width - size),
        y = math.random(0, height - size),
        w = size, h = size,
        radius = size,
        bg_color = 0xc9d6ff,
        bg_opa = math.random(20, 90),
        border_width = 0,
    })
end

local particles = {}
local rockets = {}
local next_launch = 0

local function add_particle(x, y, vx, vy, color, size, life, gravity)
    local object = lvgl.Object(sky, {
        x = math.floor(x), y = math.floor(y),
        w = size, h = size, radius = size,
        bg_color = color,
        bg_opa = 255,
        border_width = 0,
    })
    particles[#particles + 1] = {
        object = object,
        x = x, y = y, vx = vx, vy = vy,
        life = life, max_life = life,
        gravity = gravity or 0,
    }
end

local function burst(x, y)
    local color = palette[math.random(#palette)]
    local count = math.random(22, 30)
    for index = 1, count do
        local angle = (index / count) * math.pi * 2 + random_between(-0.12, 0.12)
        local speed = random_between(0.7, 2.4)
        add_particle(
            x, y,
            math.cos(angle) * speed,
            math.sin(angle) * speed,
            color,
            math.random(2, 4),
            math.random(26, 40),
            0.055
        )
    end
    -- A brief white core, so the burst reads on e-paper-ish palettes too.
    add_particle(x, y, 0, 0, 0xffffff, 6, 8, 0)
end

local function launch()
    local start_x = random_between(width * 0.18, width * 0.82)
    local target_y = random_between(height * 0.15, height * 0.45)
    local color = palette[math.random(#palette)]
    local object = lvgl.Object(sky, {
        x = math.floor(start_x), y = height - 2,
        w = 3, h = 3, radius = 3,
        bg_color = color,
        bg_opa = 255,
        border_width = 0,
    })
    rockets[#rockets + 1] = {
        object = object,
        x = start_x, y = height - 2,
        vy = -random_between(3.2, 4.8),
        target_y = target_y,
        color = color,
    }
end

local function step()
    next_launch = next_launch - 1
    if next_launch <= 0 then
        launch()
        next_launch = math.random(18, 34)
    end

    for index = #rockets, 1, -1 do
        local rocket = rockets[index]
        rocket.y = rocket.y + rocket.vy
        rocket.vy = rocket.vy * 0.985
        rocket.object:set{ x = math.floor(rocket.x), y = math.floor(rocket.y) }

        -- A short, dim trail.
        if math.random() < 0.7 then
            add_particle(rocket.x, rocket.y, random_between(-0.2, 0.2), 0.25,
                0xffb347, 2, 12, 0.01)
        end

        if rocket.y <= rocket.target_y or rocket.vy > -0.4 then
            burst(rocket.x, rocket.y)
            rocket.object:delete()
            table.remove(rockets, index)
        end
    end

    for index = #particles, 1, -1 do
        local particle = particles[index]
        particle.life = particle.life - 1
        if particle.life <= 0 then
            particle.object:delete()
            table.remove(particles, index)
        else
            particle.vy = particle.vy + particle.gravity
            particle.x = particle.x + particle.vx
            particle.y = particle.y + particle.vy
            particle.vx = particle.vx * 0.985
            particle.object:set{
                x = math.floor(particle.x),
                y = math.floor(particle.y),
                bg_opa = math.floor(255 * particle.life / particle.max_life),
            }
        end
    end
end

function on_show()
    burst(width / 2, height * 0.3)
    __fireworks_timer = lvgl.Timer{
        period = 30,
        callback = step,
    }
end

function on_destroy()
    if __fireworks_timer then
        __fireworks_timer:delete()
        __fireworks_timer = nil
    end
    for _, rocket in ipairs(rockets) do
        rocket.object:delete()
    end
    for _, particle in ipairs(particles) do
        particle.object:delete()
    end
end
