# Gunmod Dynamic Entity：使用与配置指南

本文介绍如何通过 CFG 或 JSON 注册新 classname，以及如何在地图、控制台和玩家库存中使用动态实体。

> **当前状态：** CFG/JSON 注册、动态 classname 分发和下文列出的基础实体适配器已经实现于服务端源码。Android ARM64 编译和游戏内行为仍需实际验证。本文只描述当前代码支持的能力，不代表 Lua 行为、独立武器 ID 或 Source 风格物理系统已经可用。

## 1. 功能概览

动态实体系统允许资源包注册新 classname，不必为每个实体单独编写 C++ 类或添加静态 LINK_ENTITY_TO_CLASS。

| type | 用途 | 当前行为 |
|---|---|---|
| prop | 道具、可移动物体 | 通用实体；支持模型、碰撞盒、移动类型、固体类型、重力、摩擦和生命值 |
| entity | 通用实体 | 通用实体，使用默认碰撞与移动设置 |
| item | 拾取物 | 复用 Featureful 拾取流程；支持生命、护甲、弹药 |
| npc | 通用 NPC | 基于 CBaseMonster，可设置模型、生命值和碰撞盒 |
| weapon | 武器别名 | 复用一个已注册的 Featureful 可配置武器及其武器槽位、模型和参数 |

CFG/JSON 描述的是数据，不会凭空生成新的 C++ 行为。实际行为由上述通用适配器和现有 Featureful 系统提供。

## 2. 文件位置与加载规则

把配置放在当前游戏 MOD 的 VFS 目录：

- cfg/gunmod/entities.cfg
- cfg/gunmod/entities.json

仓库内置示例位于：

- port/gunmod/assets/cfg/gunmod/entities.cfg
- port/gunmod/assets/cfg/gunmod/entities.json

服务端在地图实体生成前读取这两个文件。两份文件会合并到同一个注册表，因此 classname 和显式 ID 不能重复；base 继承也可以跨文件引用。

加载注意事项：

- 当前没有实时热重载。修改配置后，需重新启动/重新加载游戏会话，并在新地图初始化时重新读取。
- 任一实体定义无效、classname/ID 重复或继承关系错误，都可能导致本次合并注册失败。
- 确认文件确实位于当前 MOD 可读取的 cfg/gunmod/ 路径，而不只是源码仓库目录。

## 3. CFG 格式

CFG 使用实体块：

~~~cfg
entity <classname>
{
    key value
    key "value with spaces"
}
~~~

- 每个定义以 entity 开始，后面直接写 classname。
- 属性写成 key value，也可以写成 key = value。
- 含空格的值必须加双引号，例如 mins "-16 -16 0"。
- 支持 // 和 # 单行注释。
- 同一个实体块不能重复定义同一属性。
- 不要在实体块内部再写 classname；classname 已由 entity 声明头指定。

### 3.1 最小 prop

~~~cfg
entity gm_example_crate
{
    type prop
    model models/xash/barrel_brown.mdl
    mins "-16 -16 0"
    maxs "16 16 32"
}
~~~

### 3.2 带物理参数的 prop

~~~cfg
entity gm_bouncy_crate
{
    type prop
    model models/xash/barrel_brown.mdl

    mins "-16 -16 0"
    maxs "16 16 32"

    move_type bounce
    solid bbox
    gravity 0.8
    friction 0.6
    health 100
}
~~~

字段含义：

- move_type bounce：使用弹跳移动类型。
- solid bbox：使用包围盒碰撞。
- gravity 0.8：设置 GoldSrc 实体重力系数。
- friction 0.6：设置实体摩擦系数。
- health 100：设置实体生命值并允许受到伤害；设为 0 会关闭该实体的受伤能力。

gravity 和 friction 的有效范围均为 0 到 10。它们是 GoldSrc 实体字段，不是 Source 引擎刚体质量、线性阻尼或角阻尼参数。

### 3.3 生命、护甲和弹药拾取物

~~~cfg
entity gm_healthkit
{
    type item
    item_effect health
    model models/w_battery.mdl
    pickup_health 25
}

entity gm_armor_pickup
{
    type item
    item_effect armor
    model models/w_battery.mdl
    pickup_armor 25
}

entity gm_9mm_ammo
{
    type item
    item_effect ammo
    model models/w_9mmclip.mdl
    ammo_type 9mm
    ammo_amount 17
}
~~~

