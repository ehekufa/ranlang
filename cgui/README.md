# cgui — переносимый GUI API

`cgui` — встроенная библиотека интерфейсов Ran с C11 ABI. Её UI описывается через собственный API — не через Swing, JavaFX или Android XML. Имена `cgui_window`, `cgui_column`, `cgui_label`, `cgui_button`, `cgui_editor` выбраны по знакомому Java-style control API, а сам layout и состояние принадлежат cgui.

```c
CguiWidget *window = cgui_window("main", "RnH26NY", 480, 800);
CguiWidget *column = cgui_column(window, "content");
CguiWidget *title = cgui_label(column, "title", "С Новым годом!");
CguiWidget *run = cgui_button(column, "run", "Запустить код");
CguiWidget *source = cgui_editor(column, "source", "fn main() {}");
cgui_widget_on_click(run, on_run, userdata);
cgui_render(window, &renderer);
cgui_widget_destroy(window);
```

В ядре есть дерево с владением виджетами, row/column layout и иерархический tree-контейнер, базовые стили, назначение asset-шрифта через `cgui_widget_set_font`, показ/скрытие и enable/disable, события кнопок, image/image-button, редактор текста и platform renderer callbacks. Asset-шрифт задаётся как путь относительно хранилища host-приложения; `cgui_widget_font_path` возвращает его renderer callback-у, а `cgui_widget_set_font(widget, NULL)` сбрасывает путь. Рендер делится на явные `cgui_frame_begin` → `cgui_frame_draw` → `cgui_frame_end`; `cgui_render` остаётся сокращённым вызовом всех трёх этапов. Callback `background` получает цвет окна на каждом кадре, а renderer обрабатывает текст, controls и изображения.

## Тестовая программа

В [`test/RnH26NY.c`](../test/RnH26NY.c) лежит независимый пример GUI, а [`test/RnH26NY.rn`](../test/RnH26NY.rn) проходит через компилятор Ran. Desktop workflow собирает оба файла и CMake/CTest запускает их при каждой сборке.

```sh
cmake -S test -B build/test
cmake --build build/test
ctest --test-dir build/test --output-on-failure
./singularity bootstrap
./singularity build test/RnH26NY.rn -o build/rnh26ny-test
```

cgui core собирается как библиотека для Linux, Windows, macOS, Android и iOS. `cgui_system_theme()` определяет светлую/тёмную тему: Windows читает настройки пользователя из реестра, macOS — системную настройку через CoreFoundation, Linux/Unix — `gsettings` с fallback на `GTK_THEME`, `QT_STYLE_OVERRIDE` и `COLORFGBG`. `cgui_widget_create` использует соответствующую базовую палитру; неизвестная тема сохраняет прежний тёмный default. Host может задать явный режим через `cgui_set_system_theme_override`. На Android host получает `Configuration.UI_MODE_NIGHT_*` и передаёт его через JNI.

Дерево виджетов освобождается рекурсивно через `cgui_widget_destroy`; вызывайте её для корня. Ядро пока не синхронизирует доступ между потоками: изменяйте UI из потока, которому принадлежит renderer, а межпоточные обновления передавайте через очередь host-приложения. Android APK использует нативный OpenGL ES renderer; отдельный Java host остаётся адаптером для GLSurfaceView/lifecycle/touch и запроса системной темы. Общие callbacks ядра ещё не подключены к Android renderer, а Ran ещё не имеет встроенного frame-DSL. iOS CI собирает XCFramework; native renderers и integration tests для каждой ОС развиваются отдельно.
