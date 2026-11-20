local Aqueduct = {}
local arch, rim, water, surface
local water_paint = {layer=-2}
local arch_paint = {x=600,y=171,layer=-3,color="#344760"}
local rim_paint = {x=600,y=171,layer=-3,color="#627887C0"}

function Aqueduct.init()
    arch = sc.vector.create({
        {"M",0,1},{"L",18,1},{"L",21,3},{"L",36,3},{"L",38,1},{"L",65,1},
        {"L",68,3},{"L",78,3},{"L",80,1},{"L",96,1},{"L",96,42},{"L",0,42},{"Z"},
        {"M",5,39},{"L",5,27},{"C",5,3,41,3,41,27},{"L",41,39},{"Z"},
        {"M",54,39},{"L",54,27},{"C",54,3,90,3,90,27},{"L",90,39},{"Z"},
    }, {rule="evenodd"})
    rim = sc.vector.create({
        {"M",1,2},{"L",17,2},{"M",39,2},{"L",63,2},{"M",81,2},{"L",94,2},
        {"M",4,27},{"C",4,2,42,2,42,27},{"M",53,27},{"C",53,2,91,2,91,27},
        {"M",20,5},{"L",21,8},{"M",69,5},{"L",70,8},
    }, {width=.8,cap="round",join="round"})
    surface = {}
    for i=0,24 do
        local x=600+i*4
        surface[i+1]={x,184,x,215,"#80C4CCDD","#2C607EFF"}
    end
    if sc.material then
        water=sc.material.create{shader="water",scene_read=true,uniforms={phase={type="float",value=0}}}
        water_paint.material=water
    end
end

function Aqueduct.update(time, ferry_x)
    for _,pair in ipairs(surface) do
        local x=pair[1]
        local distance=math.abs(x-ferry_x)
        local wake=math.exp(-distance/22)*math.sin(distance*.52-time*11)
        pair[2]=184+math.sin(x*.14-time*3)*.65+wake*2
    end
    if water then sc.material.set(water,{phase=time*3}) end
end

function Aqueduct.draw()
    sc.vector.draw(arch,arch_paint)
    sc.vector.draw(rim,rim_paint)
    sc.vector.strip(surface,water_paint)
end
return Aqueduct
