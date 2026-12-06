# WordDS 2.4 更新

本次更换为Piper英式神经网络女声，并升级22050Hz/16位音频。此文件夹为源码更新包，尚不是可运行成品。

1. 解压后进入WordDS-v24文件夹，将内部文件上传覆盖到原仓库根目录，不要把外层文件夹整体上传为子目录。
2. 必须用本包workflow/build.yml的全部内容替换仓库.github/workflows/build.yml。旧流程没有Piper依赖，无法构建此版本。
3. 提交后进入最新自动运行，或Actions -> Build WordDS -> Run workflow -> main。不要对包含旧源码的提交点Re-run。
4. 新流程首先显示Install neural UK speech and IPA tools；随后Generate natural British speech and matching IPA。首轮较慢，每100词会报告进度，缓存会帮助后续运行。
5. 两个任务都成功后下载最终WordDS-R4-v2.4-natural-UK。
6. 可先用电脑播放speech-preview.wav，依次试听congratulate、congratulation、congress、convention。它不是程序运行必需文件。
7. 将新wordds.nds复制到TF卡或用模拟器打开，确认标题WORDDS 2.4。原来的wordds文件夹和.dat进度请保留。

仍只需一个NDS程序即可读取内置语音，不需要复制外置语音包。词库vi./vt.标注、错词本和右下角署名继续保留。

文件体积会增大，第一次声源生成可能明显更久。当前环境没有完成真实模型推理和试听，实际音色与实机表现需用本次成品确认；若下载或生成失败，请展开第一条错误日志，流程不会静默退回旧电子音。
