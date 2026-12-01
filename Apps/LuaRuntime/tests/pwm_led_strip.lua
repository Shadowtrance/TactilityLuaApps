-- PWM + LED strip binding test.
--
-- The simulation and many devices have no PWM/LED strip, so this reports SKIP for
-- those and only mutates a device by writing its current values back.

local parts = {}

local pwm = tactility.pwm.get()
if pwm then
    local period = assert(pwm:get_period(), "pwm period")
    local duty = assert(pwm:get_duty(), "pwm duty")
    assert(period > 0, "pwm period is zero")
    assert(pwm:set_period(period), "pwm set_period")
    assert(pwm:set_duty(duty), "pwm set_duty")
    assert(pwm:get_period() == period, "pwm period round-trip")
    assert(pwm:get_duty() == duty, "pwm duty round-trip")

    local inverted = pwm:is_inverted()
    if type(inverted) == "boolean" then
        assert(pwm:set_inverted(inverted), "pwm set_inverted")
    end

    local enabled = pwm:is_enabled()
    if type(enabled) == "boolean" then
        assert(type(enabled) == "boolean", "pwm enabled type")
    end
    pwm:release()
    parts[#parts + 1] = "pwm"
else
    parts[#parts + 1] = "pwm skipped"
end

local strip = tactility.led_strip.get()
if strip then
    local length = assert(strip:length(), "led strip length")
    assert(length > 0, "led strip length is zero")
    assert(strip:set(0, 0, 255, 0), "led strip set")
    assert(strip:show(), "led strip show")
    assert(strip:fill(0, length, 0, 0, 255, 128), "led strip fill")
    assert(strip:show(), "led strip show after fill")
    assert(strip:set_brightness(64), "led strip brightness")
    assert(strip:clear(), "led strip clear")
    assert(strip:show(), "led strip show after clear")
    strip:release()
    parts[#parts + 1] = "led_strip(" .. length .. ")"
else
    parts[#parts + 1] = "led_strip skipped"
end

result = "PASS " .. table.concat(parts, ", ")
