# 音频格式支持与实现说明

AudioDeDRM 目前支持酷狗、网易云音乐与 QQ 音乐三类加密容器。

## 状态总览

| 容器 | 扩展名 | 识别方式 | 状态 | 上游参考 |
| --- | --- | --- | --- | --- |
| KGM / KGMA | `.kgm` `.kgma` | 16 字节魔数 | 已实现 | unlock-music `kgm.ts`（MIT） |
| VPR | `.vpr` | 16 字节魔数 | 已实现 | unlock-music `kgm.ts`（MIT） |
| NCM | `.ncm` | 8 字节魔数 `CTENFDAM` | 已实现 | unlock-music `ncm.ts`（MIT） |
| QMC v1/v2 | `.qmc0` `.qmc3` `.qmcflac` `.qmcogg` `.mflac` `.mgg` 等 | 文件扩展名 + 尾部密钥 | 已实现 | unlock-music `qmc*.ts`、`tea.ts`（MIT / BSD-3） |
| 汽水音乐 | `.bin` 缓存、`.mp4` / `.m4a` | MP4 `enca` + `senc` | 已实现（需 PlayAuth/密钥） | qishui-decrypt-tool `lib/cenc.js`（MIT） |

## NCM（网易云音乐）

- 魔数：`43 54 45 4E 46 44 41 4D`（ASCII `CTENFDAM`）。
- 解析流程：
  1. 读取 8 字节魔数，跳过 2 字节；
  2. 读取密钥长度与密钥密文（逐字节 XOR `0x64`），AES-128-ECB 解密，跳过 17 字节前缀；
  3. 用密钥数据生成 256 字节 key box / keystream；
  4. 跳过元数据（XOR `0x63` 的 Base64/AES 数据）；
  5. 跳过 CRC、封面帧信息，解密剩余音频字节。
- 当前只输出解密后的音频流，**不写入 NCM 元数据/封面**。

## QMC（QQ 音乐 / Moo / TKM）

QMC 没有统一魔数，按扩展名识别：

| 扩展名 | 实际格式 | 版本 |
| --- | --- | --- |
| `qmc0` / `qmc3` / `bkcmp3` | MP3 | v1 |
| `qmc2` / `bkcogg` | OGG | v1 |
| `qmcflac` / `bkcflac` | FLAC | v1/v2 |
| `qmcogg` / `mgg` / `mgg0` / `mgg1` / `mggl` | OGG | v2 |
| `mflac` / `mflac0` | FLAC | v2 |
| `tkm` | M4A | v1 |

- v1：静态表 / map / RC4 流密码；文件尾部可带 base64 密钥。
- v2：`QTag` 尾部（key size + base64 key + song id），使用腾讯 TEA 派生密钥。
- 当前只输出解密后的音频流，不拉取 QQ 音乐在线元数据。

## 汽水音乐（CENC MP4）

- 汽水缓存/下载文件是标准 CENC 加密 MP4：`enca` sample entry + `senc` IV 表。
- 文件本身**不包含密钥**。必须提供 PlayAuth（`spade_a`）或 32 位 hex 密钥：
  - 界面的“汽水密钥”输入框；
  - CLI `--qishui-key <PlayAuth|32hex>`；
  - 或在音频旁放置 `<文件名>.key` / `<文件名>.playauth`（批量时每个文件一个）。
- 算法：
  1. PlayAuth → Base64 / padding / 逐字节混淆 → 32 位 hex 密钥；
  2. 按 `stsz` / `stco` / `stsc` 定位样本，按 `senc` 的 IV 做 AES-128-CTR；
  3. 将 `enca` 补丁为 `mp4a` 或 `fLaC`。
- 汽水 lossless 曲目是 FLAC-in-MP4，输出仍然是 MP4 容器（`.m4a`），可用
  `ffmpeg -i out.m4a -c copy out.flac` 转纯 FLAC。
- 当前仅支持非分片 MP4（Qishui 缓存即此结构）；分片 `moof` 会明确报错。

## 代码结构

```text
src/core/
├── container.{h,cpp}      # 容器检测（魔数 + QMC 扩展名）
├── kgmdecryptor.{h,cpp}   # KGM/VPR
├── ncm/ncmdecryptor.*     # NCM
├── qmc/
│   ├── qmcdecryptor.*     # QMC 解析、TEA、map/RC4/static
│   └── qmc_tables.h       # 静态密码表
└── qishui/qishui.*        # 汽水 CENC MP4 + PlayAuth
third_party/tiny-aes-c/    # NCM AES-128-ECB（Unlicense）
```

GUI 与 CLI 通过 `dedrm::detectContainer()` 选择对应解密器：

```text
KGM/VPR → kgm::Decryptor
NCM     → dedrm::NcmDecryptor
QMC     → dedrm::QmcDecryptor
```

## 测试

- NCM：`tests/fixtures/ncm/sample.ncm`（由 `tests/make_ncm_sample.py` 生成的合成样本，音频为 0.3 秒正弦波 MP3）。
- QMC：unlock-music 官方 `testdata/` 中的 map/RC4 密钥与密文测试向量，见 `tests/fixtures/qmc/`。
- 汽水：ffmpeg 合成的 CENC MP4 + 合成 PlayAuth；明文由上游 `lib/cenc.js` 生成参考。
- 单元测试覆盖密钥派生、stream 解密、QTag 容器、输出格式嗅探与命名。
- 不提交任何受版权保护的音乐样本。

## 限制

- NCM/QMC/汽水目前不做元数据、封面、歌词写入；
- QMC 使用文件扩展名识别，改扩展名后可能无法判断格式；
- QMC 在线元数据/歌曲 ID 未使用，离线解密不依赖网络。

## 许可证

- unlock-music：MIT，Copyright © 2019-2021 MengYX；
- tiny-AES-c：Unlicense / public domain；
- TEA 实现参考 Go `golang.org/x/crypto/tea`（BSD-3-Clause）与 unlock-music `tea.ts`；
- 汽水音乐 CENC/PlayAuth 算法来自 qishui-decrypt-tool（MIT，Copyright © 2026 qiuyu）；
- 本项目：GPL-3.0-or-later。

完整声明见 `THIRD_PARTY_NOTICES.md` 与 `third_party/`。
