# AudioDeDRM for Android

AudioDeDRM 的 Android 移植，基于 Qt 6 Widgets，复用桌面版的 KGM / NCM / QMC /
汽水音乐解密核心。

## 功能

- 酷狗 KGM / KGMA / VPR
- 网易云 NCM
- QQ 音乐 QMC（v1/v2）
- 汽水音乐 CENC MP4（需要 PlayAuth 或 32 位 hex 密钥）
- Android Storage Access Framework 选择文件
- 解密结果保存到公共目录 `/sdcard/Download/addrm/`（自动创建）

## 安装

从 [Releases](https://github.com/suzukamura/AudioDeDRM-Android/releases/tag/v0.1.2)
下载 arm64 APK（最低 Android 6.0）：

```text
AudioDeDRM-Android-0.1.2-arm64.apk
```

允许“安装未知来源应用”后安装。

## 使用

1. 点击“选择文件”，通过系统文件选择器选任意文件（可多选，不加扩展名过滤）；
2. 汽水音乐在“汽水密钥”填入 PlayAuth 或 32 位 hex；
3. 点击“开始解锁”；
4. 完成后在 `/sdcard/Download/addrm/` 找到文件，也可点击“分享结果”。

Android 的 SAF 会把文件复制到应用缓存再解密。Android 10+ 通过 MediaStore 写入
`Download/addrm/`，不需要“所有文件访问”权限；Android 6–9 首次运行会请求存储权限。
应用内仍保留一份临时副本用于“分享结果”。

## 构建

本地需要：

- JDK 17
- Android SDK（platform 35、build-tools 35、NDK 26.1）
- Qt 6.11 for Android（arm64_v8a）与桌面 host Qt
- CMake 3.21+、Ninja

GitHub Actions 会构建 arm64 debug APK，见 `.github/workflows/android.yml`。

手动命令示例：

```bash
export QT_HOST=$HOME/Qt/6.7.3/gcc_64
export QT_ANDROID=$HOME/Qt/6.7.3/android_arm64_v8a
cmake -S . -B build -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$QT_ANDROID/lib/cmake/Qt6/qt.toolchain.cmake" \
  -DQT_HOST_PATH="$QT_HOST" \
  -DANDROID_SDK_ROOT="$ANDROID_SDK_ROOT" \
  -DANDROID_NDK_ROOT="$ANDROID_NDK_ROOT" \
  -DANDROID_ABI=arm64-v8a
cmake --build build --target apk --parallel
```

## 限制

- 仅 arm64-v8a APK；未签名（debug）版本需要允许未知来源；
- 汽水音乐需要每首曲目的 PlayAuth/密钥，文件本身不带 key；
- Android 10+ 使用 MediaStore 写公共 Download；Android 6–9 需要存储权限；
- 不支持桌面版的文件夹批量扫描/输出目录选择。

## 许可证

GPL-3.0-or-later。KGM/NCM/QMC/汽水算法与第三方组件声明见
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
