# alxp kernel for the Xiaomi Pad 8 Pro (piano)

| | |
| --- | --- |
| Linux | 6.6 (android15-6.6 GKI) |
| Base | Xiaomi Pad 8 history, replayed on piano |
| Build | [auto](https://github.com/xiaomi-pad-8-pro-development/auto) |
| Output | [prebuilts](https://github.com/xiaomi-pad-8-pro-development/android_device_xiaomi_piano-kernel) |

| Config | |
| --- | --- |
| `piano_defconfig` | Plain |
| `piano_sukisu.config` | + SukiSU Nova, SUSFS, NoMount |

Use `SUKISU=1` with the auto build script to generate prebuilts for `6.6-sukisu`. Both variants use the `6.6` source branch.

The rooted build refreshes three Git submodules before configuration. The plain build works without them.

| Dependency | Upstream branch |
| --- | --- |
| [SukiSU Nova](https://github.com/SukiSU-Nova/SukiSU-Nova/tree/builtin) | `builtin` |
| [NoMount](https://github.com/maxsteeel/nomount/tree/master) | `master` |
| [SUSFS](https://gitlab.com/simonpunk/susfs4ksu/-/tree/gki-android15-6.6) | `gki-android15-6.6` |

For a manual rooted build, run `python3 root-deps/prepare.py` before configuration, then build the `headers` target before the image with the same output directory. Use `--pinned` for the recorded gitlinks. The first run needs network access to initialize missing submodules.

Piano patches in `root-deps/piano/` apply to generated sources in `.piano-root/current/`. The 6.6 SUSFS changes in the main tree retain the piano input filter. Preparation checks that the upstream patch matches those changes. KPM and SukiSU ADB root remain disabled. The manager APK is bundled separately by auto.

| Branch | What |
| --- | --- |
| `6.6` | 6.6 kernel, used by the 6.6 builds |
| `6.12` | 6.12 kernel, a full Qualcomm KP 5.0 source tree, used by the 6.12 builds |

Android Common Kernel contribution rules: [README.ACK.md](README.ACK.md)
