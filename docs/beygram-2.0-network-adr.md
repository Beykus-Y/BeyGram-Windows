# ADR: BeyGram Network Core Selection on Windows (Mihomo vs Citrus)

Status: **Accepted**  
Date: 2026-12-17  
Target branch: `feature/beygram-2.0-parity`

## Context

BeyGram Windows 2.0 requires an embedded network proxy subsystem matching BeyGram Android (`docs/vpn-mihomo.md`):
- Isolated local SOCKS5 proxy for Telegram traffic without requiring a system-wide VPN/TUN or modifying Windows system proxy settings.
- Support for subscription URLs, Clash/Mihomo YAML, raw proxy URIs (`vless://`, `vmess://`, `trojan://`, `ss://`, `hysteria2://`), and Base64 subscription lists.
- Node latency testing (`https://web.telegram.org/`), automatic lowest-latency server selection, automatic reconnection, port-conflict resilience, and sanitized diagnostics.

Two candidate cores were evaluated:
1. **Mihomo (`MetaCubeX/mihomo`)**
2. **Citrus (`getmikan/Citrus`)**

## Technical & Licensing Comparison

| Criterion | `MetaCubeX/mihomo` | `getmikan/Citrus` |
| --- | --- | --- |
| Latest observed release | `v1.19.35` (2026-12-12) | `v1.0.0-beta.4` (2026-12-05, pre-release) |
| Community adoption & maturity | 36,700+ GitHub stars, production-proven | 6 GitHub stars, beta fork of Mihomo |
| License | **MIT** | **GPL-3.0** + additional Section 7 trademark/notice terms (`NOTICE.md` / `TRADEMARK.md`) |
| Windows compatibility | Official `windows-amd64` / `windows-arm64` binaries + `checksums.txt` | `citrus-windows-amd64-*.zip` + `checksums.txt` |
| Android BeyGram parity | Android uses `libmihomo-android` (`Mihomo v1.19.32`) with exact `BeyGram Telegram` selector & `selected-map` YAML contract | Divergent fork branding and beta lifecycle |
| Integration boundary | Isolated child process (`mihomo.exe`) over loopback SOCKS5 + loopback external controller | Same Clash/Mihomo API surface, but beta stability risk |

## Decision

**Select `MetaCubeX/mihomo`** as the built-in network core for BeyGram Windows 2.0.

### Rationale
1. **Exact Android Parity**: Android's `vpn-mihomo.md` profile normalization, `BeyGram Telegram` selector group, `selected-map` persistence, and `getProxies` / `testDelay` APIs map 1:1 to Mihomo.
2. **Stability & Maturity**: Mihomo `v1.19.35` is stable and widely tested on Windows x64, whereas Citrus is `v1.0.0-beta.4`.
3. **Cleaner Licensing**: Mihomo is MIT-licensed (compatible with BeyGram's GPLv3+OpenSSL distribution without extra Section 7 Mikan trademark restrictions).
4. **Process Isolation**: Running `mihomo.exe` as an isolated child process attached to a Windows **Job Object** (`JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`) ensures:
   - Zero static-linking bloat or Go runtime conflicts inside `BeyGram.exe`.
   - Automatic termination of `mihomo.exe` if `BeyGram.exe` exits or crashes.
   - No modification to Windows system-wide network/VPN/TUN settings; Telegram routes through a dynamically allocated loopback SOCKS5 port (`127.0.0.1:<port>`) with per-session random credentials.

## Consequences
- `Telegram/SourceFiles/beygram/network/mihomo_profile.{h,cpp}` normalizes YAML/URI/Base64 subscriptions and enforces `allow-lan: false` and `tun.enable: false`.
- `Telegram/SourceFiles/beygram/network/mihomo_manager.{h,cpp}` manages the child process, dynamic free-port binding, Job Object lifetime, latency probes, auto-reconnect, and SHA-256 verified binary updates.
- Users can still fall back to standard Telegram MTProto/SOCKS5/HTTP proxies at any time.