要求：

- 所有 item 都必须有 model。
- item_effect 只能是 health、armor 或 ammo。
- health 必须配置大于零的 pickup_health。
- armor 必须配置大于零的 pickup_armor。
- ammo 必须同时配置有效 ammo_type 和大于零的 ammo_amount。ammo_type 必须是当前游戏已注册的原生弹药名称。

只有玩家实际获得生命、护甲或弹药时才会消耗拾取物。例如，满血玩家触碰生命包时不会消耗它。

### 3.4 通用 NPC

~~~cfg
entity gm_generic_scientist
{
    type npc
    model models/scientist.mdl
    health 50
    mins "-16 -16 0"
    maxs "16 16 72"
}
~~~

model 必须指向有效怪物模型。health 未设置时当前适配器默认 100；mins/maxs 未设置时使用通用人形碰撞盒。这是通用 CBaseMonster，不会自动获得科学家、警卫等具体原生 NPC 的专属 AI、对话、武器或动画逻辑。

### 3.5 武器别名

~~~cfg
entity gm_mp5_alias
{
    type weapon
    weapon_base weapon_9mmAR
}
~~~

weapon_base 必须指向已注册、使用 Featureful 参数驱动攻击路径的可配置武器。

武器别名复用基础武器的 Featureful weapon_id、库存槽位、ItemInfo、模型、参数、音效以及客户端 HUD/预测元数据。因此，两个别名若指向同一个 weapon_base，就不是两把可独立携带的武器，而是共享同一个武器槽位。

当前不能为别名指定独立模型、独立武器参数或新的客户端武器 ID。使用 NATIVE 攻击类型的基础武器会被拒绝，因为通用适配器无法复刻具体 C++ 类的 NativeAttack 实现。

## 4. JSON 格式

JSON 支持单个实体对象，或由多个对象组成的顶层数组。推荐使用数组：

~~~json
[
  {
    "classname": "gm_example_crate_json",
    "type": "prop",
    "model": "models/xash/barrel_blue.mdl",
    "mins": "-16 -16 0",
    "maxs": "16 16 32"
  },
  {
    "classname": "gm_healthkit_json",
    "type": "item",
    "item_effect": "health",
    "model": "models/w_battery.mdl",
    "pickup_health": 25
  },
  {
    "classname": "gm_armor_json",
    "type": "item",
    "item_effect": "armor",
    "model": "models/w_battery.mdl",
    "pickup_armor": 25
  },
  {
    "classname": "gm_ammo_json",
    "type": "item",
    "item_effect": "ammo",
    "model": "models/w_9mmclip.mdl",
    "ammo_type": "9mm",
    "ammo_amount": 17
  },
  {
    "classname": "gm_mp5_alias_json",
    "type": "weapon",
    "weapon_base": "weapon_9mmAR"
  },
  {
    "classname": "gm_generic_npc_json",
    "type": "npc",
    "model": "models/scientist.mdl",
    "health": 50
  },
  {
    "classname": "gm_bouncy_crate_json",
    "type": "prop",
    "model": "models/xash/barrel_blue.mdl",
    "mins": "-16 -16 0",
    "maxs": "16 16 32",
    "move_type": "bounce",
    "solid": "bbox",
    "gravity": 0.8,
    "friction": 0.6
  }
]
~~~

JSON 规则：

- classname、type、model 等文本字段使用 JSON 字符串。
- id、health、pickup_health、pickup_armor、ammo_amount、gravity、friction 等数值字段使用 JSON 数字。
- mins/maxs 当前仍使用包含三个数字的字符串，不是 JSON 数组。
- 支持标准字符串转义，包括 \n、\"、\\ 和 \uXXXX；有效 UTF-16 代理对会转换为 UTF-8。
- 不支持嵌套对象、嵌套数组、布尔值和 null 作为实体属性值。
- JSON 不支持注释，不允许对象内重复属性名。
- 顶层数组后不能追加其他数据。

CFG 和 JSON 使用相同字段名，例如 item_effect、weapon_base、move_type。

## 5. 字段参考

以下是当前注册表解析器认识的字段。字段能被解析，不代表它对所有 type 都有意义；不适用的组合会被拒绝。

