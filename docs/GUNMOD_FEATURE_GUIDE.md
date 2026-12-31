# Gunmod 扩展功能、控制台指令与实体索引

本说明面向当前 Gunmod Xash3D Featureful Android 移植分支。运行环境为 Xash3D FWGS 0.21；Gunmod 游戏逻辑主要由服务端 GameDLL 扩展实现。下文只列出 Gunmod 新增或由 Gunmod 构建补入的内容，不把 Featureful SDK 原生功能冒充为 Gunmod 新增功能。

**重要状态说明：** 本文按代码中已注册/已实现的接口整理。代码存在不等于所有功能均已在真实设备、所有地图和所有游戏模式中通过测试。具体功能可能受服务器模式、地图实体、配置文件、客户端 HUD 版本及资源文件影响。

## 1. 新增武器与武器 classname

| 武器 | classname | 作用与状态 |
|---|---|---|
| 重力枪 | `weapon_gravgun` | 主攻击抓取/释放可交互目标，副攻击推动目标。可处理 Gunmod 道具、AR2 能量球、巴比伦之门 Bolt，以及部分一般物理实体、玩家和怪物。不同目标类型的交互能力并不完全相同。 |
| AR2 | `weapon_ar2` | 主、副攻击模式不同；副攻击发射能量球。能量球具备碰撞、伤害、爆炸和重力枪交互逻辑。 |
| Big Cock | `weapon_big_cock` | Gunmod 专属武器，使用扩展层武器参数、弹药与攻击事件。 |
| 巴比伦之门 | `weapon_gateofbabylon` | 主攻击发射已准备的门/投射物，副攻击生成额外传送门；最多七个，达到上限后继续使用副攻击会清除现有门。Bolt 有碰撞、伤害和特效，并可与重力枪交互。 |
| 传送枪 | `weapon_portalgun` | 主、副攻击分别发射两种颜色的传送门；再次发射同色门会替换旧门。两门连接后可在门间传送，并尝试保留动量与方向。墙面、地面、天花板组合仍需继续验证。 |
| 手枪占位武器 | `weapon_pistol3` | 继承 Featureful 手枪基础类的独立武器 ID/HUD 占位符；不是已配置完成的独立新枪。 |
| 冲锋枪占位武器 | `weapon_smg3` | 继承 Featureful 冲锋枪基础类的独立武器 ID/HUD 占位符；不是已配置完成的独立新枪。 |
| 步枪占位武器 | `weapon_rifle3` | 继承 Featureful 步枪基础类的独立武器 ID/HUD 占位符；不是已配置完成的独立新枪。 |
| 霰弹枪占位武器 | `weapon_shotgun3` | 继承 Featureful 霰弹枪基础类的独立武器 ID/HUD 占位符；不是已配置完成的独立新枪。 |
| 狙击步枪占位武器 | `weapon_sniperrifle3` | 继承 Featureful 狙击步枪基础类的独立武器 ID/HUD 占位符；不是已配置完成的独立新枪。 |

旧版 Big Cock classname 别名：`weapon_90mhandcock`。它是兼容别名，不代表另一把独立武器。

Featureful 原生的 M249、Knife、Shock Rifle、Displacer 和 Grapple 直接复用 SDK 实现，不列为 Gunmod 新增武器。

## 2. 新增实体 classname

以下是代码中注册的 Gunmod 实体/辅助实体。武器 classname 已在上一节单独列出。

