# Gunmod CTF 模式设计与移植计划

状态：设计基线（独立分支 `feature/ctf-mode`）

## 目标与边界

在 Gunmod-Xash3d-Featureful 中增加独立的 Capture the Flag（CTF，夺旗）游戏模式。CTF 与 Deathmatch、Co-op、单人剧情保持模式级隔离：各自拥有独立的 GameRules、队伍/玩家状态和模式初始化；只共享确有必要的底层工具、消息发送辅助函数和通用实体查询能力。

本功能以 Android ARM64 / Xash3D FWGS 0.21 为首要运行目标。所有新增玩法代码放在 `port/gunmod/`，通过 `cmake/GunmodProjectInclude.cmake` 加入 server target。不得直接修改或提交 `upstream/halflife-featureful`、`upstream/xash3d-fwgs` 子模块内容；SDK 必要接入通过现有构建脚本临时补丁完成，并在构建结束时恢复、验证干净。

## 参考源码的研究结论

### OP4 Updated（主要玩法参考）

公开仓库：<https://github.com/twhl-community/halflife-op4-updated>

重点研究范围：

- `dlls/ctf/ctfplay_gamerules.cpp/.h`：CTF 专用 GameRules、队伍分配/平衡、队伍计分、玩家加入/死亡/重生、回合结束。
- `dlls/ctf/CTFGoalFlag.cpp/.h`：旗帜出生、拾取、携带、掉落、自动回旗、触碰基地得分。
- `dlls/ctf/CTFGoalBase.cpp/.h`、`CTFGoal.cpp/.h`：基地与目标触发器。
- `dlls/ctf/CTFSpawn.cpp/.h`：CTF 出生点。
- `dlls/ctf/CTFDetect.cpp/.h`：地图 CTF 配置和参数读取。
- `dlls/ctf/CTFDefs.h`：队伍、旗帜和道具状态定义。
- `cl_dll/hud_flagicons.cpp`：旗帜 HUD 表现，仅作界面行为参考。

OP4 代码揭示的关键地图契约包括 `info_ctfdetect`、`item_ctfflag` 以及队伍基地/目标实体；地图配置可控制是否启用 CTF、旗帜回归时间、基地防守距离、护送/助攻时间、道具重生时间和回合分数上限。实现时应先建立 Gunmod 自己的 classname/keyvalue 契约，不应假设 OP4 地图实体可以不经适配直接工作。

**版权边界：** OP4 CTF 多个源文件具有明确的 Valve 文件级限制声明，限定为 Valve 产品的非商业增强用途，并禁止未经书面许可的其他使用、分发或修改。仓库公开不等于代码可任意复制。当前只把它作为行为和接口研究资料；在没有取得明确授权前，不复制、改写或移植其受限实现代码，也不复制其专属资源。

### AG66（HUD 与竞技体验参考）

公开仓库：<https://github.com/martinwebrant/agmod>

重点研究范围：

- `src/dlls/agctf.cpp/.h`：旗帜状态、夺旗事件、团队得分和 CTF 流程。
- `src/dlls/teamplay_gamerules.cpp/.h`：通用团队管理和团队分数。
- `src/cl_dll/aghudctf.cpp/.h`：旗帜状态图标、携带状态和声音消息。
- 团队菜单、计分板和队伍消息：研究其信息组织和反馈节奏。

AG66 适合参考竞技模式的玩家反馈和 HUD 信息结构，不作为 OP4 机制的替代实现。AG66 对应源文件也带有 Valve 非商业增强限制声明，因此同样不直接复制源代码或资源。

## Gunmod 的实现架构

### 1. 独立模式规则

新增独立的 CTF 规则类，例如 `CGunmodCTFGameRules`，继承当前 Featureful 的多人规则基类。它负责：

- `IsCTF()` / `IsTeamplay()` / 游戏模式描述。
- 玩家加入时的队伍分配、人数平衡和队伍变更。
- CTF 专用出生点选择、重生规则和装备初始化。
- 玩家死亡、断线、切换队伍时的旗帜处理。
- 队伍分数、个人分数、夺旗次数、回合计时和胜负判定。
- 回合结束、地图切换和状态重置。

