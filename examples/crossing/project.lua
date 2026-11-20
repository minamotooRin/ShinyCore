local project={id="shiny.crossing",data_version=2,entry="main.lua",rooms={"main.lua","rooms/mill.lua","rooms/beacon.lua"},
    limits={entities=256,identities=128,particles=1024,projectiles=0,draws=1024},resources={
        keeper={type="image",path="assets/keeper.png"},keeper_air={type="image",path="assets/keeper-air.png"},
        chime={type="sound",path="assets/chime.wav"},
        jump={type="sound",path="assets/jump.wav"},land={type="sound",path="assets/land.wav"},
        switch={type="sound",path="assets/switch.wav"},error={type="sound",path="assets/error.wav"},
        rescue={type="sound",path="assets/rescue.wav"},
        scenery={type="image",path="assets/scenery-v1.png"},
        theme={type="music",path="assets/theme.ogg"}}}
if sc.material then project.resources.water={type="shader",path="assets/water.frag"} end
return project
