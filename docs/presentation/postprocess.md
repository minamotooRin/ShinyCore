# 四 pass 后处理链

## 桌面 GL 的线性 HDR

在项目中设置 `render={resolution="native",hdr=true}` 可启用 RGBA16F 世界、光照与合成目标。表面片元向 `out vec4 finalColor` 写入创作时选择的 sRGB 颜色。引擎解码一次，在线性空间混合，最后为 SDR 屏幕进行色调映射和 sRGB 编码。矢量片元可声明 `in vec2 fragWorldPos` 读取世界坐标，`fragTexCoord` 为提交的局部几何坐标。读取场景的表面材质可以用 `scSceneColor(sample.rgb)` 将线性底色快照转换回创作色域。后处理材质直接读写线性颜色。

矢量 paint 的 `emission=0..16` 表示在表面基色上附加的发光倍数。引擎在同一个绘制命令中将反射色和自发光写入两个颜色附件，透明覆盖与前后次序一致。合成采用 `albedo * illuminance + emission`。可为远景指定 `unlit=true`，让天空或山影保持画师指定的颜色。材质还可定义 `vec3 scSurfaceNormal(vec2 local,vec2 world)`，返回局部单位法线，X 正向朝右，Y 正向朝下，Z 正向朝观察者。引擎随轮廓旋转该法线，根据房间的定向光和最多八个可见点光源的位置、高度和半径调整明暗。`sc.lighting.configure{sun_x=-.55,sun_y=-.70,sun_z=.8,sun_strength=.45}` 可设置定向光。

HDR 链中的中间 pass 使用半宽半高，奇数尺寸向上取整，最后一道为全尺寸。`texture0` 为上道输出，`sc_scene` 为全尺寸线性场景。采样上道像素时使用 `textureSize(texture0,0)`，全场景尺寸可从 `sc_resolution` 获取。在 1920×1080 下，三至四道 HDR 后处理合计使用两个半尺寸和一个全尺寸 RGBA16F 目标，颜色存储量为 23.73 MiB。世界附件另计。浮点 MRT 分配失败或实际分辨率下的 HDR 后处理超过预算时，引擎选择原有 RGBA8 路径并继续检查预算。原生提交后可查 `sc.material.pipeline().hdr_targets` 确认实际格式。

若每道 HDR 滤镜都需保留原生像素细节，可设 `render.postprocess_scale=1`。此时两道及以上总共交替复用两张完整分辨率的 RGBA16F 颜色纹理，单道只用一张。1920×1080 的两张纹理合计 33,177,600 字节。默认值 0.5 保留中间半尺寸策略。配置、预算预检、运行时分配和窗口大小变化均使用相同的目标尺寸规则。

使用 `stage="after_post"` 可在色调映射之后、系统界面之前，沿世界相机绘制前景。前景保持原有图层顺序和同层提交顺序，材质采用呈现色域。`feather=1..6` 控制原生分辨率下矢量外侧渐隐宽度，单位为输出像素。

折射或水面倒影可在项目中设置 `render.scene_read_scale=0.5`。该设置在 HDR 下将第一次可见折射材质之前的场景制成半宽半高、双线性过滤的快照，奇数尺寸向上取整。底色与未受光／自发光附件一同参与过滤。所有读取材质仍共享同一次快照；`sc_resolution` 始终是完整场景的物理像素尺寸，`gl_FragCoord.xy / sc_resolution` 保持原有采样坐标，`textureSize(sc_scene,0)` 可查询快照尺寸。默认值为 1。RGBA8 回退模式保留完整尺寸。

`SHINY_ADVANCED_RENDER=ON` 提供 `postprocessing` 能力；默认关闭。
使用带 `postprocess=true` 的材质组成一条最多四 pass 的顺序链：