CTF 选择必须是显式模式开关，不得通过 `deathmatch` 或 `coop` 的副作用判断。建议新增服务器 CVar：`mp_ctf`（默认 0）、`mp_ctf_scorelimit`、`mp_ctf_timelimit`、`mp_ctf_flagreturntime`、`mp_ctf_teambalance`。最终默认值和命令名在实现前统一确认，避免与已有配置冲突。

### 2. 独立实体

首轮建议使用 Gunmod 自己的实体命名空间：

- `info_gunmod_ctf`：地图模式配置入口和规则参数。
- `info_ctf_team_spawn`：队伍出生点，KeyValue 指定队伍。
- `item_gunmod_ctf_flag`：旗帜实体，支持 home / carried / dropped 状态。
- `info_ctf_team_base`：队伍基地/得分区域。
- 可选 `trigger_ctf_capture`：若地图需要独立触发区，则与基地实体明确区分。

如果为了兼容现有 OP4 地图而支持 `item_ctfflag`、`info_ctfdetect` 等旧 classname，应实现为 Gunmod 自己的兼容解析层，并逐项验证 KeyValue 语义；不得把兼容性等同于直接复用 OP4 代码。

旗帜状态必须由服务器权威管理。旗帜被拿起后记录携带者的稳定实体引用/序列号；携带者死亡、断线、切换队伍或实体失效时安全掉落或回旗。地图切换、实体删除和重复触碰都必须防止重复计分。

### 3. 首轮玩法规则

建议先完成可测试的经典双队 CTF 核心闭环：

1. 两支队伍，各自拥有一个己方旗帜和基地。
2. 玩家触碰敌方旗帜后拾取；同队玩家不能拾取己方仍在基地的旗帜。
3. 携带旗帜者死亡时旗帜掉落；队友可触碰掉落旗帜使其回归己方基地；敌方可重新拾取。
4. 旗帜掉落后经过 `mp_ctf_flagreturntime` 自动回归。
5. 只有己方旗帜处于基地状态时，玩家携带敌旗进入己方基地才可得分。
6. 成功夺旗后恢复双方旗帜状态、增加队伍分数和夺旗者个人统计。
7. 分数上限或时间到达时结束回合；平局规则明确且可复现。
8. 队伍人数差异受限，玩家重连和地图重载不会造成队伍/旗帜状态残留。

核心夺旗闭环稳定后，扩展 OP4 专属强化道具、阵营角色模型、旗帜警报和 CTF Bot 战术；复杂助攻奖励、基地防守奖励和多阶段回合机制仍留待后续。

### 4. HUD 与客户端约束

当前仓库的构建边界是：Gunmod 扩展只编译进 server，Featureful client 保持原版未修改。因此第一阶段不能假设自定义 CTF HUD 消息会被现有客户端识别。

第一阶段优先使用客户端已支持的通用消息、团队信息、计分和通知能力，至少反馈：队伍归属、双方比分、旗帜状态、自己是否携带旗帜、夺旗/回旗/旗帜掉落/回合结束事件。不得发送未注册的自定义 UserMessage 后就宣称 HUD 已完成。

如后续确实需要旗帜图标、专用声音和完整 CTF 计分板，需单独审计客户端兼容方案；不得悄悄把 Gunmod 代码注入 `libclient_android_arm64.so`，也不得破坏现有“原版 Featureful client”构建约束。可先研究客户端已有 TeamInfo、TeamScore、StatusText 等消息能否表达必要信息。

### 5. 构建接入

当前 `cmake/GunmodProjectInclude.cmake` 使用显式 server source list。CTF 源文件必须逐个加入该列表，不能依赖未审计的通配符。新增代码仅进入 server target；客户端不新增源文件。

GameRules 选择需要在 `scripts/build-android-baseline.sh` 的临时 Featureful 适配步骤中增加窄范围、可重复执行的 hook：在现有 `InstallGameRules()` 的规则选择链中优先判断 CTF，再保持 DM、Co-op 和普通单人分支原有顺序及语义。脚本必须备份、恢复受影响 SDK 文件，并纳入 SDK cleanliness 检查。

## 当前代码状态（开发分支）

已经落地的第一轮服务器端骨架：

