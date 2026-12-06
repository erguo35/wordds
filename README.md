# WordDS 2.6 · 自然英式语音

Nintendo DS / R4 四、六级背词与离线查词程序。保留2.3.1的vi./vt.标注、错词本、内置查词和右下角署名“制作者：牛顿不会相对论”。

本次增加上屏右上角日期、时间，以及可跨重启保存的“今日已练”统计。升级步骤见UPDATE.md。

## 发音变化

- 从eSpeak的声学生成改成Piper 1.3.0神经网络合成，采用en_GB-cori-high英式女声。
- 音频从11025Hz、8位升级为22050Hz、16位PCM，不再降成旧版低精度音频。
- 语速设为模型默认的约93%，帮助辨认单独单词；输出峰值留有余量。
- 发音在构建主机生成，模型和神经网络引擎不放进DS。程序仍离线运行，语音通过NitroFS内置在同一个wordds.nds。
- 每次只读取当前词的音频到256 KiB缓冲区；整个语音库不会占满DS运行内存。
- 单词页按SELECT或点“英式发音”。音标来自同一模型的音素处理器，默认多音词读法仍可能需要校订。
- 新旧语音包格式不同，程序会拒绝混用旧格式。生成失败会报错，不会自动退回旧的机械音。

## 试听

最终构建产物另附 speech-preview.wav 和 speech-preview-words.txt，仅供电脑试听，不是程序运行必需文件。试听顺序：

congratulate → congratulation → congress → convention

真实音色、听辨效果需要用实际生成的试听和掌机扬声器确认；本地当前环境未成功安装模型依赖，尚未生成或试听这套真实声源。代码检查中的替身引擎仅验证文件处理流程，不代表实际声音效果。

## 构建流程

这次必须用 workflow/build.yml 替换仓库 .github/workflows/build.yml。新流程会建立独立Python环境并安装固定版本的Piper和ONNX Runtime，下载并校验固定版本的声源模型，生成全部词汇音频和音标，再编译NDS。

- 完整词表：四级4544词，六级6663词，合并查词6663条。
- 模型与音频缓存可用于后续构建，修改界面时不必重新合成每个词。
- 首次生成会比eSpeak更慢；日志每100词输出进度。准备任务上限设为90分钟，实际耗时取决于runner。
- 音频精度提高会使NDS文件变大。构建检查总大小、静态内存预算，以及语音是否完整封装在NDS内。
- 最终产物名称：WordDS-R4-v2.4-natural-UK。

手动构建（Ubuntu安装python3-venv、python3-numpy、python3-pil和fonts-noto-core后）：

```sh
/usr/bin/python3 -m venv --system-site-packages .venv
.venv/bin/python -m pip install -r tools/requirements-voice.txt
.venv/bin/python tools/fetch_cet6.py
.venv/bin/python tools/build_media.py
.venv/bin/python tools/prepare.py --require-full --require-media
.venv/bin/python tools/build_media.py --check
.venv/bin/python tools/stage_nitro.py
.venv/bin/python -m unittest discover -s tests -p 'test_*.py' -v
make -j2
python3 tools/check_embedded_media.py wordds.nds nitro/voice-uk.pak
```

make需要devkitPro NDS工具链。模型、构建环境和缓存目录均不应上传到源码仓库。

## 使用和存档

只需复制新wordds.nds到TF卡中运行，或在模拟器打开。保留原有wordds文件夹及.dat学习记录。保存进度仍需可写TF卡或DLDI虚拟卡；语音内置不会改变保存进度的方式。

启动页A选四级、X选六级、Y查词；主页A学习、X错词本。上下翻释义，SELECT播放，START保存，B返回。查词和播放不会修改背词记录。原来只标v.的词保留该标注，不猜测及物性。

R4启动器需支持读取自身ROM/NitroFS；具体机器兼容性仍需实测。

## 来源与验证

词库KyleBing/english-vocabulary（BSD-3-Clause）；字体Noto Sans SC / Noto Sans（OFL）及Aileron（CC0）。许可证在licenses中。

