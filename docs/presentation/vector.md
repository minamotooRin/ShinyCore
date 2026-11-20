# 矢量路径、动态条带与局部折射

`sc.vector` 可用于轻量、完整和无窗口构建。路径属于创建它的房间。轮廓以局部坐标描述，绘制时使用世界坐标。房间结束会释放路径，也可以在更新中调用 `sc.vector.release(id)`。

## 可复用轮廓

```lua
local arch
local function init()
    arch = sc.vector.create({
        {"M", 0, 0}, {"L", 40, 0}, {"L", 40, 28}, {"L", 0, 28}, {"Z"},
        {"M", 5, 26}, {"L", 5, 18}, {"C", 5, 2, 35, 2, 35, 18},
        {"L", 35, 26}, {"Z"},
    }, {rule="evenodd"})
end

local function draw()
    sc.vector.draw(arch, {x=100, y=60, layer=-2, color="#50647AFF"})
end
```

每个轮廓从 M 开始。L 指定终点，Q 指定一个控制点和终点，C 指定两个控制点和终点，Z 闭合轮廓。填充自动闭合，默认使用非零环绕规则，`evenodd` 按奇偶规则处理嵌套与自交。正数 `width` 将路径绘制为描边，`cap` 可选 `butt`、`round`，`join` 可选 `bevel`、`round`。曲线按输出精度展开。同一路径在已经覆盖的缩放范围内复用三角网格。

`paint` 接受位置 x/y、弧度 angle、正数等比 scale、RGBA 颜色、layer 和高级材质句柄 material。相同层内，地图先绘制，显式分层绘制命令按提交顺序绘制，随后绘制该层实体。省略 layer 会进入世界覆盖层。

## 动态水面和拖尾

```lua
local edges = {
    {0, 0, 0, 12, "#8BD8E8FF", "#284E6490"},
    {8, 1, 8, 12, "#8BD8E8FF", "#284E6490"},
    {16, 0, 16, 12, "#8BD8E8FF", "#284E6490"},
}
-- update(dt) 中可复用点表，更新每对边缘的坐标。
-- draw() 中一次提交整条水面。
sc.vector.strip(edges, {x=40, y=80, layer=-1})
```

一行是两端的 x/y 以及可选的两种颜色。只给第一种颜色时，两端使用相同颜色。第二行起，每一对与前一对构成四边形。顶点颜色在三角形内插值，再与 paint 颜色相乘。片元材质通过 fragTexCoord 取得局部坐标。

## 分辨率与采样顺序

项目返回表可声明 `render={resolution="native"}`。默认的 `"pixel"` 使用场景逻辑分辨率，native 使用窗口游戏视口的实际像素尺寸。相机、图层和碰撞仍以同一套逻辑坐标工作。高清模式沿几何轮廓生成一个输出像素的抗锯齿过渡，初始相机使用亚像素位置。两个模式都在世界合成之后绘制窗口 UI。

高级构建允许矢量材质声明 `scene_read=true`。着色器使用 `uniform sampler2D sc_scene` 和 `uniform vec2 sc_resolution`，以 `gl_FragCoord.xy / sc_resolution` 读取背景。每帧首个可见折射图形采样当前世界颜色，后续折射图形共享该快照。前景由图层顺序决定，光照和全屏后处理在世界颜色之后应用。此模式可再使用三个自定义纹理采样器。

Crossing 水渠包含一个带孔桥拱、一条描边和随渡船运动的水面。轻量构建以顶点颜色绘制水体，完整构建增加局部折射。`--profile` 的 vector_batches 记录提交的矢量批次，path_rebuilds 记录绘制期间的路径网格重建，scene_copies 记录背景复制次数。[水渠代码](../../examples/crossing/aqueduct.lua) · [水面着色器](../../examples/crossing/assets/water.frag)
## 原生 HDR 的矢量批处理

矢量绘制参数 `variant=0..7` 会通过只读片元变量 `scSurfaceVariant` 传递给材质。着色器可以在一次材质绑定中区分树皮、叶片、接触阴影和雾等画法。该值在同一次轮廓或条带提交中保持一致，后置前景也能读取。

在桌面 HDR 模式中，较大的已三角化路径驻留 GPU。重复绘制只更新坐标、旋转、缩放、色调、描边羽化宽度等实例参数。小路径和逐帧变化的条带使用连续顶点缓冲。渲染器保留图层、透明顺序和画面边缘的像素覆盖率。性能记录里的 `cached_vector_vertices` 和 `streamed_vector_vertices` 分别给出两个通道提交的顶点数。开发版可通过环境变量 `SHINY_VECTOR_BACKEND=stream` 或 `rlgl` 做同帧图像与耗时对照。