- 新增服务器控制台命令 `ctf 1` / `ctf 0`：启用或关闭 `mp_ctf`，并重载当前地图，让 GameRules 在地图初始化时重新选择；启用时暂存原 `deathmatch` / `coop` 值并设置 `deathmatch 1`、`coop 0`，关闭时恢复原值。手动修改 `mp_ctf` 仍需重新加载地图，不能在当前 GameRules 实例上热切换。
- `mp_ctf 1` 在 `InstallGameRules()` 中优先选择独立的 `CGunmodCTFGameRules`，继承 Featureful 的团队规则基类；默认关闭，不影响其他模式。
- 两队固定为 `Black Mesa` 与 `Opposing Force`，自动按人数较少的一队分配；队伍模型分别映射到基础游戏已有的 `gordon` 与 `hgrunt`，避免把队伍显示名误当成模型名。
- `info_ctf_team_spawn`：KeyValue `team` 指定队伍，玩家优先从本队出生点重生；缺少对应出生点时回退 Featureful 原生出生点。
- `item_gunmod_ctf_flag`：KeyValue `team` 指定旗帜所属队伍，支持拾取、携带、死亡/断线掉落、队友触碰回旗、敌方重拾和 30 秒自动回旗。
- `info_ctf_team_base`：KeyValue `team` 指定基地；携带敌旗进入己方基地，且己方旗帜在基地时，才完成夺旗。
- 夺旗增加携旗者 10 分，并同步原生 ScoreInfo；`mp_ctf_scorelimit` 默认 5，达到夺旗数后进入回合结束流程。
- 当前比分和事件通过现有聊天消息反馈；OP4 五类强化道具、阵营角色随机模型、旗帜拾取警报和基础 CTF Bot 目标策略已加入服务器端第一版。专用图标 HUD、助攻/防守奖励和完整回合计时仍未实现。

示例地图实体约定：

```
info_ctf_team_spawn { team "Black Mesa" }
info_ctf_team_spawn { team "Opposing Force" }
item_gunmod_ctf_flag { team "Black Mesa" }
item_gunmod_ctf_flag { team "Opposing Force" }
info_ctf_team_base { team "Black Mesa" }
info_ctf_team_base { team "Opposing Force" }
```

OP4 地图实体兼容层也已开始接入：`item_ctfflag`（读取 `goal_no=1/2`）、`info_ctfspawn`（读取 `team_no=1/2`）、`item_ctfbase`（显示地图提供的基地模型）和 `info_ctfdetect`（读取 `flagreturntime`、`map_score_max`）。OP4 风格地图中，玩家触碰仍在基地的己方旗帜即可尝试交旗；因此不强制要求额外的 `info_ctf_team_base` 区域实体。原版 OP4 的其他 goal/trigger 变体仍需逐个审计，不能据此宣称所有 OP4 CTF 地图都已兼容。

这只是首轮可编译目标，不代表已经完成游戏内验证。必须先通过 Android ARM64 编译，再用至少两名真人玩家在含有上述实体的测试地图中验证拾旗、回旗、掉旗、夺旗、重生和换图。

### OP4 地图兼容约定

首轮适配按公开 OP4 CTF 地图实体的行为契约实现，不复制其受限源码：

- `item_ctfflag`：兼容 `goal_no` / `team_no`（1 = Black Mesa，2 = Opposing Force），并使用地图实体自身的 `model`。
- `info_ctfspawn`：兼容 `team_no`，转换为本地出生点索引并按队伍选择；OP4 运行时会将出生点 classname 改为 `ctfs1` / `ctfs2`，Gunmod 查找逻辑也兼容这两个 classname。
- `item_ctfbase`：作为基地模型显示实体；夺旗触发点按 OP4 地图契约由己方旗帜在基地时的触碰判定承担。
- `info_ctfdetect`：读取 `flagreturntime` 和 `map_score_max`，分别控制掉旗回归时间与地图夺旗上限。
- Gunmod 模式开关为 `mp_ctf 1`，并要求 `deathmatch 1`、`coop 0`。CTF 选择钩子明确排除 Co-op 和单人剧情，不会因 CTF CVar 被误设而覆盖它们。

## 实施顺序与验收标准

### 阶段 A：架构与编译接入

- [ ] 新增 CTF 专属头文件和服务器源文件。
- [ ] 新增独立 GameRules 类和显式模式选择。
- [ ] 注册 CTF 实体与 CVar。
- [ ] 不改变 DM、Co-op、单人规则。
- [ ] Android ARM64 server 编译通过，Featureful 子模块恢复干净。

### 阶段 B：核心夺旗闭环