声源：rhasspy/piper-voices的en_GB-cori-high，模型卡说明为英国英语女声、LibriVox录音数据。固定版本、文件长度和校验值在tools/model-spec.json。构建输出会复制模型卡及来源记录。Piper是GPL-3.0-or-later构建依赖，未将引擎和模型链接到DS程序。

本地45项检查通过，另1项完整声源检查留给Actions。检查覆盖词库、词性、查词索引、PCM16符号与采样、较高频率信号保留、缓存损坏处理、旧格式拒绝、语音包校验及NDS封装。NDS实际编译、新模型下载/推理、模拟器和实机运行尚需新版Actions与成品验证。

## 2.5 学习与设置

首页显示“已学 / 未学”，普通学习按词库顺序选取尚未学过的词，不读取或计算下次复习日期。每个新词回答过“认识”或“不认识”后都计为本轮已学。

学习主页按SELECT进入“学习设置”：

- A：开启或关闭“穿插复习”，默认关闭，四级与六级分别保存。
- X：重新开始当前词库，需要确认；B取消，A确定。
- Y：查看存储说明。
- B：返回学习主页。

开启穿插复习后，约每学完5个新词穿插1个之前回答“不认识”的词；失败词还需隔开至少5个新词才有机会再次出现，避免立刻重复。答对后退出穿插队列，答错则保留。关闭开关时正常学习不插入这些词。队列独立于错词本：答对不会自动删掉错词本里的词。

新词全部学完后本轮结束，不会自动转成无限复习。可在错词本中手动练习，或从设置中重新开始。

重新开始仅清除当前词库本轮的已学状态、答题次数和穿插队列，保留错词本、另一词库和当前开关设置，从第一个词重背。

新存档采用WDS4，保存为wordds/cet4-v4-0.dat等双份文件，保存开关、穿插队列与学习状态。旧WDS2/WDS3进度首次读取时会转换；旧日期不再使用，原存档文件保留。没有可写存储时，这些变化仍只能在本次运行中有效。

2.5可以继续使用2.4的神经语音工作流，产物名称仍为WordDS-R4-v2.4-natural-UK，程序标题为WORDDS 2.5。本地45项Python检查和C语法解析通过；新增C回归覆盖默认关闭、开启后穿插、答对退出、答错延后、开关与队列保存、分级隔离、重置、旧档迁移与备份恢复，需要由Actions的gcc步骤实际执行。此版本尚未完成NDS编译和实机验证。

## 2.6 时钟与每日统计

所有页面上屏右上角显示 YYYY-MM-DD 和24小时制 HH:MM:SS，读取掌机或模拟器的系统时间。每秒更新时钟区域；无需联网，也不需要存储卡才能显示时钟。

首页与学习卡片中的“本次”数量改为“今日已练”。规则为：

- 按当前词库、当日不同单词数量统计；四级和六级分别记录。
- 回答“认识”或“不认识”后计入；新词、穿插复习、错词重练都算。
- 同一个词当天回答多次只计一次，查词或浏览释义不增加数量。
- 正常保存后关闭重开仍继续累计；跨过系统日期零点后从0计数。
- 手动重新开始词库不会清除今日统计。
- 日期时间仅用于显示与统计，不参与选词、穿插间隔或任何到期安排。

统计从新版首次使用开始记录；旧版未保存每日数据，不能补出升级前当天的练习数量。当前只展示当前日期，不提供历史统计页。计数跟随主机日期，时间不正确时应先在主机/模拟器中校准。

每日统计独立保存在 wordds/cet4-daily-0.dat 等双份文件中，以词条ID保存当日记录；原有WDS4学习进度和旧存档兼容逻辑保持。没有可写存储时，今日数量仍可在本次运行累计，但关闭后无法保留。

2.6继续兼容现有2.4神经语音工作流；产物名称仍为WordDS-R4-v2.4-natural-UK，运行时标题为WORDDS 2.6。升级时需完整上传源码，包含新增source/daily.c和更新后的tests/test_model.c。

本地45项Python检查和C语法解析通过。新增C回归覆盖按词去重、跨天归零、跨重启恢复、按词库分离、重置不清当日数量、损坏回退和存储恢复合并；需要在Actions的gcc步骤实际执行。此版本尚未完成NDS编译、模拟器或实机测试。
