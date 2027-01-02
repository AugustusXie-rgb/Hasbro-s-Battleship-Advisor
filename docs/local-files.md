# 本地文件格式

这些格式保持稳定。以后的版本应继续读写同一格式；若必须增加字段，只能在文件末尾追加，并且旧字段的含义不变。

## 安装后的目录

安装程序默认写到：

`%LOCALAPPDATA%\HasbroBattleshipAdvisor\`

目录内容：

```
HasbroBattleshipAdvisor.exe
hba_algorithm.dll
data\
  games\
    game-YYYYMMDD-HHMMSS-NNN.hbg
```

程序只从自己所在目录加载 `hba_algorithm.dll`，对局文件只写到同目录的 `data\games\`。拷贝整个安装目录即可带走程序、算法和对局记录。运行不需要联网。

直接运行仓库里的 `dist\HasbroBattleshipAdvisor.exe` 时，也要让 `hba_algorithm.dll` 和它在同一目录。对局文件会写到 `dist\data\games\`。

## 对局文件 `HBA-GAME 1`

每个文件只记录一局。扩展名是 `.hbg`。文本为 UTF-8。写入时使用 `\n`；Windows 文本模式也可能写成 `\r\n`。读取时两种换行都要接受。

```
HBA-GAME 1
result win
shots 12
fleet 5 5 4 3 3 2
own 1
own-occ 000... 
enemy-known 1
enemy-complete 0
enemy-board ..mhs...
sunk 1
sunk-ship 0 2 6 6 0
steps 2
step 4 4 1
step 4 5 0
```

字段：

- `result`：`win`、`loss` 或 `unfinished`。`win` 是胜利，`loss` 是失败，`unfinished` 是未结束。旧文件只有 `win` 和 `loss`，仍然可以读取。未结束的对局会保存已经记下的敌方位置，但不计入胜负比较。
- `shots`：本局已标注的格子数。
- `fleet`：舰数，后面跟每艘舰长。
- `own`：`1` 表示记下了我方布阵。
- `own-occ`：我方布阵时为 100 个 `0`/`1`，按行优先，A1 在最前。没有我方布阵时为 `-`。
- `enemy-known`：只要记下了任意命中、未命中或击沉格，就是 `1`。
- `enemy-complete`：五艘敌舰标都已放下时为 `1`。
- `enemy-board`：100 个字符。`.` 未知，`m` 未命中，`h` 命中但尚未用舰标确认击沉，`s` 已被放下的舰标盖住。
- `sunk`：已放下的敌方舰标数量。
- `sunk-ship`：`序号 舰长 行 列 竖放`。行和列从 0 开始，A1 是 `0 0`。`竖放` 为 `1` 表示竖放。
- `steps`：本局按顺序记下的射击步数。旧文件没有这一段时，仍按棋盘上的命中和未命中统计。
- `step`：`行 列 命中`。行和列从 0 开始。`命中` 为 `1` 表示这一步命中，为 `0` 表示未命中。

败局也必须写出当时已经知道的敌方位置。不能因为 `enemy-complete` 为 `0` 就丢掉这一局。

旧版单文件 `HBA1` / `games.txt` 仍可导入。导入后每一局会拆成独立的 `.hbg` 文件。`HBA1` 只保留了完整敌方布阵，没有逐格的未命中记录。

## 算法文件

`hba_algorithm.dll` 是可替换的本地算法库。程序启动时调用：

```
int hba_algorithm_api(void);
```

当前返回 `3`。以后的程序只要这个返回值仍大于或等于它所需要的版本，就可以加载并调用同一组函数。

稳定导出：

- `bs_default_config`、`bs_clear_board`、`bs_analyze`
- `bs_ship_cells`、`bs_cells_overlap`、`bs_layout_occupancy`、`bs_layout_legal`
- `bs_enemy_history`、`bs_history_detail`、`bs_apply_history`、`bs_recommend_opening`
- `bs_games_load_dir_w`、`bs_game_save_dir_w`、`bs_games_import_hba1_w`
- `bs_game_read`、`bs_game_write`

`bs_enemy_history` 和 `bs_history_detail` 读取已保存对局中每一步的格子和命中结果。旧文件没有逐步记录时，仍读取棋盘上的命中、未命中和击沉格，包括败局。某个坐标至少被射击两次，并且历史命中率明显低于已观察格子的平均命中率时，`bs_apply_history` 会降低这一格的推荐分数。格子上显示的数字仍是当前这一局的命中概率。

`bs_recommend_opening` 会使用已保存的胜负，以及这些对局里已经知道的敌方位置和逐步射击记录。未知格会按该局记录补成与命中、未命中、已放下舰标一致的布局，再参与开局比较。历史命中率明显偏低的格子，会降低被先搜索到的机会，己方舰放在这些格子上会得到额外考虑。

替换算法时，保持上述函数名和 `HBA-GAME 1` 文件格式，然后只更换 `hba_algorithm.dll`。
