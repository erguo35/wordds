# WordDS 六级背单词 · 源码初稿

**当前包不含可运行的 `.nds`。** 已写好 NDS 程序源码、字库、120词示例、六级词库导入工具和构建配置；尚未完成 NDS 编译、模拟器或 R4 实机验证。不要把这个源码包直接当作游戏放入烧录卡。

## 设计的功能

- 上屏显示英文单词，下屏先回忆，再展开中文释义。
- 按键和触屏均可操作，长释义分页显示。
- 答对后安排在1、2、4、7、15、30、60天后复习；答错后60秒到期。优先复习到期词，再学新词。这是简单间隔规则，不是经过个性化拟合的记忆算法。
- 错词模式可立即重练尚未答对的错词；答对后退出错词队列，历史错误次数仍保留。
- 每次评分后自动保存。交替写两份带校验的存档，启动时优先读取最新有效的一份。
- 更换词库顺序时按英文词条保留进度；移除的词在下次保存后不再保留。
- 按 NDS 模式设计，目标为 R4 启动的 DS / DS Lite / DSi。兼容性需要实测。
- 这版没有发音、拼写输入、例句和联网功能。

## 当前词库

包内 `wordds/words.tsv` **只有120条学习示例，不是完整六级词库**。示例释义为简写，方便先验证流程。

`tools/fetch_cet6.py` 可以下载社区项目 [KyleBing/english-vocabulary](https://github.com/KyleBing/english-vocabulary) 的六级词表，验证后替换本地示例，并保留其 BSD-3-Clause 许可。网络失败时不会覆盖现有词库。该社区词库不代表官方完整性认证。

在有 Python 3 的电脑上，从项目目录执行：

```sh
python tools/fetch_cet6.py
python tools/prepare.py
```

默认固定打乱顺序；加 `--alphabetical` 可按字母排列。更换外置词库本身不需要重新编译，更新内置备用词库才需要编译。

## 生成 `.nds` 的两种方法

### 方法一：电脑本地编译

1. 从 [devkitPro 官方安装器](https://github.com/devkitPro/installer/releases) 安装开发工具，选择 NDS 开发组件（devkitARM、libnds、libfat、默认 ARM7 和 NDS 工具）。
2. 把此项目解压到没有空格、没有中文的目录，例如 `D:/nds/wordds`。
3. 打开 devkitPro 的 MSYS 终端，进入项目目录并执行：

```sh
cd /d/nds/wordds
make -j2
```

项目已包含生成后的字库和备用词库，本地编译示例版不需要 Pillow 或额外下载字体。成功后项目根目录会出现 `wordds.nds`。

### 方法二：GitHub Actions 在线构建

1. 在你自己的 GitHub 仓库中上传解压后的**整个项目内容**，包括 `.github/workflows/build.yml`。仓库根目录应直接包含 Makefile，而不是再套一层文件夹。
2. 打开仓库 Actions，选择 `Build WordDS`，点击 `Run workflow`。
3. 流程会运行数据检查和 C 逻辑测试、下载社区六级词库，再使用 devkitPro 的开发镜像编译。
4. 只有流程全部成功后，下载输出的 `WordDS-R4` 附件。若失败，请保留错误日志，不能据此认为 `.nds` 已经生成。

**在线流程尚未实际执行验证。** 此聊天没有创建仓库或上传代码。

## 编译成功后放入 R4

1. 将 `wordds.nds` 放在 TF 卡中方便找到的位置。
2. 将项目里的 `wordds` 文件夹放到 **TF 卡根目录**。其直接子文件应是 `words.tsv`，不是嵌套的 `wordds/wordds/words.tsv`。
3. 许可证随包保留。
4. 在 R4 菜单中启动 `wordds.nds`。

程序预期从 `/wordds/words.tsv` 读词库，在同一个目录自动生成 `progress0.dat` 与 `progress1.dat`。如果卡文件系统或 DLDI 初始化失败，会显示“存储不可用”，并使用内置120词示例；本次无法保存。

启动后先在一个词上选择“认识”，关机重开，确认次数被保留，再开始正式学习。复习时间使用主机日期，请先校准 DSi 的日期和时间。保存时不要立刻断电；界面重新显示后再关机。

## 操作

| 场景 | 按键 | 触屏 |
| --- | --- | --- |
| 菜单继续学习 | A | 点击继续学习 |
| 菜单错词重练 | X | 点击错词重练 |
| 查看释义 | A | 点击查看释义 |
| 认识 | A | 右下按钮 |
| 不认识 | Y | 左下按钮 |
| 释义翻页 | 上 / 下 | 使用方向键 |
| 返回菜单 | B | 完成页也有返回按钮 |
| 手动保存 | START | 菜单保存按钮 |

## 自定义词库

使用 UTF-8 文本，一行一词，英文与中文之间用一个真正的 Tab：

```text
abandon	v. 放弃；抛弃
coherent	adj. 连贯的；条理清楚的
```

- 最多8000词，整个文件不超过1 MiB。
- 英文最长63个可显示 ASCII 字符，释义最多2047个 UTF-8 字节。
- 支持常用简体、繁体汉字、常见西文和标点；罕见扩展汉字、表情符号用问号代替。
- 不重复同一英文词条；以 `#` 开头的行是注释。
- 建议修改前备份两个进度文件；英文词条拼写改变会被视为新词。
- 校验命令：`python tools/prepare.py --deck wordds/words.tsv`。

## 验证状态

已在交付环境运行：8项 Python 数据工具测试，包括格式校验、重复词处理、UTF-8、长度限制、转义和字库覆盖；Python 脚本语法检查。

尚未运行：C 测试、NDS 编译、模拟器启动、触屏校准、R4 文件读写、合盖和续学测试。`tests/test_model.c` 已覆盖评分间隔、错词筛选、UTF-8、存档恢复和词库重排，可在有 GCC 的环境执行：

```sh
gcc -std=c11 -D_DEFAULT_SOURCE -Wall -Wextra -Iinclude tests/test_model.c source/demo_data.c -o wordds-test
./wordds-test
```

中文点阵由 Noto Sans SC 派生，采用 SIL OFL 1.1。字库源与许可放在 `source/font_data.c` 和 `licenses/`。重新生成时需要 Pillow 和获许可的 Noto Sans SC 字体：

```sh
python tools/prepare.py --font /path/to/NotoSansSC-VF.ttf
```
