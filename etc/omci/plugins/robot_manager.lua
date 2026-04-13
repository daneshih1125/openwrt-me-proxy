-- robot_manager.lua
local omci = require("me_proxy")

-- 1. Define Robot Fleet Manager ME (Class ID 33100)
-- This ME manages multiple vacuum robots as separate instances.
local robot_me = omci.omcime(33100, {
    [1] = { name = "battery_level",   size = 1 }, -- 0-100% (Read-only)
    [2] = { name = "work_status",     size = 1 }, -- 0:Standby, 1:Cleaning, 2:Returning
    [3] = { name = "force_recharge",  size = 1 }, -- Write 1 to trigger auto-return
    [4] = { name = "area_cleaned",    size = 4 }, -- Total area cleaned in square meters
}, {
    instances = { 0x101, 0x102, 0x103, 0x104 }, -- Supported Instance IDs (e.g., floor 1-4)
})

-- 2. State Storage (Persistent in Lua VM memory as long as me_proxy is running)
robot_me.db = {
    [0x101] = { battery_level = 90, work_status = 0, force_recharge = 0, area_cleaned = 0},
    [0x102] = { battery_level = 90, work_status = 0, force_recharge = 0, area_cleaned = 0}
}

-- 3. Define GET Callback for Battery Level
robot_me:on_get("battery_level", function(inst_id)
    local data = robot_me.db[inst_id]
    
    -- Initialize battery if it's the first time this instance is accessed
    if not data.battery_level then 
        data.battery_level = 100 
    end
    
    -- Simulate battery drain if the robot is currently cleaning
    if data.work_status == 1 and data.battery_level > 0 then
        data.battery_level = data.battery_level - 1
    end
    
    print(string.format("[Robot %d] Battery Level queried: %d%%", inst_id, data.battery_level))
    return data.battery_level
end)

robot_me:on_get("work_status", function(inst_id)
    local data = robot_me.db[inst_id]
    
    print(string.format("[Robot %d] Work status: %d", inst_id, data.work_status))
    return data.work_status
end)

robot_me:on_get("force_recharge", function(inst_id)
    local data = robot_me.db[inst_id]
    
    print(string.format("[Robot %d] Force recharge: %d", inst_id, data.force_recharge))
    return data.force_recharge
end)

robot_me:on_get("area_cleaned", function(inst_id)
    local data = robot_me.db[inst_id]
    print(string.format("[Robot %d] area: %d", inst_id, 1000))
    return 1000
end)


-- 4. Define SET Callback for Work Status
robot_me:on_set("work_status", function(inst_id, val)
    local data = robot_me.db[inst_id]
    
    -- Update the internal state memory
    data.work_status = val
    print(string.format("[Robot %d] Work Status updated to: %d", inst_id, val))
    
    return omci.SUCCESS
end)

-- 5. Define SET Callback for Forced Recharge
robot_me:on_set("force_recharge", function(inst_id, val)
    local data = robot_me.db[inst_id]
    
    if val == 1 then
        print(string.format("[Robot %d] Command Received: Return to Charging Station immediately!", inst_id))
        data.work_status = 2 -- Force update status to 'Returning'
        
        -- In a real scenario, you would trigger an external script or IPC here
        -- os.execute("robot_control --id " .. inst_id .. " --cmd home")
    end
    
    return omci.SUCCESS
end)
