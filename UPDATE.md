# WordDS 2.3：语音内置版

本包为源码更新，需GitHub Actions生成语音并编译后使用。

1. 解压，打开 WordDS-v23 文件夹，将其中内容上传覆盖到原仓库根目录。包含此前 u32 命名冲突修复。
2. 用本包 workflow/build.yml 的全部内容替换仓库 .github/workflows/build.yml。该步骤必须完成，新流程会封装并核验内置语音。
3. 提交后打开最新自动构建；若没有自动运行，从 Actions -> Build WordDS -> Run workflow -> main 新开一次。
4. prepare 与 build 都成功后，下载最终产物 WordDS-R4-v2.3-built-in。
5. 解压后只需复制新的 wordds.nds，在模拟器中打开，或放到R4的TF卡中启动。标题应显示 WORDDS 2.3，按SELECT测试发音。

不再需要单独复制 voice-uk.pak，也不再需要把外置语音放入模拟器同步目录。原来已有的 wordds 文件夹及 .dat 进度请保留，学习进度与错词本继续沿用。

保存进度仍需DLDI/可写TF卡或模拟器虚拟卡。内置语音与保存进度相互独立；资源内置不会让只读NDS文件变成可写存档。

文件体积会包含全部语音；运行时每次只加载当前单词音频，不会将整套语音加载进DS内存。英式合成音及音标的来源、范围与2.2相同。

R4启动器需要支持读取程序自身ROM/NitroFS；如果无法挂载，会显示“内置语音挂载失败”。模拟器和实机兼容性尚需这次新构建验证。

source、include、tools、tests、wordds、licenses、Makefile等均放在仓库根目录，不要把外层 WordDS-v23 文件夹作为子文件夹上传。
