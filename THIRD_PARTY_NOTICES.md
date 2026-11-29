# 第三方组件与许可证声明

AudioDeDRM 以 **GPL-3.0-or-later** 发布。本项目包含或链接以下第三方作品，特此声明。

| 组件 | 用途 | 许可证 | 版权 |
| --- | --- | --- | --- |
| [unlock-music](https://gitee.com/ix64/unlock-music) | KGM/VPR 解密算法、常量表、掩码数据 | MIT | Copyright © 2019-2021 MengYX |
| [Qt 6](https://www.qt.io/) | GUI 与基础库（动态链接） | LGPL-3.0 / GPL-3.0 | Copyright © The Qt Company Ltd. and contributors |

---

## 1. unlock-music（MIT）

本项目移植了 unlock-music 的 KGM、NCM、QMC 解密实现：

- `src/decrypt/kgm.ts` → `src/core/kgmdecryptor.cpp`、`src/core/kgmtables.h`
- `public/static/kgm.mask` → `resources/kgm.mask`
- `src/decrypt/ncm.ts` → `src/core/ncm/ncmdecryptor.cpp`
- `src/decrypt/qmc.ts`、`qmc_cipher.ts`、`qmc_key.ts` → `src/core/qmc/qmcdecryptor.cpp`
- `src/utils/tea.ts` → `src/core/qmc/qmcdecryptor.cpp`
- `testdata/mflac*`、`mgg_*` → `tests/fixtures/qmc/`

来源与版本信息：

- 镜像仓库：<https://gitee.com/ix64/unlock-music>
- 版本：`v1.10.0`（`package.json`）
- 提交：`1f7ac44829e575b427252dae2947b96cc7a6fa3e`（2022-01-21）
- 掩码文件 SHA-256：`bab00c803a80e1c48bf9b64ab40d12fcb37544e4e3e02faadaea73f76f498fc1`

说明：unlock-music 在 GitHub 上的主仓库已于 2022 年 11 月因 DMCA 通知下架。本项目使用的代码与数据取自上述 Gitee 镜像；该镜像中的 `LICENSE` 与 `package.json` 均声明为 MIT 许可证。MIT 许可证授予的权利不因代码托管平台上的仓库下架而失效。

MIT 许可证全文：

```text
MIT License

Copyright (c) 2019-2021 MengYX

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

---

## 2. Qt 6（LGPL-3.0 / GPL-3.0）

本项目动态链接 Qt 6 的 Core、Gui、Widgets 模块。Qt 6 以 LGPL-3.0 或 GPL-3.0 提供；
本项目的 GPL-3.0-or-later 许可与 Qt 的 GPL-3.0 条款兼容，且以动态链接方式使用 Qt，
符合 LGPL-3.0 对替换库的要求。

- 项目主页：<https://www.qt.io/>
- 源码获取：<https://download.qt.io/official_releases/qt/>
- 许可证文本：<https://www.gnu.org/licenses/lgpl-3.0.html>、<https://www.gnu.org/licenses/gpl-3.0.html>

发行二进制时请随附所用 Qt 版本的许可证文本与版权声明（可通过“帮助 → 关于 Qt”查看运行时信息）。

---

## 3. tiny-AES-c（Unlicense / public domain）

NCM 密钥解密使用 tiny-AES-c：

- 来源：<https://github.com/kokke/tiny-AES-c>
- 许可证：Unlicense，完整文本见 `third_party/tiny-aes-c/LICENSE`

---

## 4. TEA（BSD-3-Clause）

QMC v2 的腾讯 TEA 密钥派生参考 Go `golang.org/x/crypto/tea` 与 unlock-music
`src/utils/tea.ts`：

- Copyright (c) 2015 The Go Authors
- Copyright 2021 MengYX
- BSD-3-Clause，完整文本见 `third_party/tea/LICENSE`


---

## 7. qishui-decrypt-tool（MIT）

汽水音乐 CENC MP4 / PlayAuth 算法移植自：

- 来源：<https://github.com/520Qiuyu/qishui-decrypt-tool>
- 文件：`lib/cenc.js`、`lib/decode-spade.js`
- 许可证：MIT
- Copyright (c) 2026 qiuyu

```text
Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

本项目独立重写为 C++；未包含该项目的 macOS 安装包或商业音频。
