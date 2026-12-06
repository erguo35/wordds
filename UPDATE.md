# WordDS 2.0 更新步骤

本包用于更新你已能运行的 WordDS 仓库。沿用原来的 GitHub Actions 配置，不需要重新创建 `.github/workflows/build.yml`。

1. 解压此包，打开里面的 `WordDS-v2` 文件夹。
2. 在 GitHub 仓库首页点击 Add file → Upload files。
3. 把 `WordDS-v2` **里面的全部文件和文件夹**拖入上传区域，提交更改。仓库最外层直接是 Makefile、source、tools 等，不要多套一层目录。
4. 打开 Actions → Build WordDS → Run workflow。
5. 等待这次运行的 prepare 和 build 两项都绿色通过，下载新的 WordDS-R4 附件，解压后用里面的 wordds.nds 替换旧版。

新版完整词库直接在 `.nds` 内，不需要另外手动复制词表。运行时会自动创建 `/wordds` 文件夹保存进度。原来的 `progress0.dat`、`progress1.dat` 请保留；首次进入六级时会尝试读取旧版有效进度，不删除原文件。

本包的 `words.tsv` 和 `demo_data.c` 是供自动测试用的120词样本。**正式构建先从社区源完整下载、合并两套词库，再嵌入 `.nds`；Makefile 会拒绝将这些测试样本编译成发布程序。** 因此需要重新运行 Actions，旧版 `.nds` 不会自行升级。

## 在 melonDS 1.1 中启用保存

1. 先停止正在运行的程序。
2. 打开 Config → Emu settings → DLDI。
3. 启用 Enable DLDI（用于 homebrew），创建或选择一个可写的 SD 卡镜像。
4. 取消只读 Read-only，启用 Sync SD to folder，选择一个专门用于 WordDS 的本地文件夹，例如 `D:/WordDS-SD`。
5. 保存设置并重新打开 wordds.nds。新版主页的“存储说明”也提供检测入口。
6. 练习一个词，按 START 保存。退出并正常关闭模拟器后，再打开相同 ROM、使用相同 SD 镜像/同步文件夹，检查记录是否保留。

同步目录是模拟卡的根目录；程序保存的数据在它里面的 wordds 子目录。仅把文件放在 `.nds` 旁边不会自动启用虚拟存储。不要把“模拟器即时存档”当作 WordDS 自己的进度保存。

## R4 实机

把新的 wordds.nds 放到 TF 卡里，保留原 wordds 文件夹。若仍提示没有存储，才需要进一步检查 R4 的 DLDI 兼容性和卡的读写状态。新版仅在有可写存储时才能跨关机保存；没有存储时四级、六级仍能学，切换词库也不会清空本次会话进度。