```lua
local grade=sc.material.create{shader="grade",postprocess=true,
    uniforms={gain={type="vec3",value={1.08,.96,.88}},gamma={type="float",value=.9}}}
sc.material.postprocess({grade}) -- load/init/update
local pipeline=sc.material.pipeline() -- 可在 draw/ui_update 查询
sc.material.postprocess({}) -- 禁用；下一次原生提交释放目标
sc.material.destroy(grade)
```

传入数组可重复引用同一材质。非密集数组、失效句柄、图像材质或超过四项均报错，
失败不改变原链、预算和版本。材质仍被链引用时不能销毁。图像绘制拒绝后处理材质；
其参数仍用普通 material.set 更新。切房间重建链，不保存 GPU 资源或运行期句柄。

第二参数为颜色目标预算字节数，省略保留当前预算，初始 64 MiB，上限 1 GiB。
零预算只允许空链。目标使用场景 width/height 的逻辑分辨率，不使用窗口输出尺寸；
每目标为一张 RGBA8 纹理，无深度或 mipmap。一个 pass 需要一个目标，二到四个 pass
交替使用两个目标；所需颜色字节数为 width×height×4×目标数。设置时即检查预算。
候选房间可以与活动房间暂时各持有一套目标，提交后旧资源释放。

pipeline() 返回 passes、revision、limit=4、budget_bytes、required_color_bytes、
allocated_color_bytes、target_count、status、error。颜色字节数是已分配纹理的逻辑
存储量，不是驱动 VRAM 实测值，也不包含引擎基础场景/光照/最终目标。无窗口仅
校验所需预算，实际分配为零，非空链状态 pending；原生成功绘制后为 ready。

每 pass 的 texture0 是上一 pass 的输出。后处理专用内置 uniform（均可省略）：

| 名称 | 类型 | 含义 |
| --- | --- | --- |
| sc_scene | sampler2D | 此链之前、尚未包含屏幕 UI 的原始世界画面 |
| sc_resolution | vec2 | 原始画面的逻辑宽高，单位像素 |

内置名不得放入 uniforms 表；原生链接时检查类型。每个后处理材质最多绑定三个
额外 image 采样器，另一个槽留给 sc_scene；图像材质仍可绑定四个。读写目标始终
分离，提交使用覆盖复制，避免再次叠乘已合成像素的 alpha。目标采样为 point/clamp；
滤镜自行实现卷积。链作用于地图、世界图像、实体、光照、弹体和粒子之后；屏幕 UI、
消息、调试边框与检查面板在其后绘制。

候选房间编译和目标准备失败保留活动房间。运行期 GPU 程序或目标不可用时跳过整条
链并报告 failed，显示完整原画面，不应用半条链；逻辑配置仍保留。已有材质重载
失败继续使用上一份有效程序。目标分配失败每个链版本只尝试一次，重新设置链可
重试；shader 修复后 reload 不需要重建已有目标。缩短或清空链释放多余目标。

可复制的 [Bloom、调色、扭曲示例](../../examples/postprocess/README.md) 提供可读 GLSL
及全部模式的十帧回放。当前目标为 RGBA8 LDR，不提供 HDR 或通用渲染图。

## 验证

2026-09-26：Release 图形构建完成，无窗口测试覆盖 pass 上限、顺序、预算、原子
拒绝、引用生命周期、调用阶段及示例模式切换。原生像素、驱动编译与目标创建/释放
循环尚未验收；本轮未开窗口。无窗口不能证明 Bloom、调色或扭曲的实际显示效果。
同项无窗口 ASan/UBSan 与材质边界回归通过；关闭高级模块的构建及能力拒绝检查
通过。API 参考和项目内注解已重新生成并检查一致性。未执行全套回归或压力测试。

2026-09-27：修正示例的图集单帧选取，实际查看关闭与四 pass Bloom＋调色。
检查世界像素变化、UI 字形不变和目标数量；单独调色、扭曲及资源循环仍未覆盖。
详见[视觉记录](../verification/systems/advanced-render.md)。