| 字段 | 值类型 | 适用类型 | 说明 |
|---|---|---|---|
| classname | 字符串 | JSON；CFG 使用声明头 | 新实体公开 classname；CFG 写在 entity 后 |
| type | 字符串 | 全部 | prop、entity、item、npc、weapon |
| id | 整数 | 全部 | 可选动态定义 ID；省略或为 0 时自动分配 |
| base | 字符串 | 全部 | 继承另一条动态定义 |
| model | 字符串 | prop、entity、item、npc | 模型路径；model_world 是同义字段 |
| health | 数字 | prop、npc | prop 生命值；NPC 生命值 |
| mins | 三分量字符串 | 支持碰撞盒的实体 | 本地空间包围盒最小值 |
| maxs | 三分量字符串 | 支持碰撞盒的实体 | 本地空间包围盒最大值；必须与 mins 同时出现 |
| move_type | 字符串 | prop | none、toss、bounce、fly、noclip |
| solid | 字符串 | prop | not 或 bbox |
| gravity | 数字 | prop | GoldSrc 实体重力系数，范围 0–10 |
| friction | 数字 | prop | GoldSrc 实体摩擦系数，范围 0–10 |
| item_effect | 字符串 | item | health、armor、ammo |
| pickup_health | 数字 | health item | 每次拾取恢复的生命值 |
| pickup_armor | 数字 | armor item | 每次拾取增加的护甲值 |
| ammo_type | 字符串 | ammo item | 已注册的原生弹药名称 |
| ammo_amount | 整数 | ammo item | 每次拾取增加的弹药数量 |
| weapon_base | 字符串 | weapon | 要复用的 Featureful 可配置武器 classname |
| script | 字符串 | 全部 | 当前只保存/继承脚本路径字段；动态实体适配器尚未执行 Lua 行为 |

### 默认值与校验

- classname 最长 63 个字符，只允许字母、数字、下划线和连字符。
- id 不能为负数；显式 ID 不能重复。自动 ID 从 10000 开始分配。该 ID 是 Gunmod 动态定义 ID，不是 edict index，也不是 Featureful weapon_id；省略 ID 时自动分配的值不应被当作跨版本、跨配置文件的永久标识。
- base 必须指向已加载的动态定义；不允许缺失父定义或继承循环。
- mins/maxs 必须同时提供，且每个轴的最小值都必须小于最大值。
- gravity/friction 必须是有限数值，范围 0–10。
- CFG/JSON 不允许重复字段。未知字段、非法数值和不支持的类型组合会导致定义加载失败。
- prop 未设置 move_type 时默认 toss；未设置 solid 时默认 bbox；未设置碰撞盒时使用 (-16, -16, 0) 到 (16, 16, 32)。
- 通用 entity 使用默认碰撞盒、toss 移动类型和 bbox 固体类型；物理配置字段仅开放给 prop。
- 通用 NPC 未配置生命值时使用 100；未配置碰撞盒时使用通用人形碰撞盒。

## 6. 继承（base）

base 可以复用父定义的类型和通用属性。子定义明确填写的字段优先；未填写的字段从父定义继承。当前支持继承：

- type、model、script；
- move_type、solid、gravity、friction；
- health、mins、maxs；
- item_effect、pickup_health、pickup_armor；
- ammo_type、ammo_amount；
- weapon_base。

示例：

~~~cfg
entity gm_crate_base
{
    type prop
    model models/xash/barrel_brown.mdl
    mins "-16 -16 0"
    maxs "16 16 32"
    move_type bounce
    gravity 0.8
    friction 0.6
}

entity gm_small_bouncy_crate
{
    base gm_crate_base
    mins "-8 -8 0"
    maxs "8 8 16"
    gravity 0.5
}
~~~

gm_small_bouncy_crate 会继承父定义的 prop 类型、模型、移动方式和摩擦系数，但使用自己的碰撞盒与重力。

base 只继承定义数据，不会复制父实体，也不会创建新的 C++ 子类。子定义仍有自己的 classname 和动态 ID。

## 7. 在地图和游戏中使用

### 7.1 地图实体

配置加载后，可以像原生实体一样直接在地图实体数据中使用动态 classname：

~~~text
{
    "classname" "gm_example_crate"
    "origin" "0 0 64"
    "angles" "0 0 0"
}
~~~

地图中的 origin、angles 等常规实体键值由 GoldSrc/Featureful 实体生命周期处理；模型、碰撞和类型数据由 Gunmod 注册表提供。

### 7.2 控制台创建

Xash3D 的 ent_create 可以创建已注册的动态 classname：