- [ ] 队伍分配、平衡和队伍出生点。
- [ ] 旗帜 home / carried / dropped 状态机。
- [ ] 拾旗、死亡掉旗、队友回旗、敌方重拾、超时回旗。
- [ ] 己方旗帜在基地时才允许成功得分。
- [ ] 队伍/个人计分和胜负判定。
- [ ] 防止重复触碰、重复得分、无效携带者和实体释放后的悬空引用。

### 阶段 C：多人和地图验证

- [ ] 两队多玩家同时测试。
- [ ] 携旗者断线、死亡、切队、重生和地图切换测试。
- [ ] 地图缺少 CTF 配置实体时有明确且安全的行为。
- [ ] 旗帜实体不会因地图清理、回合结束或重生逻辑丢失。
- [ ] DM、Co-op 和单人模式回归测试，确认未被 CTF 逻辑污染。

### 阶段 D：信息反馈与扩展

- [ ] 用现有客户端消息完成基础队伍/比分/旗帜状态反馈。
- [ ] 评估完整图标 HUD 是否需要独立客户端工作。
- [ ] 再决定是否加入 OP4 风格道具、助攻/防守奖励和更多地图 KeyValue。

## 当前结论

先实现服务器权威的双队经典 CTF 核心，不先追求完整 OP4/AG66 功能量。OP4 提供机制行为参考，AG66 提供竞技信息呈现参考；Gunmod 自己实现规则、实体、状态机和兼容层。所有代码保持在独立 CTF 模块，且不触碰其他游戏模式。


## CTF 队友碰撞规则

CTF 模式下，Black Mesa 队员之间、Opposing Force 队员之间不发生玩家模型实体碰撞，队友可以直接穿过彼此；敌对队伍之间仍保留正常碰撞，玩家与地图、怪物及普通物理实体的碰撞也不改变。该规则通过 Featureful 现有的服务器端 `ShouldCollide` 适配点按当前 CTF GameRules 状态过滤，不修改玩家实体的全局 `solid` / hull，因此不会把该行为泄漏到 Deathmatch、Co-op 或单人模式。真人玩家和 FakeClient 机器人使用同一判定。


## OP4 风格强化道具

服务器端新增独立 `ctf_powerups.cpp`，兼容 OP4 地图实体：

| Classname | 效果 |
|---|---|
| `item_ctflongjump` | 启用 Long Jump |
| `item_ctfportablehev` | 持有期间逐步恢复护甲，最高 100 |
| `item_ctfregeneration` | 持有期间每 0.5 秒恢复 1 点生命，最高为玩家最大生命值 |
| `item_ctfaccelerator` | 持有期间造成双倍伤害，包含自伤 |
| `item_ctfbackpack` | 持有期间每秒补充所有弹药各 1 发，并将所有已持有及后续拾取的弹匣武器容量临时翻倍；失去背包后恢复原容量 |

- 每名玩家同时只能携带一种强化道具；拾取另一种时会把旧道具抛出。
- 原版 impulse 205 用于主动抛出当前强化道具，可用 `bind x "impulse 205"` 绑定到按键。
- 死亡、断线和切换队伍时会掉落强化道具；地图重载会清理玩家持有状态。
- `info_ctfspawn_powerup` 支持 `team_no`（0=随机，1=Black Mesa，2=Opposing Force）；物品的 `team_no` 可限制只有指定阵营能拾取；`info_ctfspawn_powerup` 的 `team_no` 决定随机重生点的阵营筛选。所有强化道具均要求玩家拥有 HEV 防护服。
- 物品设置 Random Spawn 标志（bit 4）时，初始位置会从 `info_ctfspawn_powerup` 中随机选择；设置 Ignore Spawn Team 标志（bit 8）时忽略出生点队伍限制。掉落物会在 `info_ctfdetect.poweruprespawntime` 指定的时间后回到随机出生点；未配置时使用 `mp_ctf_powerup_respawn`（默认 30 秒）。
- 以上实体只在 CTF GameRules 生效时可拾取，不影响 DM、Co-op 和单人剧情。

目前使用原客户端可识别的聊天提示和拾取音效反馈强化道具，不发送未注册的自定义 HUD 消息；专用强化图标仍属于客户端 HUD 后续工作。

## OP4 阵营音效与角色模型

