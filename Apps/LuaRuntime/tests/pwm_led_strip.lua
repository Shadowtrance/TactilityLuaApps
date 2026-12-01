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

    local inverted = assert(pwm:is_inverted(), "pwm is_inverted")
    assert(pwm:set_inverted(inverted), "pwm set_inverted")

    local enabled = assert(pwm:is_enabled(), "pwm is_enabled")
    assert(type(enabled) == "boolean", "pwm enabled type")
    pwm:release()
    parts[#parts + 1] = "pwm"
else
    parts[#parts + 1] = "pwm skipped"
end

local strip = tactility.led_strip.get()
if strip then
    local length = assert(strip:length(), "led strip length")
    assert(length > 0, "led strip length is zero")
    strip:release()
    parts[#parts + 1] = "led_strip(" .. length .. ")"
else
    parts[#parts + 1] = "led_strip skipped"
end

result = "PASS " .. table.concat(parts, ", ")