~~~text
sv_enttools_enable 1
ent_create gm_example_crate
ent_create gm_bouncy_crate
ent_create gm_healthkit
ent_create gm_generic_scientist
~~~

ent_create 使用 Xash3D 实体创建扩展路径。命令是否可用取决于当前游戏环境和 enttools 设置。

### 7.3 give 与武器选择

give 只允许创建适合进入玩家库存的动态 item 和 weapon：

~~~text
give gm_healthkit
give gm_armor_pickup
give gm_9mm_ammo
give gm_mp5_alias
~~~

prop、通用 entity 和 npc 不允许通过 give 创建，应使用地图实体或 ent_create。

获得武器别名后，可以通过动态 classname 选择：

~~~text
use gm_mp5_alias
~~~

武器别名复用 weapon_base 的原生武器 ID，不会在 HUD 中获得独立槽位。

## 8. 保存、切图与运行时限制

- 动态适配器已声明 Featureful Save/Restore 数据描述，并保存动态定义 classname；动态武器还保存解析出的基础武器 ID。
- 代码已接入普通存档/读档序列化路径，但仍需游戏内实测，不能视为已验证无误。
- 动态实体当前主动移除了 FCAP_ACROSS_TRANSITION，因此不能保证实体随地图 transition 保留。需要跨地图保留的实体应由新地图重新生成，或等待后续 transition 状态恢复实现。
- 当前没有运行时热重载命令，不要在地图运行过程中直接修改注册表。
- 动态实体仍占用 GoldSrc/Xash3D 的 edict/entity 资源；动态 classname 不意味着实体数量不受引擎上限约束。
- script 字段当前只是定义数据的一部分，尚未与 Lua 回调系统连接。不要依赖它执行脚本。
- 动态武器不能增加新的客户端武器 ID，也不能实现独立 HUD、独立预测或任意 C++ NativeAttack。
- 通用 NPC 不等同于完整的原生 NPC 行为类。
- 当前物理参数是 GoldSrc 的 pev 移动、碰撞、重力和摩擦设置，不是 Source 引擎级刚体系统；没有质量、力矩、角阻尼、约束或通用物理材质接口。

## 9. 排错建议

**实体没有生成：**

1. 检查配置是否位于当前 MOD 可读取的 cfg/gunmod/ 目录。
2. 检查 classname 拼写和大小写是否完全一致。
3. 检查服务端启动/地图初始化日志中的 Gunmod entity definitions 错误。
4. 检查模型路径是否存在于游戏资源目录。
5. 检查类型必填字段，例如 item 的模型和拾取数值、NPC 的模型、weapon 的 weapon_base。

**配置文件未加载：**

- 检查 CFG 花括号、引号和重复字段。
- 检查 JSON 是否为单个对象或对象数组，是否含注释、嵌套值、尾随逗号或重复属性。
- 检查 CFG 与 JSON 是否定义了相同 classname 或显式 ID。
- 检查 base 父定义是否存在，以及是否形成继承环。

**give 不起作用：**

- give 只接受有效的 item 和 weapon 定义。
- prop、entity、npc 应通过地图或 ent_create 创建。
- weapon_base 必须是已注册的参数驱动型可配置武器。

**模型存在但碰撞异常：**

- 明确设置 mins 与 maxs，并确认每轴最小值都小于最大值。
- 检查 solid 和 move_type 是否符合预期。
- 物理参数不会自动生成更复杂的刚体碰撞形状。

## 10. 当前实现边界

动态 classname 通过 Xash3D FWGS 已有的服务端 Server_GetPhysicsInterface / SV_CreateEntity 扩展回调创建。Gunmod 不需要修改 Xash3D 引擎源码，也不需要修改客户端 DLL。

当前实现包括 CFG/JSON 注册、字段验证、继承、服务端动态 classname 分发、prop、通用 entity、生命/护甲/弹药 item、通用 CBaseMonster NPC、可配置武器别名，以及 prop 的移动类型、固体类型、重力和摩擦配置。

尚未实现或尚未验证的内容包括：动态独立武器 ID、任意原生武器攻击实现、专用 NPC 行为模板、Lua 动态实体行为绑定、配置热重载、跨地图 transition 状态恢复，以及 Android ARM64 构建和游戏内验证。正式发布前仍需在实际地图中测试创建、拾取、武器选择、存档/读档和切图行为。
