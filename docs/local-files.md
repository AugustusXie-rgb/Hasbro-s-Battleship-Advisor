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
```

字段：

- `result`：`win` 或 `loss`。
- `shots`：本局已标注的格子数。
- `fleet`：舰数，后面跟每艘舰长。
- `own`：`1` 表示记下了我方布阵。
- `own-occ`：我方布阵时为 100 个 `0`/`1`，按行优先，A1 在最前。没有我方布阵时为 `-`。
- `enemy-known`：只要记下了任意命中、未命中或击沉格，就是 `1`。
- `enemy-complete`：五艘敌舰标都已放下时为 `1`。
- `enemy-board`：100 个字符。`.` 未知，`m` 未命中，`h` 命中但尚未用舰标确认击沉，`s` 已被放下的舰标盖住。
- `sunk`：已放下的敌方舰标数量。
- `sunk-ship`：`序号 舰长 行 列 竖放`。行和列从 0 开始，A1 是 `0 0`。`竖放` 为 `1` 表示竖放。

败局也必须写出当时已经知道的敌方位置。不能因为 `enemy-complete` 为 `0` 就丢掉这一局。

旧版单文件 `HBA1` / `games.txt` 仍可导入。导入后每一局会拆成独立的 `.hbg` 文件。`HBA1` 只保留了完整敌方布阵，没有逐格的未命中记录。

## 算法文件

`hba_algorithm.dll` 是可替换的本地算法库。程序启动时调用：

```
int hba_algorithm_api(void);
```

当前返回 `2`。以后的程序只要这个返回值仍大于或等于它所需要的版本，就可以加载并调用同一组函数。

稳定导出：

- `bs_default_config`、`bs_clear_board`、`bs_analyze`
- `bs_ship_cells`、`bs_cells_overlap`、`bs_layout_occupancy`、`bs_layout_legal`
- `bs_enemy_history`、`bs_recommend_opening`
- `bs_games_load_dir_w`、`bs_game_save_dir_w`、`bs_games_import_hba1_w`
- `bs_game_read`、`bs_game_write`

`bs_enemy_history` 读取已保存对局中的命中、未命中和击沉格，包括败局。格子上显示的数字仍是当前这一局的命中概率；历史频率只参与搜索阶段的推荐排序。

`bs_recommend_opening` 会使用已保存的胜负，以及这些对局里已经知道的敌方位置。未知格会按该局记录补成与命中、未命中、已放下舰标一致的布局，再参与开局比较。

替换算法时，保持上述函数名和 `HBA-GAME 1` 文件格式，然后只更换 `hba_algorithm.dll`。