| classname | 用途 |
|---|---|
| `item_jumpkit` | Jump Kit 拾取物；拾取后授予二段跳、滑铲、贴墙/墙跑及蹬墙跳能力。 |
| `prop` | Gunmod 物理道具实体；支持扩展物理属性、碰撞、部分破坏/伤害逻辑，可与重力枪交互。 |
| `bottle` | 瓶子物理实体，具有独立碰撞和交互逻辑。 |
| `gm_grenade` | Gunmod 定时手榴弹；可弹跳、定时引爆并造成范围伤害。 |
| `ar2grenade` | AR2 副攻击发射的能量球实体；负责飞行、碰撞、伤害、爆炸及相关特效。 |
| `flying_crowbar` | 飞行撬棍投射物；由普通撬棍副攻击投掷，命中造成伤害，并尝试重新生成可拾取撬棍。 |
| `gateofbabylon_bolt` | 巴比伦之门发射的 Bolt 投射物；负责飞行、碰撞和伤害。 |
| `gateofbabylon_spawner` | 巴比伦之门的门/投射物生成辅助实体。 |
| `portal_surface` | 传送枪生成的传送门表面/入口实体。 |
| `gunmod_gravgun_dropalign` | 重力枪释放目标时使用的短时位置/落点对齐辅助实体。 |
| `gunmod_bot` | 服务端管理的 Gunmod Bot 玩家实体；Bot AI 和服务器权威状态由服务端维护。 |
| `gunmod_coop_checkpoint_state` | Co-op 检查点状态实体；保存检查点信息并支持跨地图转换。 |
| `gunmod_script_entity` | 动态实体工厂/通用包装实体；实际生成时保留配置中指定的动态 classname。 |

### 配置文件定义的动态 classname 示例

`port/gunmod/assets/cfg/gunmod/entities.cfg` 与 `entities.json` 支持声明动态实体。以下是当前 JSON 示例文件中的 classname，不是硬编码的独立 C++ 类；只有配置加载成功且地图/生成逻辑实际创建它们时才会出现。

| 示例 classname | 配置类型 | 作用 |
|---|---|---|
| `gm_example_crate_json` | prop | 示例物理箱/道具。 |
| `gm_healthkit_json` | item | 恢复生命值的动态拾取物。 |
| `gm_armor_pickup_json` | item | 增加护甲的动态拾取物。 |
| `gm_9mm_ammo_json` | item | 提供 9mm 弹药的动态拾取物。 |
| `gm_mp5_alias_json` | weapon | 指向已注册、参数驱动武器的动态武器别名示例。 |
| `gm_generic_scientist_json` | npc | 使用科学家模型的动态 NPC 示例。 |

动态定义支持的类型包括 `prop`、`entity`、`item`、`weapon` 和 `npc`。动态武器只能包装已注册且使用 Featureful 参数驱动攻击路径的武器；不能自动复制自定义 NativeAttack 武器的全部行为。

## 3. 新增控制台指令（逐条）

以下命令由 Gunmod 服务端注册，或由 Gunmod Co-op 玩家命令处理器识别。需要管理员权限的服务器管理命令应在服务器控制台/RCON 中执行。

### 武器、弹药与灯光

- `mp_allow_weapon <weapon_classname> <0|1>`：将指定武器加入/移出 Gunmod 自定义出生装备允许列表；不带完整参数时列出当前列表。
- `mp_allow_ammo <ammo_name> <amount>`：设置 Gunmod 自定义弹药的出生发放数量；负数会被归零。Featureful 原生弹药仍由 Featureful 的 maxammo 配置管理。
- `mp_lightstyle <number> <pattern>`：设置指定编号的世界灯光样式；编号范围为 0–255。
- `ent_rungc [0]`：立即运行一次 Gunmod 实体垃圾回收/清理扫描；自动维护也会在实体压力较高时运行。

### Bot 管理命令

- `bot_add [name]`：添加一个 Bot，可选指定名称。
- `addbot [name]`：`bot_add` 的传统别名。
- `bot_super <bot_name> [0|1]`：只对指定名称的 Bot 开启/关闭超级模式；开启后会为该 Bot 补齐支持的武器与弹药。
- `bot_kick [name|all]`：移除指定 Bot；不指定名称或使用 `all` 时移除全部 Bot。
- `bot_remove [name|all]`：`bot_kick` 的别名。
- `bot_kill [name]`：杀死指定 Bot；不带名称时按命令处理器的默认目标规则执行。
- `bot_difficulty <1-5>`：设置 Bot 难度。
- `bot_skill <1-5>`：`bot_difficulty` 的别名。
- `bot_quota <number>`：设置服务器目标 Bot 数量；实际数量受 Bot 上限和当前模式限制。
- `bot_pause`：暂停 Bot AI；Bot 实体仍保留在服务器中。
- `bot_resume`：恢复 Bot AI。
- `bot_status`：显示 Bot 数量、难度及相关状态。

