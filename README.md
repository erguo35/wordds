# WordDS 2.3.1 · 英式音标与离线发音

供 R4 / Nintendo DS 使用的四、六级背词与英汉查词程序。内置四级4544词、六级6663词，合并查词6663条。词表、中文释义、音标和搜索索引内置在程序；语音通过NitroFS封装在同一个 wordds.nds 中，按需读取。

升级操作见 UPDATE.md。这次必须同时更新源码和 GitHub Actions 流程。

## 释义修正

- 恢复并保留源词表中的 vt.（及物）和 vi.（不及物）标注；不再统一改成 v.。
- 相同解释同时有泛称 v. 和具体 vt./vi. 时，保留具体标注；同义项同时适用 vt./vi. 时合写标签，解释只列一次。原词表只有 v. 时保留原标注，不猜测及物性。
- 同一词性下无法确认有不同语境的短解释放在同一段，不再看到分号就换行。
- 明确不同词性、不同前置语境的解释分段。屏幕宽度不足时仍会自然折行，上/下可翻页。
- 针对已报告的 congratulate、congratulation、congress、convention，增加可维护的人工分组，见 tools/sense_groups.json。
- `[C-]` 展开为“首字母大写”；普通 `[C]` 和 `[U]` 分别展开为“可数”“不可数”。

例如：

```text
congratulate
vt. 祝贺，向…道喜

congratulation
n. 祝贺，恭喜，贺词

congress
n. 代表大会
（首字母大写）国会，议会

convention
n. 习俗，惯例
公约，（换俘等）协定
会议
```

社区词表未提供可靠的语义编号，自动处理不能保证识别所有近义关系；没有明确依据时不强行拆段。其余词条保持原有中文解释，不宣称已逐词人工校订。

## 英式音标与内置发音

在背词、错词本单词和词典释义页面，按 SELECT 或点“英式发音”。查看释义之前也可播放。

- 用 eSpeak NG 的 en-gb 英式语音在构建时生成全部6663词的离线合成发音。
- 音标来自同一次语音生成，显示在单词下方；字库补充实际用到的音标字符及组合附加符号。
- 这是机器合成音，不是真人录音。音标为合成器发音的标注，未经逐词权威词典核对；多音词使用合成器默认读法。
- 运行时不联网，不在DS上运行语音合成器。每次只读取一个词的音频到128 KiB缓冲区。
- 所有语音封装在 `.nds` 内的 `nitro:/voice-uk.pak`。用户不必单独复制语音包；程序每次只读取当前单词的音频。
- 模拟器可通过ROM读取内置资源；R4启动时需要启动器支持读取自身ROM/NitroFS，具体兼容性仍需实机验证。
- 程序会检查内置语音签名。构建还会解析最终NDS的文件表，对比语音文件内容，确认完整语音已经封装。

## 按键

| 场景 | 操作 |
| --- | --- |
| 启动页选四级 / 六级 | A / X，或触屏 |
| 主页继续学习 / 错词本 | A / X |
| 启动页或主页查词 | Y |
| 启动页或主页存储说明 | SELECT |
| 单词页英式发音 | SELECT，或触屏 |
| 查词输入 | 下屏字母键盘；X退格，Y清空 |
| 结果选择 / 查看释义 | 上下 / A |
| 释义翻页 | 上 / 下 |
| 查词或错词卡片上一词 / 下一词 | L / R |
| 背词显示答案 / 认识 / 不认识 | A / A / Y |
| 背词手动加入或移出错词本 | X |
| 返回 | B |
| 手动保存学习记录 | START |

词典搜索不区分ASCII大小写，支持前缀筛选。查词和发音不修改学习记录。错词答对后仍留在错词本，需要手动移除。

## 构建

将 workflow/build.yml 的内容替换到仓库 `.github/workflows/build.yml`。新流程安装构建工具、生成完整英式语音、音标及字形，通过检查后再用 devkitARM 编译。下载最终产物 **WordDS-R4-v2.3-built-in**。

在装有 devkitPro 的环境中手动构建时，先在有 eSpeak NG、NumPy、Pillow、Noto Sans 的主机运行：

```sh
python3 tools/fetch_cet6.py
python3 tools/build_media.py
python3 tools/prepare.py --require-full --require-media
python3 tools/build_media.py --check
python3 tools/stage_nitro.py
python3 -m unittest discover -s tests -p 'test_*.py' -v
make -j2
python3 tools/check_embedded_media.py wordds.nds nitro/voice-uk.pak
```

旧流程缺少语音生成步骤会明确失败，避免发出没有音标、没有内置语音的2.3成品。语音生成需要额外时间，具体以Actions日志为准。

## 进度和许可

保留原有TF卡或虚拟卡上的 wordds/*.dat。英文词条与 WDS3 存档格式不变，可沿用原来的学习记录、四/六级独立进度和错词本。

词库来源 KyleBing/english-vocabulary，BSD-3-Clause；“完整”指该社区词表全部条目，不表示官方考试大纲逐项认证。字库使用 Noto Sans SC / Noto Sans（OFL）与 Aileron（CC0）。许可文件放在 licenses/。eSpeak NG只在构建主机运行，未将其引擎或语音数据库链接进程序。

本地检查包含全部11207条分级记录的整理稳定性、去重与分段案例、6663条查词索引、PCM符号及重采样、音频包签名/边界/截断检查和音标字形补充。完整语音生成、C测试和NDS编译由新版Actions执行；此源码包尚未经过2.3模拟器或实机测试。新增检查覆盖NDS内嵌文件表、内容一致性、缺文件和截断等错误。

2.3最终成品只需复制 wordds.nds；licenses和README用于说明。保留原有 wordds 文件夹及其中的.dat存档。程序保存进度仍需可写存储，NitroFS里的只读资源不能存储用户进度。

2.3.1在词库选择页和学习主页的上屏右下角新增12像素署名“制作者：牛顿不会相对论”，与16像素正文区分，并调整主页提示位置以避免遮挡。现有2.3内置语音构建流程可以直接沿用，最终产物名称仍为 WordDS-R4-v2.3-built-in；程序内标题更新为 WORDDS 2.3.1。
