# Ran Language Support for VS Code (`.rn` / `.rh` / `.rnc`)

Официальное расширение VS Code (а также Cursor / VSCodium) для языка программирования **Ran (`ranlang`)**.

## Возможности

- **Подсветка синтаксиса TextMate** (`syntaxes/ran.tmLanguage.json`) для файлов `.rn`, заголовков `.rh` и дополнений `.rnc`:
  - ключевые слова управления (`if`, `else`, `while`, `for`, `break`, `continue`, `return`, `match`, `defer`, `spawn`), объявления (`fn`, `let`, `mut`, `struct`, `enum`), импорты (`import`, `imp`, `from`), FFI (`unsafe extern "C"`, `*const u8`);
  - примитивные (`i64`, `int`, `f64`, `bool`, `str`, `u8`) и пользовательские типы (`struct`, `enum`, пути `Enum::Variant`);
  - встроенные функции стандартной библиотеки (`fs`, `json`, `math`, `time`), ручной памяти (`alloc_array`, `array_len`, `free`), UI/2D/3D/медиа (`print`, `game`, `label`, `button`, `tick`, `pixel`, `pixel_rect`, `scene3d`, `camera3d`, `box3d`, `Joystick`, `play_sound`, `play_music`, `tree_*`, `snow_*`);
  - литералы (`0x...`, `f64` с экспонентой, строки с проверкой валидных и невалидных escape-последовательностей), комментарии `//` и `///` с тегами `TODO`/`FIXME`/`NOTE`.
- **Удобное редактирование** (`language-configuration.json`):
  - переключение комментариев `//` (`Ctrl+/`), автозакрытие скобок и кавычек, цветные пары скобок, автоотступы и сворачивание блоков (`#region` / `#endregion`).
- **25+ готовых сниппетов** (`snippets/ran.code-snippets`):
  - `main`, `fn`, `fnr`, `let`, `letm`, `struct`, `enum`, `enump`, `match`, `matche`, `defer`, `deferb`, `alloc`, `for`, `while`, `if`, `ifelse`, `imp`, `extern`, `spawn`, `scene3d`, `pixel`, `button`, `joystick`, `game`, `box2d`.
- **Фирменная цветовая тема «Ran Deep Sea»** (`themes/ran-sea-color-theme.json`, опционально через `Preferences: Color Theme`).

---

## Установка

### Способ 1 — собрать и установить `.vsix` (без `npm` и `vsce`)

Из корня репозитория `ranlang`:

```sh
python3 editors/vscode/scripts/package-vsix.py
```

Скрипт создаст файл `editors/vscode/ran-lang-1.0.0.vsix`. Установите его одной командой:

```sh
code --install-extension editors/vscode/ran-lang-1.0.0.vsix
```

Или через интерфейс VS Code: **Extensions (`Ctrl+Shift+X`) → `...` → Install from VSIX...**

### Способ 2 — установка напрямую копированием папки (Linux / macOS / Windows)

Скопируйте `editors/vscode` в каталог локальных расширений VS Code и перезапустите редактор:

- **Linux / macOS:**
  ```sh
  cp -r editors/vscode ~/.vscode/extensions/ehekufa.ran-lang-1.0.0
  ```
- **Windows (PowerShell):**
  ```powershell
  Copy-Item -Recurse editors/vscode "$env:USERPROFILE\.vscode\extensions\ehekufa.ran-lang-1.0.0"
  ```

### Способ 3 — запуск в режиме разработки

Откройте папку `editors/vscode` в VS Code и нажмите **`F5`** (Extension Development Host).

---

## Проверка грамматики и сниппетов

```sh
python3 editors/vscode/scripts/verify-grammar.py
```

Скрипт проверяет все JSON-манифесты, компилирует все регулярные выражения грамматики, валидирует сниппеты и прогоняет токенизацию по всем реальным `.rn`, `.rh` и `.rnc` файлам репозитория.
