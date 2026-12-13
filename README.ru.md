# Ran / Singularity

[English](README.md) · [Скачать (Releases)](https://github.com/ehekufa/ranlang/releases) · [Подготовка релиза и быстрый старт](docs/release.md)

**Singularity — основной компилятор Ran.** Лексер, проверка типов и генерация C11 написаны на Ran. Для сборки из чистого checkout достаточны Bash и системный C11-компилятор; Cargo, Rust, C++ и VM не нужны.

```sh
./singularity bootstrap
./singularity run examples/hello.rn
./singularity check examples/arena_project
./singularity build examples/ffi_linked.rn --c-source tests/ffi_test_library.c -o ffi-demo
```

На Windows используйте Git Bash и MinGW GCC. Первый запуск собирает проверяемый C11-снимок компилятора и устанавливает переносимый SDK в `build/singularity-sdk`. После установки `check` не требует C-компилятора, а `emit-c` вызывает его только для выполнения сборщика Amber или проверки `fuse`. `build` и `run` вызывают `CC`: он компилирует и сгенерированный код, и `.c`, указанные через `--c-source`. C-библиотеки можно подключать без переписывания. [Команды и ограничения](docs/singularity.md) · [Самосборка](docs/bootstrap.md) · [Политика платформ: C_OS/Alpine, Linux i686 и Windows 10](docs/platform-support.md).

[Библиотеки SDK](docs/stdlib.md) подключаются без копирования файлов и установки
пакетов: `import "std:vec2";`. Попробуйте `./singularity run examples/sdk_std.rn`.

## Библиотеки Python и Lua

В SDK Singularity входят две опциональные библиотеки для скриптов:

- [**rnython**](addons/rnython/) запускает Python-скрипты в отдельном процессе
  на POSIX через установленный `python3` или выбранный интерпретатор.
- [**Rnua**](addons/rnua/) выполняет Lua-код из файла или строки внутри
  программы Ran через LuaJIT 2.1.

При настольной сборке включите их флагами `--with-python` и
`--with-luajit <заголовки> <библиотека>`. [Подключение и примеры](docs/bridges.md).
Интерпретаторы не входят в
Singularity и не нужны обычным программам Ran. Обе библиотеки проверяются
на Linux в GitHub Actions.

## Буферы без `free`

`let mut data = buffer(4);` создаёт локальный буфер из четырёх `i64`.
Компилятор освобождает его при выходе из блока, без сборщика мусора и
без подсчёта ссылок. Параметр `data: buffer` даёт функции доступ только
на чтение. Обычные массивы `[i64]` не изменились.

```sh
./singularity run examples/owned_buffer.rn --check-leaks
```

[Модель памяти и ограничения](docs/memory-model.md#local-owned-buffers-automatic-cleanup-no-reference-count).

## «It’s Time!» — Amber и «Пломба»

Если значения уже известны, запиши их прямо в таблицу. Ran сам выведет тип,
а `for value in table` переберёт значения без счётчика и индексов.

```ran
amber table = [21, 42];

fn main() {
    for value in table {
        print(value);
    }
}
```

Пример печатает `21` и `42`: `./singularity run examples/amber_quick.rn`.
Сборщики и **«Пломба»** (`fuse`) нужны только там, где данные надо вычислить
или проверить при сборке. [Документация Amber](docs/amber.md).

## Дополнения `.rnc`

Подключайте небольшие [библиотеки `.rnc`](docs/rnc.md) через `import`. Они
могут объявлять классы-значения и методы вроде `Vec2::new(3, 4)`. Singularity
превращает их в структуры и функции C11, без C++-рантайма и скрытых аллокаций
для классов.

```sh
./singularity run examples/rnc_project # 25
```

## Cloudline — два платформера в одной игре

В корневом [`main.rn`](main.rn) — **Skybound**, 3D-платформер по парящим садам, и **Lantern Run**, 2D-платформер по сумеречному хребту. Переключение через **Worlds** или **1 / 2**. На Android — аналоговый джойстик и отдельная кнопка прыжка. Уровни, движение, столкновения и контрольные точки меняются в `main.rn`; графика и ввод — в C/Raylib.

```sh
bash tools/package-cloudline.sh build/singularity-sdk build/cloudline-release
./build/cloudline-release/game/cloudline
```

[Запуск на Windows и Android, управление и редактирование уровней](games/cloudline/README.md). Лимит **2–8 МБ** проверяется для распакованного настольного комплекта и для игрового APK.

Android AOT остаётся отдельным консольным APK без VM. [Сборка Android](docs/singularity.md#android-aot-native-console-programs). Графические библиотеки [cgui](cgui/) и физики сохранены; старые игры на API удалённой VM не стали автоматически совместимыми.

## Проверка

```sh
bash tools/bootstrap-check.sh
```

Тест сравнивает снимок и перевод следующих поколений побайтно, проверяет нативные программы, C FFI и обработку ошибок.

[MIT](LICENSE)
