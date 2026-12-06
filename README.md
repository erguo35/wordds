# WordDS 2.4 · 自然英式语音

Nintendo DS / R4 四、六级背词与离线查词程序。保留2.3.1的vi./vt.标注、错词本、内置查词和右下角署名“制作者：牛顿不会相对论”。

本次针对电子音重、听辨不清的问题更换声源，并提高音频精度。升级步骤见UPDATE.md。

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

R4启动器需支持读取自身ROM/NitroFS；目前R4烧录卡和melonDS模拟器均可运行，无卡破解和其他模拟器未尝试过。

## 来源与验证

词库KyleBing/english-vocabulary（BSD-3-Clause）；字体Noto Sans SC / Noto Sans（OFL）及Aileron（CC0）。许可证在licenses中。

声源：rhasspy/piper-voices的en_GB-cori-high，模型卡说明为英国英语女声、LibriVox录音数据。固定版本、文件长度和校验值在tools/model-spec.json。构建输出会复制模型卡及来源记录。Piper是GPL-3.0-or-later构建依赖，未将引擎和模型链接到DS程序。

本地45项检查通过，另1项完整声源检查留给Actions。检查覆盖词库、词性、查词索引、PCM16符号与采样、较高频率信号保留、缓存损坏处理、旧格式拒绝、语音包校验及NDS封装。NDS实际编译、新模型下载/推理、模拟器和实机运行尚需新版Actions与成品验证。
