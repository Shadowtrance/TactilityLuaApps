-- Bundle + preferences binding test.
--
-- Run as a loose script (or packaged) and check `result` on screen.

local directory = ... or "."
local path = directory .. "/preferences-test.properties"
os.remove(path)

local bundle = tactility.bundle.new{
    name = "lua",
    count = 42,
    big = 5000000000,
    flag = true,
}
assert(bundle:get("name") == "lua", "bundle string")
assert(bundle:get("count") == 42, "bundle int32")
assert(bundle:get("big") == 5000000000, "bundle int64")
assert(bundle:get("flag") == true, "bundle bool")
assert(bundle:has("name"), "bundle has")
assert(not bundle:has("missing"), "bundle missing")
assert(bundle:get("missing", "fallback") == "fallback", "bundle default")
assert(bundle:type("count") == "int32", "bundle type int32")
assert(bundle:type("big") == "int64", "bundle type int64")
assert(bundle:type("flag") == "bool", "bundle type bool")
assert(bundle:type("name") == "string", "bundle type string")

local clone = bundle:clone()
clone:set("name", "clone")
assert(bundle:get("name") == "lua", "clone is independent")
assert(clone:get("name") == "clone", "clone value")

local preferences, reason = tactility.preferences.open(path)
assert(preferences, reason)
preferences:set("name", "lua")
preferences:set("count", 7)
preferences:set("big", 9000000000)
preferences:set("flag", false)
assert(preferences:has("name"), "preferences has")
preferences:close()

local reloaded = assert(tactility.preferences.open(path))
assert(reloaded:get("name") == "lua", "preferences string")
assert(reloaded:get("count") == 7, "preferences int32")
assert(reloaded:get("big") == 9000000000, "preferences int64")
assert(reloaded:get("flag") == false, "preferences bool")
assert(reloaded:get("missing", 5) == 5, "preferences default")
reloaded:close()

os.remove(path)
result = "PASS bundle + preferences"
