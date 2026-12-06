# 4Throne+

Форк настольного прокси-клиента [Throne](https://github.com/throneproj/Throne), основанный на версии 1.4.6.

- **Группы → Автоподключение к лучшему серверу.** Добавьте серверы или подписку, откройте нужную группу и выберите эту команду. Клиент проверит соединения через прокси, выберет доступный сервер по задержке и переключится при сбое. Допустимая разница задержек у нового автопрофиля — 50 мс. Профиль появится в списке группы, где его можно отредактировать. Для резервирования по приоритету откройте параметры автопрофиля и настройте порядок групп.
- **Программа → Новый профиль Hysteria.** По умолчанию открывается редактор Hysteria2. Для готовой ссылки используйте вставку из буфера обмена. Поддерживаются `hysteria://`, `hysteria2://`, `hy2://`, списки портов и ссылки Hysteria2 Realm.
- **Утилиты → zapret / zapret2** (Windows). Распакуйте [официальный комплект для Windows](https://github.com/bol-van/zapret-win-bundle), выберите `winws.exe` или `winws2.exe` и укажите аргументы своей стратегии. Если требуется, перезапустите 4Throne+ с правами администратора. Затем откройте панель и нажмите «Запустить». Пути и аргументы сохраняются отдельно для двух движков. Запущенный из приложения процесс можно остановить в панели, и он завершается при выходе из 4Throne+. Компоненты zapret поставляются отдельно.
- **Программа → Проверить обновления 4Throne+.** Обновляет форк из [его релизов](https://github.com/4geg/4ThronePlus/releases). Соседняя команда предлагает официальный Throne, который устанавливается поверх 4Throne+ после подтверждения. Для обычной установки поверх приложения нужен штатный `updater` из переносимого архива Throne. В пакетных установках окно обновления может вести на страницу релиза.

Система сборки, ядро и формат файлов установки унаследованы от Throne. Сборка GitHub Actions использует имя текущего репозитория для канала обновлений. Его можно задать при локальной сборке через `-DTHRONE_FORK_REPOSITORY=владелец/репозиторий`. В `INPUT_VERSION` передаётся версия форка.

## Исходный проект Throne

<div align="center">

<img src="res/public/Throne.png" width="128" alt="Throne logo">

### Throne

**Cross-platform Qt desktop proxy client, powered by [sing-box](https://github.com/SagerNet/sing-box)**

[![Release](https://img.shields.io/github/v/release/throneproj/Throne?style=flat-square&label=release&color=2F80ED)](https://github.com/throneproj/Throne/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/throneproj/Throne/total?style=flat-square&logo=github&label=downloads)](https://github.com/throneproj/Throne/releases)
[![Stars](https://img.shields.io/github/stars/throneproj/Throne?style=flat-square&logo=github&label=stars)](https://github.com/throneproj/Throne/stargazers)
[![License](https://img.shields.io/github/license/throneproj/Throne?style=flat-square&color=6E7781)](LICENSE)
[![Telegram](https://img.shields.io/badge/Telegram-@ThroneProj-26A5E4?style=flat-square&logo=telegram&logoColor=white)](https://t.me/ThroneProj)
[![Sponsor](https://img.shields.io/badge/Sponsor-Throne-EA4AAA?style=flat-square&logo=githubsponsors&logoColor=white)](#supporting-throne)

</div>

Throne manages proxy profiles and subscriptions, routes traffic with rule-based routing profiles, and works either as a system proxy or in Tun mode. It also runs headless, as a service or in a container, controlled with [thronectl](https://github.com/throneproj/Throne-api): see [Headless Throne](https://throneproj.github.io/headless/).

<p align="center">
  <img width="820" alt="Throne main window" src="https://github.com/user-attachments/assets/af4a8e32-7e55-430c-9402-ec2d665cf71a" />
</p>

## Installation

Portable ZIPs and installers for every platform are on [GitHub Releases](https://github.com/throneproj/Throne/releases). The [installation guide](https://throneproj.github.io/get_started/installation/) covers the rest, including the Linux install script, the APT and RPM repositories, the AUR and the other package managers.

### macOS
Apple platforms have a very strict security policy and since Throne does not have a signed certificate, you will have to remove the quarantine using `xattr -d com.apple.quarantine /path/to/throne.app`. Move `Throne.app` to `/Applications` before the first launch — the built-in privilege escalation opens `Terminal` to make the core setuid-root, and that step can fail while the app is still inside `~/Downloads`.

The Homebrew cask (macOS 14.4 or newer, Apple Silicon and Intel) does both for you; update with `brew upgrade --cask throne`.
```bash
brew install --cask throneproj/tap/throne
```

## Supported protocols

- SOCKS
- HTTP(S)
- Shadowsocks
- Trojan
- VMess
- VLESS
- TUIC
- Hysteria
- Hysteria2
- AnyTLS
- Mieru
- Snell
- NaïveProxy
- TrustTunnel
- ShadowTLS
- WireGuard
- AmneziaWG
- MASQUE
- SSH
- DNSTT / VayDNS
- MasterDNS
- Xray VLESS (XHTTP/XDRIVE)
- OpenVPN/OpenConnect
- Custom Outbound (Both sing-box and Xray)
- Custom Config (Both sing-box and Xray)
- Chaining outbounds
- Extra Core

## Subscription Formats

Various formats are supported, including share links, various JSON representation of sing-box configs, and v2rayN link format as well as limited support for Shadowsocks and Clash formats.

Deep links are also supported, read the [documentation](https://throneproj.github.io/advanced/deeplinks/) for more information.

## Supporting Throne

If Throne is useful to you, you can support its development through [GitHub Sponsors](https://github.com/sponsors/Mahdi-zarei) or with a crypto donation to one of these addresses:

| Coin | Network | Address |
|:--|:--|:--|
| **USDT** · **TRX** | TRON (TRC20) | `THR2gbWMaTZh8ACk3VYAAyNRVffvdTRikj` |
| **USDT** · **USDC** | BNB Smart Chain (BEP20) · Ethereum (ERC20) | `0x7c2dF1867f5AaEE807a835fB3c55E4de4507888A` |
| **XMR** | Monero | `4AYwwN8qMQCSUb3XfwzfrLNPMHfDme6U7CmNtQY4idCF8GtHHLG68VA3iZK867ypuKFr8J7CjXiJ96eFUA2T6aLVRUbgY3A` |

## Credits

- [SagerNet/sing-box](https://github.com/SagerNet/sing-box)
- [XTLS/Xray-core](https://github.com/xtls/xray-core)
- [Qv2ray](https://github.com/Qv2ray/Qv2ray)
- [Qt](https://www.qt.io/)
- [simple-protobuf](https://github.com/tonda-kriz/simple-protobuf)
- [fkYAML](https://github.com/fktn-k/fkYAML)
- [quirc](https://github.com/dlbeer/quirc)
- [srombauts/sqlitecpp](https://github.com/srombauts/sqlitecpp)
- Service logos: [Simple Icons](https://github.com/simple-icons/simple-icons), [theSVG](https://github.com/glincker/thesvg) and [selfh.st/icons](https://github.com/selfhst/icons) (CC BY 4.0)
