# Опциональные аддоны rnython и Rnua

Ran остаётся нативным языком: аддоны не меняют компилятор и не входят в
обязательные зависимости SDK. Подключите нужный `.rnc` через `import`, а его
`*.c` — через `--c-source`. Из другого проекта можно использовать копию
пары `.rnc` / `.c` в дереве проекта. Запускайте только доверенные скрипты:
ни один из этих мостов не является песочницей.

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

Пример выводит `42` из Python и `0` из Ran (код завершения).

## Rnua — LuaJIT внутри программы Ran

См. [подключение Rnua, запуск файлов и строк](rnua.md).

Проверки мостов: `bash tools/bridge-check.sh "$sdk" "$lua_headers" "$lua_library"`.
Запустите только с `"$sdk"`, чтобы проверить `rnython` без LuaJIT.
