local jit = require("jit")
assert(jit.status(), "JIT disabled")
jit.opt.start("hotloop=2")
local traces = 0
local function count_trace(event)
    if event == "stop" then traces = traces + 1 end
end
jit.attach(count_trace, "trace")
local sum = 0
for i = 1, 10000 do sum = sum + i end
jit.attach(count_trace)
assert(sum == 50005000 and traces > 0, "loop must produce a compiled trace")
print("LuaJIT: compiled trace, sum = " .. sum)