- 拾取旗帜时按拾旗者阵营播放 OP4 的 `ctf/bm_flagtaken.wav` 或 `ctf/soldier_flagtaken.wav`，并使用全地图可听的衰减设置。
- Black Mesa 与 Opposing Force 使用各自的 OP4 玩家角色模型池。每次加入/切换队伍时，从当前 VFS 中实际存在的模型随机选择；资源不存在时回退到 `gordon` / `hgrunt`。
- 玩家后续修改 userinfo 不会把已经分配的 CTF 阵营模型覆盖回默认模型。

## CTF 机器人行为

CTF 机器人沿用现有 Bot 移动和战斗执行器，但目标决策由 CTF 状态接口驱动：

- 无其他优先目标时向敌方旗帜推进。
- 携带敌旗时向己方旗帜基地撤回。
- 己方旗帜被敌人携带时优先追击携旗者。
- 己方旗帜掉落时前往回收。
- 队友携带敌旗时，约 90% 的机器人将携旗者设为目标并进行护送，约 10% 留在敌方基地附近施压；携旗者本人始终以己方旗帜基地为目标。
- 可见敌人仍会触发正常战斗；明确的聊天移动命令优先于 CTF 自动目标。

这是一层目标驱动与局部避障，不是完整导航网格寻路；复杂地图、楼层转换和长距离绕路仍需实机验证。

### CTF 同队玩家移动穿透

同队穿透同时接入两层碰撞路径：Featureful 的服务器实体对碰撞回调，以及 Xash3D 玩家移动使用的共享 PMove `PM_Ignore` 过滤器。PMove 通过当前移动玩家索引和候选玩家 physent 的实体索引回查两名玩家的 CTF 队伍；只有双方都属于同一 CTF 队伍时才忽略该玩家 physent。敌队玩家、地图几何、怪物和普通物理实体仍保留正常碰撞。Co-op 原有 FakeClient 穿透标记保持独立。


## CTF 启动卡死修复

`ctf 1` / `ctf 0` 只向服务器命令缓冲区排入 `changelevel`，不在命令回调内调用 `SERVER_EXECUTE()`。这样地图卸载和重建由正常服务器命令循环执行，避免在当前命令栈内重入地图切换导致卡死。


## OP4 CTF 深入源码研究记录（2027-01-01）

本轮逐文件核对了公开 OP4 Updated 的 `ctfplay_gamerules.cpp`、`CTFGoalFlag.cpp`、`CTFGoalBase.cpp`、`CTFGoal.cpp`、`CTFSpawn.cpp`、`CTFDetect.cpp` 和五类 `CItem*CTF.cpp`。这里只记录行为契约和与 Gunmod 的差异，不复制受限实现。

### GameRules 与队伍流程

- OP4 的 CTF GameRules 不只是 teamplay 包装：玩家进入时先处于 spectator，之后明确选择 Black Mesa、Opposing Force、Spectator 或 Auto Assign。
- CTF 玩家重生时确保 HEV suit，并在地图没有 `game_player_equip` 时发放 Pipe Wrench、Desert Eagle、Barnacle Grapple 和对应弹药；如果地图放置了 `game_player_equip`，则由地图负责装备。
- `friendlyfire` 关闭时阻止队友伤害；自动瞄准也会跳过队友。
- GameRules 管理时间限制、frag limit、队伍分数、个人进攻/防守/护送统计，以及结束后的统计菜单。
- 目前 Gunmod 已有自动分队、CTF 独立规则和基础重生，但尚未完整复现 OP4 的入场选队、装备策略、队友伤害/自动瞄准策略和统计阶段。

### 旗帜与基地状态机

- OP4 旗帜状态明确为：1=在基地、2=被携带、3=掉落。
- 旗帜初次放置有短延迟，设置模型和碰撞盒后执行 DropToFloor；掉落时保留携带者信息清理、按玩家站立/蹲伏高度放置旗帜，并使用物理运动。
- 旗帜回归会清理玩家身上的旗帜状态、恢复触碰和模型动画、更新基地皮肤，并刷新全队旗帜状态信息。
- 基地不只是静态模型：OP4 会更新动态灯光，旗帜状态也会改变基地 skin。
- Gunmod 已实现服务器权威 home/carried/dropped 状态与基地 skin，但还缺少完整旗帜状态 HUD、动态灯光、原版动画状态和统计反馈。

