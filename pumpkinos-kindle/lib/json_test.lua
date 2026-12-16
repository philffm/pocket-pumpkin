-- lua json_test.lua   (from pumpkinos-kindle; needs no extra files)
package.path = "./lib/?.lua;" .. package.path
local json = require("json")
local fails = 0
local function eq(a, b, name) if a ~= b then fails = fails + 1; print("FAIL " .. name .. ": " .. tostring(a) .. " ~= " .. tostring(b)) end end
local t = assert(json.decode('{"a":[1,2.5,-3e2],"b":{"c":"x\\ny\\u00e4\\ud83d\\ude42"},"d":true,"e":null,"f":""}'))
eq(t.a[1], 1, "int"); eq(t.a[2], 2.5, "float"); eq(t.a[3], -300, "exp")
eq(t.b.c, "x\nyä🙂", "string escapes and surrogates"); eq(t.d, true, "true"); eq(t.e, json.null, "null"); eq(t.f, "", "empty string")
eq(json.encode({ 1, 2, { x = "a\"b" } }), '[1,2,{"x":"a\\"b"}]', "encode")
eq(json.encode({}), "[]", "empty table is an array"); eq(json.encode({ b = 1, a = 2 }), '{"a":2,"b":1}', "sorted keys")
eq(json.encode(json.decode('{"k":"\\u0001"}')), '{"k":"\\u0001"}', "control char round trip")
for _, bad in ipairs({ '{"a":}', '[1,2', '{"a" 1}', '"abc', '[1] x', '{"a":"\\u12"}' }) do
  local v, err = json.decode(bad); eq(v, nil, "bad: " .. bad); eq(type(err), "string", "message for " .. bad)
end
local f = io.open("ride/state.example.json"); if f then local s = f:read("*a"); f:close(); local j = assert(json.decode(s)); eq(j.turn, "TURN_RIGHT", "example file"); eq(j.sos.ready, true, "nested") end
print(fails == 0 and "json: all tests pass" or ("json: " .. fails .. " failed"))
os.exit(fails == 0 and 0 or 1)