### Co-op 地图切换与检查点命令

- `coop_nextmap <mapname>`：由服务器管理员强制指定下一张地图。
- `coop_vote_enable`：启用 Co-op 地图切换投票。
- `coop_vote_disable`：关闭投票；达到当前 3/5 真人玩家准备条件时直接切图。
- `coop_checkpoint`：在当前地图建立检查点。
- `coop_checkpoint_list`：列出当前地图可用检查点及编号。
- `coop_loadcheckpoint <index>`：载入指定编号的检查点。
  
检查点命令受 `mp_coop_checkpoints` 控制。检查点的完整跨地图、存档恢复及所有地图兼容性仍需实测。

### Co-op 玩家指令

以下由 Gunmod Co-op 玩家命令处理器识别，供玩家查看队友、观战、复活和参与切图投票：

- `coop_players`：列出当前存活真人/玩家槽位、观战目标及可用复活点状态。
- `coop_watch <slot>`：观察指定客户端槽位的存活队友；调用者必须处于观察者状态。
- `coop_spawn <slot>`：在指定存活队友附近寻找安全位置并排队/执行复活。
- `coop_vote yes`：对当前进行中的下一关投票表示赞成。
- `coop_vote no`：对当前进行中的下一关投票表示反对。

## 4. 新增服务器 CVar（逐条）

这些 CVar 可在服务器控制台或配置文件中设置。除特别说明外，`1` 表示启用，`0` 表示关闭。

### Gunmod 武器与游戏规则

- `mp_gunmod`（默认 `1`）：Gunmod 自定义武器总开关，关闭时不启用扩展自定义武器预缓存/注册路径。
- `mp_tolchock`（默认 `0`）：控制 Gunmod Tolchock 相关特殊行为。
- `mp_gravgun_players`（默认 `0`）：控制重力枪对玩家实体的交互支持。
- `mp_semclip`（默认 `0`）：启用服务端半穿透碰撞规则。
- `mp_unduck`（默认 `0`）：控制 Gunmod 的强制站立/解除蹲伏辅助规则。
- `mp_ar2_mp5`（默认 `0`）：让 AR2 使用 MP5 弹药配置。
- `npc_corpse_fade`（默认 `1`）：NPC 尸体淡出策略；`0` 不淡出，`1` 仅多人模式淡出，`2` 所有模式淡出。该 CVar 由 Gunmod 构建适配层补入 Featureful 的 NPC 尸体处理流程。

### Co-op 规则

- `mp_coop_noangry`（默认 `0`）：抑制玩家伤害引起的友好 Talk Monster 仇恨反应。
- `mp_coop_checkpoints`（默认 `1`）：启用/禁用 Gunmod Co-op 检查点功能。
- `mp_coop_friendlyfire`（默认 `0`）：Co-op 友军伤害开关。
- `mp_coop_spawn_nocollision`（默认 `0`）：控制 Co-op 出生保护阶段的玩家碰撞处理。
- `mp_coop_player_nocollision`（默认 `0`）：控制 Co-op 玩家之间的碰撞处理。

### HUD

- `hud_colorful`（默认 `0`）：启用/关闭 HUD 彩色循环同步。
- `hud_colorful_speed`（默认 `0.35`）：控制 HUD 颜色变化速度；有效计算范围会被限制在 0–5。
- `hud_colorful_mode`（默认 `0`）：选择 HUD 颜色效果模式，详见下一节。

### Bot AI 与聊天