### 地图配置契约

`info_ctfdetect` 的已知 KeyValue 不止当前 Gunmod 已支持的三个字段，还包括：

- `is_ctf`
- `flagreturntime`
- `basedefenddist`
- `defendcarriertime`
- `captureassisttime`
- `poweruprespawntime`
- `score_icon_namebm` / `score_icon_nameof`
- `map_score_max`

Gunmod 当前读取 `flagreturntime`、`poweruprespawntime`、`map_score_max`。其余字段可作为后续地图兼容和助攻/防守逻辑的输入；在实现前需要先确定 Gunmod 的语义和客户端消息能力。

### 五类强化道具的原版差异

- Jump Pack：OP4 CTF 的特殊冲刺跳，不等同于普通 Half-Life Long Jump Module；公开说明描述为前进时按住蹲伏并快速按跳跃，历史上该道具曾有失效问题。Gunmod 当前仅设置标准 Long Jump 标志，尚非完整 OP4 Jump Pack 行为。
- Shield：每 0.5 秒恢复 1 点护甲，允许上限 150；丢弃时若超过普通上限，会逐步衰减回 100。
- Health：按类似 Shield 的持续恢复方式恢复生命。
- Accelerator：所有武器造成的伤害提高，包含自伤。
- Backpack：OP4 原版拾取时先给予各弹药箱；之后主要为当前选中武器补弹（通常每 0.5 秒 1 发，SMG 榴弹间隔更长），并只翻倍当前活动武器的弹匣容量；RPG 等单发/不可补弹武器不适用。Gunmod 按用户明确要求采用不同规则：每秒所有弹药各补 1 发，并把所有弹匣武器容量翻倍。此差异是有意设计，不应被“还原 OP4”覆盖。
- 通用道具基类处理 team_no、HasSuit、单道具持有限制、拾取冷却、丢弃/抛出、随机出生点和重生；地图随机出生点使用 spawnflag bit 2，忽略阵营筛选使用 bit 3。

### 下一轮优先级

1. 先完成 `ctf 1` 卡死修复并在运行时验证模式切换。
2. 补齐 CTF 入场/队伍切换和地图装备规则，确保 spectator 不会以无队伍状态拾旗。
3. 补齐队友伤害和自动瞄准过滤。
4. 再做完整旗帜状态反馈、护送/防守/助攻统计和 Jump Pack 特殊移动。
5. 对缺失的 `info_ctfdetect` KeyValue 逐项决定支持范围，避免仅为兼容而解析却不产生实际效果。


### CTF 队友伤害控制

新增服务器 CVar `mp_ctf_friendlyfire`，默认值为 0。默认禁止 Black Mesa 队友互相伤害，也禁止 Opposing Force 队友互相伤害；设为 1 时允许队友伤害。敌对阵营之间的伤害不受此开关影响。自动瞄准沿用 Featureful `CHalfLifeTeamplay::ShouldAutoAim`，本身已经排除队友目标。


### CTF 激活与地图切换状态恢复顺序

CTF 规则选择必须发生在 Featureful 的地图切换状态恢复之后。旧地图可能保存 Co-op 状态；若先创建 CTF GameRules、再恢复旧状态，就会让 CTF 规则对象与 `gpGlobals->coop` 不一致。现在显式启用 `mp_ctf` 时，过渡恢复逻辑优先保留 CTF 的 `deathmatch=1`、`coop=0`，清除待恢复标志，然后才选择 CTF GameRules。该修复避免首帧再次把 Co-op 状态写回。它仍需在设备上验证完整地图切换过程。


### 旧地图旗帜引用清理

`InstallGameRules()` 发生在新地图实体 Spawn 之前。CTF 重置现在只清空旧地图旗帜引用、携旗者引用和比分，不再对缓存的旧旗帜实体调用 `ReturnHome()` 或广播。新地图的旗帜由各自的 `Spawn()` 重新登记，避免在地图初始化阶段解引用旧 edict。


### 强化道具重置不访问旧玩家实体

CTF GameRules 安装发生在新地图玩家实体可用之前。强化道具状态重置现在只清空缓存状态和地图刷新参数，不再通过旧玩家 edict 恢复 LongJump 或弹匣容量。旧地图玩家实体由地图切换生命周期销毁；重置阶段不再解引用这些旧指针。
