-- HTTPS POST with a body through a real echo service.
-- The harness reports at 1.8 s, which is usually before TLS finishes, so the
-- callback logs its own SWEEPRESULT; the runner keeps the last one.

local handle = tactility.http.request({
    url = "https://postman-echo.com/post",
    method = "POST",
    body = "ping",
    timeout_ms = 20000,
    max_bytes = 32768,
    headers = { ["Content-Type"] = "text/plain" },
}, function(response, reason)
    if response == nil then
        result = "http_post FAIL: " .. tostring(reason)
    elseif response.status ~= 200 then
        result = "http_post FAIL: status " .. tostring(response.status)
    else
        local data, error = tactility.json.decode(response.body)
        if data == nil then
            result = "http_post FAIL: " .. tostring(error)
        elseif data.data ~= "ping" then
            result = "http_post FAIL: unexpected payload"
        else
            result = string.format("http_post PASS: %d, %d bytes", response.status, response.length)
        end
    end

    tactility.log.info("SWEEPRESULT", result)
end)

assert(handle ~= nil, "http.request did not return a handle")
result = "http_post started"
