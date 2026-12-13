# Rnua — LuaJIT внутри программы Ran

- `rnua_run_file(path)` загружает скрипт из файла.
- `rnua_run_text(source)` загружает скрипт из строки Ran, без временного файла.
  Пустая строка — корректный пустой скрипт.

Оба вызова создают новый экземпляр LuaJIT, включают JIT, открывают стандартные
библиотеки, принимают только текст Lua (не байткод) и выполняют скрипт в
защищённом режиме. После вызова экземпляр закрывается: Lua-глобальные переменные
не сохраняются. `RnuaResult::LoadError` означает ошибку загрузки или синтаксиса,
а `RnuaResult::ScriptError` — ошибку выполнения. Диагностика Lua идёт в stderr.

```ran
import "std:rnua";

fn main() {
    let result = rnua_run_text("print(6 * 7)");
    print(result == RnuaResult::Done);
}
```

Это **LuaJIT 2.1**, основанный на Lua 5.1 с расширениями, не Lua 5.5 и не
JIT-компилятор самого Ran. Произвольные рантайм-ошибки Lua возвращаются
как результат; скрипт с доступом к системным библиотекам всё равно может,
например, завершить процесс через `os.exit`.

Для программы `main.rn` выше SDK 1.0.1-beta.1 умеет подключить обёртку
при сборке. Передайте заголовки и библиотеку LuaJIT 2.1 для вашей системы:

```sh
singularity build main.rn --with-luajit /path/to/LuaJIT/src /path/to/LuaJIT/src/libluajit.a -o lua-demo
./lua-demo
```

Вместо статической библиотеки можно передать динамическую, если она доступна
системному загрузчику и при запуске программы. Те же параметры принимает `run`.
Пример из checkout ниже использует ручное подключение, которое работает и
в старых SDK.

Нужны заголовки и библиотека LuaJIT с поддержкой JIT. Они устанавливаются
отдельно и не копируются в репозиторий. Пример для Linux, абсолютные пути
к заголовкам и библиотеке замените своими:

```sh
sdk="$PWD/build/singularity-sdk/bin/singularity"
lua_headers=/path/to/LuaJIT/src
lua_library=/path/to/LuaJIT/src/libluajit.a
(cd addons/rnua && "$sdk" run demo.rn --c-source rnua.c \
  --c-include "$lua_headers" --link-arg "$lua_library")
```

Пример проверяет не только `jit.status()`, но и получение события о
скомпилированной трассе при выполнении цикла. Локально проверено на Linux
с [LuaJIT `b82d612`](https://github.com/LuaJIT/LuaJIT/tree/b82d612fe6d4d9901e63cb9fb9d7ddd201b03180).

Проверки: `bash tools/rnua-check.sh "$sdk" "$lua_headers" "$lua_library"`.
