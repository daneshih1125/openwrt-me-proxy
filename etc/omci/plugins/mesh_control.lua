-- mesh_control.lua
local omci = require("me_proxy")

-- 1. Define the ME and Schema
local mesh_me = omci.omcime(33000, {
    [1] = { name = "mesh_enable",  size = 1 },
    [2] = { name = "mesh_role",    size = 1 },
    [3] = { name = "backhaul_type", size = 1 },
}, {
    instances = { 0 },
})

-- 2. Encapsulate the database inside the ME object
-- This 'db' table lives as long as the mesh_me object exists in the Lua VM
mesh_me.db = {
    [0] = {
        mesh_enable   = 1,
        mesh_role     = 0,
        backhaul_type = 0
    }
}

-- 3. Iterate through schema to bind Mock Get/Set logic
for idx, info in pairs(mesh_me.schema) do
    local name = info.name
    
    -- Mock Get: Retrieve from internal mesh_me.db
    mesh_me:on_get(name, function(inst_id)
        -- Ensure the instance exists in our local DB
        if not mesh_me.db[inst_id] then
            mesh_me.db[inst_id] = {} -- Simple lazy init if needed
        end

        local val = mesh_me.db[inst_id][name]
        print(string.format("[Mesh GET] ME %d Inst %d: %s -> %s", 
              mesh_me.class_id, inst_id, name, tostring(val)))
        return val
    end)

    -- Mock Set: Update internal mesh_me.db
    mesh_me:on_set(name, function(inst_id, val)
        -- Ensure the instance exists in our local DB
        if not mesh_me.db[inst_id] then
            mesh_me.db[inst_id] = {}
        end

        print(string.format("[Mesh SET] ME %d Inst %d: %s <- %s", 
              mesh_me.class_id, inst_id, name, tostring(val)))
        
        mesh_me.db[inst_id][name] = val
        return omci.SUCCESS
    end)
end