- `gm_bot_quota`（默认 `0`）：目标 Bot 数量。
- `gm_bot_skill`（默认 `3`）：Bot 难度，范围 1–5。
- `gm_bot_enabled`（默认 `1`）：Bot AI 总开关。
- `gm_bot_debug`（默认 `0`）：输出 Bot AI 调试信息。
- `gm_bot_hobby_enabled`（默认 `1`）：启用 Bot 的可选武器偏好/兴趣行为。
- `gm_bot_hobby_spawn_chance`（默认 `20`）：Bot 出生时触发兴趣武器选择的概率百分比。
- `gm_bot_panic_fall`（默认 `1`）：启用 Bot 对坠落/危险地形的恐慌规避行为。
- `gm_bot_panic_chance`（默认 `0.18`）：危险情况下触发恐慌规避的概率参数。
- `gm_bot_chat_language`（默认 `0`）：Bot 聊天语言选择；`0` 中文，`1` 英文。
- `gm_bot_separation`（默认 `1`）：启用 Bot 之间的分离/防重叠行为。
- `gm_bot_separation_distance`（默认 `160`）：Bot 分离行为使用的目标距离参数。
- `bot_language`（默认 `0`）：Gunmod 预留/兼容的 Bot 语言选择项；`0` 中文，`1` 英文。当前 Bot AI 实际聊天语言由 `gm_bot_chat_language` 控制。

## 5. HUD 彩色模式编号

`hud_colorful 1` 启用，`hud_colorful 0` 关闭。效果模式由 `hud_colorful_mode` 选择：

| 数值 | 效果 |
|---|---|
| 0 | 彩虹色相循环 |
| 1 | 彩虹色相平滑切换，并叠加明暗呼吸 |
| 2 | RGB 三通道独立脉冲 |
| 3 | 多色渐变 |
| 4 | 随机跳色 |
| 5 | 红色系深浅循环 |
| 6 | 橙色系深浅循环 |
| 7 | 黄色系深浅循环 |
| 8 | 绿色系深浅循环 |
| 9 | 青色系深浅循环 |
| 10 | 蓝色系深浅循环 |
| 11 | 紫色系深浅循环 |
| 12 | 粉色系深浅循环 |
| 13 | 灰阶深浅循环 |

此功能的颜色由服务端计算并同步，但实际显示需要客户端 HUD 接收/渲染支持；仅包含原版 Featureful 客户端的构建可能无法显示全部效果。

## 6. Jump Kit 移动能力

拾取 `item_jumpkit` 后获得以下能力：

- **二段跳：** 空中先松开跳跃键，再次按下触发第二跳。
- **滑铲：** 达到速度条件后蹲下触发；可以先蹲再落地，只要速度仍满足条件即可进入滑铲。
- **贴墙/墙跑：** 接近有效墙面时产生吸附力并沿墙移动。
- **蹬墙跳：** 离开墙面时获得向外及向上的速度。
- **重新吸附限制：** 离墙后有短暂延迟，避免连续吸附抖动。

具体速度阈值、加速度和墙面吸附参数可能随测试调整；Jump Kit 不应被理解为改变原版基础跳跃高度的全局重力修改。

## 7. Co-op 与 Bot 功能概览

- **拾取共享：** 部分武器、物品和弹药拾取会分发给存活队友；共享武器会在部分重生/地图切换流程中恢复。
- **检查点：** 可建立、列出和载入当前地图检查点。
- **地图切换：** 支持真人玩家准备人数统计、管理员强制下一地图及可选投票流程。
- **Bot：** 服务端创建和管理 Bot，AI、移动、感知、聊天和战斗逻辑运行在服务端；Co-op、Deathmatch 与单人模式行为保持模式隔离。
- **单人 Bot：** 使用服务端 NPC 实体路径，不与真人玩家共享生命值、背包和武器状态。
- **导航：** 持续改善楼梯、斜坡、梯子、障碍绕行及无导航文件地图的局部探索。地图路径和特殊武器行为仍需实际验证。

## 8. 使用与兼容性注意

- 武器操作沿用当前游戏控制设置中的主攻击/副攻击按键。
- 服务器指令与 CVar 只在包含对应 Gunmod 服务端扩展的 GameDLL 中存在。
- 动态实体配置文件位于 `cfg/gunmod/entities.cfg` 和 `cfg/gunmod/entities.json`。
- 部分功能仍处于移植或实测阶段；地图实体、客户端 HUD、多人同步、传送门方向及存档转换均可能影响表现。
- Featureful SDK 原生武器和原生指令不列入 Gunmod 新增清单。
