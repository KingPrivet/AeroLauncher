<p align="center">
  <img src="program_info/aero_logo_banner.png" alt="Aero Launcher" width="55%">
</p>

<p align="center">
  <b>Aero Launcher</b> — лаунчер Minecraft с оформлением в стиле Frutiger Aero.<br>
  <sub>Форк <a href="https://github.com/PrismLauncher/PrismLauncher">Prism Launcher</a>, который, в свою очередь, является форком MultiMC. Не связан с Mojang и Microsoft и не одобрен ими.</sub>
</p>

---

## О проекте

Aero Launcher — это свободный лаунчер для Minecraft (Java Edition), который позволяет держать несколько установок (инстансов) Minecraft рядом, управлять версиями, модами, ресурспаками, мирами и аккаунтами. Основа — Prism Launcher 12 (GPL-3.0), плюс собственное оформление и доработки.

**Версия исходников Aero Launcher:** 1.0.1 · **Основа:** Prism Launcher 12 · **Платформы:** Windows x64, Linux x86_64 · **Лицензия:** GPL-3.0

## Чем отличается от Prism Launcher

- **Offline-аккаунты без привязки к Microsoft.** Оффлайн-ник можно добавить сразу, без обязательного входа в Microsoft-аккаунт; для запуска оффлайн-аккаунта не требуется лицензия в лаунчере.
- **Умная докачка перед offline-запуском.** Если для инстанса не хватает библиотек (например, `lwjgl-*-natives-windows`) и сеть доступна, лаунчер сам докачает недостающее и запустит игру. Если всё уже на диске — сеть не используется, запуск полностью локальный.
- **«Download All» без Microsoft-гейта.** Скачивание и обновление версии доступно при наличии любого аккаунта (в т.ч. offline).
- **Оформление Frutiger Aero.** Авторская тема `frutiger_aero`, собственные иконки и логотип, стилизованный установщик.
- **Свой установщик (NSIS)** для Windows, русская и английская локализация.

## Установка

### Windows

1. Скачай `AeroLauncher-Setup.exe` из раздела [Releases](https://github.com/KingPrivet/AeroLauncher/releases).
2. Запусти установщик — он поставит лаунчер в `%LOCALAPPDATA%\Programs\AeroLauncher`, создаст ярлыки и пункт удаления в «Приложениях».
3. Запусти **Aero Launcher** с ярлыка или из меню «Пуск».

Установка не требует прав администратора. Портативный режим: скачай архив AeroLauncher-Windows-x64-Portable-1.0.1.zip, полностью распакуй и запусти `aerolauncher.exe` из папки.

Артефакты Windows не подписаны. Встроенный обновлятор выключен до готовности
собственного совместимого канала обновлений. Если старая версия переназначила
ссылки Prism, Modrinth или CurseForge, переустанови исходное приложение или
выбери его в настройках Windows: старый установщик не сохранял прежние команды.

### Linux x86_64

В разделе Releases используй пакет строго для своего дистрибутива:

- Debian 13: `sudo apt install ./aerolauncher_1.0.1-1~debian13_amd64.deb`
- Ubuntu 26.04: `sudo apt install ./aerolauncher_1.0.1-1~ubuntu26.04_amd64.deb`
- Ubuntu 26.10: `sudo apt install ./aerolauncher_1.0.1-1~ubuntu26.10_amd64.deb`
- Arch Linux: `sudo pacman -U ./aerolauncher-1.0.1-1-x86_64.pkg.tar.zst`
- NixOS: используй flake из тега `v1.0.1` и пакет `aerolauncher` в
  `environment.systemPackages`, см. [инструкции](packaging/nixos/README.md).

Linux-пакеты используют библиотеки дистрибутива и установленную Java.
Для сборки собственного пакета см. каталог [packaging](packaging/).
Проверяй контрольные суммы из `SHA256SUMS.txt`.

### Требования

- Windows 10/11 x64 или один из перечисленных дистрибутивов Linux x86_64;
- **Java 21+** для Minecraft 1.20.5 и новее (для старых версий — Java 8/17); в Windows лаунчер может скачать подходящую Java автоматически; на Linux используй пакеты дистрибутива;
- ~1 ГБ на диске под лаунчер и библиотеки (плюс место под сами версии игры и ассеты).

## Сборка из исходников

Нужны: CMake ≥ 3.25, компилятор с C++20 (MSVC 2022 / GCC / Clang), Qt 6, vcpkg (бутстрап — `cmake/vcpkg`), Java для тестов.

```bash
git clone --recursive https://github.com/KingPrivet/AeroLauncher AeroLauncher
cd AeroLauncher

# конфигурация (пресет по умолчанию подтянет зависимости через vcpkg)
cmake --preset default

# сборка
cmake --build --preset default
```

Запуск тестов: `ctest --preset default --build-config Release --output-on-failure`.

Готовый бинарник появится в `build/` (`aerolauncher.exe`). Для установщика Windows используется NSIS-скрипт из `program_info/` (генерируется при сборке, собирается `makensis`).

## Участие

Обязательно соблюдай [правила проверки регрессий](AGENTS.md) и [порядок выпуска](packaging/release.md).

- Багрепорты и предложения — в Issues.
- Pull request'ы приветствуются: форк открыт (GPL-3.0), сохраняй копирайты и упоминание Prism Launcher.
- Стиль кода — `.clang-format` / `.clang-tidy` в корне; перед PR прогони `clang-format`.

## Лицензия и кредиты

Проект распространяется под **GNU General Public License v3.0** — см. [LICENSE](LICENSE) и [COPYING.md](COPYING.md).

Aero Launcher — форк [Prism Launcher](https://prismlauncher.org) (© Prism Launcher Contributors), ранее PolyMC (© PolyMC Contributors) и MultiMC (© MultiMC Contributors). Спасибо всем авторам и контрибьюторам этих проектов.

Minecraft — товарный знак Mojang Synergies AB / Microsoft. Aero Launcher не связан с Mojang, Microsoft, Prism Launcher или PolyMC.

---

<details>
<summary><b>English summary</b></summary>

**Aero Launcher** is a Frutiger Aero–themed fork of Prism Launcher 12 for Minecraft: Java Edition (GPL-3.0), targeting Windows x64 and native Linux x86_64 packaging (Debian 13, Ubuntu 26.04/26.10, Arch and NixOS). Differences from Prism: offline accounts can be added and launched without a Microsoft account, missing libraries (e.g. LWJGL natives) are downloaded automatically before an offline launch when a network is available (fully local when everything is already present), "Download All" works with any account, custom `frutiger_aero` theme and NSIS installer. Build with `cmake --preset default && cmake --build --preset default`. Not affiliated with Mojang, Microsoft, Prism Launcher or PolyMC.

</details>
