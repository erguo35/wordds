# 从2.1升级至2.2

这个包是源码更新包，尚不是可打开的 `.nds`。完整英式音标和语音会由GitHub构建流程生成。

## 1. 覆盖源码

解压后打开 WordDS-v22 文件夹，把里面的 source、include、tools、tests、wordds、licenses、Makefile、README.md 等上传到原仓库根目录，覆盖同名文件。不要把外层 WordDS-v22 文件夹整个上传为仓库中的子文件夹。

## 2. 必须更新Actions流程

仓库里打开 `.github/workflows/build.yml`，点编辑，用本包 **workflow/build.yml** 的全部内容替换，然后提交。这两个路径不同：workflow 文件夹只是方便在Windows中找到新流程，真正生效的是 `.github/workflows/build.yml`。

也可将本包 .github 文件夹完整上传；Windows隐藏文件未被选中时，请采用上面的编辑替换方式。

新流程会安装 eSpeak NG，生成 en-gb 英式语音、对应音标、补齐音标字形，并运行检查。旧流程不具备这些步骤，不能继续沿用。

## 3. 下载这次新构建的成品

Actions → Build WordDS → Run workflow → main。源码和流程都提交后新开一次运行；不要对旧提交点击 Re-run jobs。

等待 prepare 和 build 两个任务都显示绿色，进入这次运行最下面的 Artifacts，下载 **WordDS-R4-v2.2-UK**，不要下载中间文件 prepared-cet6。

如果看到红叉，展开失败步骤查看第一条实际错误，不要继续使用旧的下载文件。

## 4. 模拟器

先关闭melonDS，以免它退出时覆盖文件夹同步的内容。

1. 将新成品的 wordds.nds 解压到一个新文件夹，避免误开旧文件。
2. 将成品 wordds 文件夹里的文件合并复制到你当前用于“Sync SD to folder”的目录下的 wordds 子文件夹中。
3. 保留该目录里现有的 cet4-0.dat、cet4-1.dat、cet6-0.dat、cet6-1.dat 等存档文件。
4. DLDI保持启用、虚拟卡可写，重新启动melonDS，明确打开新解压的 wordds.nds。
5. 启动页确认标题为 WORDDS 2.2。进入任意单词，下面应有音标，按 SELECT 测试发音。

如果提示“请复制配套的英式语音包”，检查同步目录下是否为 wordds/voice-uk.pak，不要多套一层 WordDS-v22 或 release 文件夹。如果提示“语音包版本不匹配”，从同一次构建同时取出程序和语音包。

只将语音包放到Windows中 `.nds` 旁边，不会自动让DS程序读到它；它必须进入DLDI虚拟卡对应的目录。

## 5. R4实机

退出程序、关闭主机后，用读卡器把新 wordds.nds 复制到TF卡任意常用启动目录，把成品 wordds 文件夹合并复制到TF卡根目录。保留原来的 `.dat` 学习记录。

TF卡根目录需要有 wordds 文件夹，其内应有 voice-uk.pak。程序和语音包取自同一次Actions构建。进入R4菜单选择新的 wordds.nds，确认显示2.2后测试音标和 SELECT 发音。

当前语音为离线英式机器合成音；音标按合成器读法生成。读音质量、多音词读法仍可根据实际使用反馈改进。
