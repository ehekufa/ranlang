# Опциональные аддоны rnython и Rnua

Начиная с Singularity **1.0.1-beta.1**, исходники обеих обёрток входят в SDK.
На Linux и macOS подключайте их через `std:` и явно включайте при сборке:

| Импорт Ran | Флаг для `singularity build` / `run` |
| --- | --- |
| `import "std:rnython";` | `--with-python` |
| `import "std:rnua";` | `--with-luajit <каталог-заголовков> <файл-библиотеки>` |

Оба флага можно использовать вместе. Windows и Android-цели этими флагами
пока не поддерживаются. Интерпретаторы не поставляются с SDK; без флагов
обычные программы собираются без этих зависимостей. Запускайте только
доверенные скрипты: эти библиотеки не являются песочницами.
Для старых SDK по-прежнему работает ручное подключение `.rnc` и `--c-source`.

## rnython — запуск Python из Ran

На POSIX `rnython` запускает установленный Python отдельным процессом,
без shell, с унаследованными окружением, stdin, stdout и stderr. Он ждёт
завершения процесса. Заголовки Python не требуются.

- `rnython_run_file(script)` использует `python3` из `PATH`.
- `rnython_run_with(python, script)` принимает путь или имя интерпретатора.
- `rnython_run_with_i64_pair(python, script, a, b)` дополнительно передаёт
  два целых в `sys.argv[1:]`, без потери точности.

Результат `RnythonResult::Exited(code)` — код завершения, в том числе
ненулевой; `Signaled(signal)` — завершение сигналом. Отдельные варианты
описывают неверный путь, отсутствие интерпретатора, ошибки запуска и
ожидания. Если файла нет, это сообщает сам Python своим кодом выхода и
stderr. Результат вычисления Python пока не превращается в значение Ran,
stdout не захватывается, а вызов Ran из Python не реализован. Адаптер
POSIX проверен на Linux; реализации для Windows пока нет.

```sh
# Из корня checkout, после ./singularity bootstrap
sdk="$PWD/build/singularity-sdk/bin/singularity"
(cd addons/rnython && "$sdk" run demo.rn --c-source rnython.c)
```

Пример выводит `42` из Python и `0` из Ran (код завершения). Чтобы собрать
свою программу с `import "std:rnython";`, выполните:

```sh
singularity build main.rn --with-python -o python-demo
./python-demo
```

## Rnua — LuaJIT внутри программы Ran

См. [подключение Rnua, запуск файлов и строк](rnua.md).

Проверки мостов: `bash tools/bridge-check.sh "$sdk" "$lua_headers" "$lua_library"`.
Запустите только с `"$sdk"`, чтобы проверить `rnython` без LuaJIT.
