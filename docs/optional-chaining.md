# Optional Chaining для Ran 1.0

> **Статус реализации:** bootstrap-компилятор поддерживает nullable-типы `i64?`, `bool?`, `f64?`, `str?`, `[i64]?`, `Struct?` (без ref-counted массивов внутри) и `Enum?` для payload-enum без массивных payload. Доступны `null`, ленивый `??`, безопасная индексация `?[index]` и optional chaining `?.byte_len` для строк. Для `Struct?` работают nullable-параметры/результаты, coalescing и цепочки `?.` через обычные поля `i64`, `bool`, `f64`, `str` и вложенные структуры. Nullable-примитивные и строковые поля можно извлечь и объединить через `??`; вложенные обычные и nullable-структуры допускают продолжение цепочки. Поля-массивы и class-типы не поддерживаются в таком chaining; `Struct?` не поддержан для структур с ref-counted массивами или class-типов. Поддержаны сравнения nullable-структур и payload-enum с `null` в обеих ориентациях. Сравнение двух nullable-агрегатов не поддерживается.

Текущий поддерживаемый поднабор:

```ran
struct Label { text: str?, values: [i64]?, }
fn find_label() -> str? { return null; }

let missing: str? = null;
let label = missing ?? "без названия"; // правая сторона вычисляется только при null
let supplied: str? = "готово";
let field_bytes = Label { text: supplied, values: null, }.text?.byte_len ?? 0;
let result_bytes = find_label()?.byte_len ?? 0;

let maybe_count: i64? = null;
let count = maybe_count ?? 0;
let maybe_enabled: bool? = true;
let enabled = maybe_enabled ?? false;
let maybe_ratio: f64? = null;
let ratio = maybe_ratio ?? 1.0;

let maybe_values: [i64]? = null;
let defaults = [1, 2, 3];
let values = maybe_values ?? defaults;
let first = maybe_values?[0] ?? -1;
```

`byte_len` возвращает длину UTF-8 в байтах. Nullable-числа и bool хранятся в tagged-структурах со значением и флагом `has`; `str?` и `[i64]?` представлены допускающими `NULL` указателями. Для `i64?`, `bool?`, `f64?` и `str?` доступны проверки `== null` и `!= null`. Безопасный индекс вычисляет индекс только если массив не `null` и возвращает `i64?`; после `??` получается обычное значение. Результат `?.byte_len` пока кодируется отдельным sentinel для `i64`.

## Реализованный доступ к полю структуры

```ran
struct Profile { title: str, }
struct User { age: i64, name: str, profile: Profile, }
fn lookup_user() -> User? { return null; }

let user: User? = lookup_user();
let age = user?.age ?? 0;
let name = user?.name ?? "гость";
let title = user?.profile?.title ?? "без профиля";
```

`Struct?` хранится как tagged-значение: флаг присутствия и значение структуры. Обычную структуру можно неявно преобразовать в `Struct?`, а `null` образует пустое значение. Для null-структуры поле не читается и optional access возвращает пустой nullable-результат.

## 🎯 Будущий синтаксис (не реализовано)

```ran
struct User {
    name: str,
    profile: Profile?,
    age: i64
}

struct Profile {
    email: str,
    avatar: str?
}

let user = get_user();

// Optional chaining с ?.
let email = user?.profile?.email ?? "нет email";

// Эквивалент без optional chaining:
let email_old = if user != null && user.profile != null {
    user.profile.email
} else {
    "нет email"
};
```

## 🔗 Цепочки вызовов

```ran
// Глубокая вложенность
let city = user?.address?.city?.name ?? "Неизвестно";

// С методами
let len = user?.name?.length ?? 0;

// С массивами
let first = users?[0]?.name ?? "нет пользователей";
```

## ?? Null Coalescing

```ran
let value = nullable_value ?? default_value;

let name = user?.name ?? "Аноним";
let count = items?.length ?? 0;
```

## 🎨 Примеры использования

### Безопасный доступ к данным
```ran
fn get_user_city(user: User?) -> str {
    return user?.profile?.address?.city ?? "Неизвестно";
}
```

### Конфигурация
```ran
let timeout = config?.network?.timeout ?? 30;
let retries = config?.network?.retries ?? 3;
```

### API ответы
```ran
let data = response?.data?.items?[0]?.value ?? null;
```

## 📋 Реализация

### 1. Parser
- Добавить оператор `?.`
- Парсить цепочки optional access
- Добавить оператор `??`

### 2. Compiler
- Генерировать проверки на null
- Short-circuit evaluation
- Оптимизация вложенных проверок

### 3. Type System
- Optional types: `T?`
- Null safety проверки
- Flow typing

## ⏱️ Оценка

- Parser: 2-3 часа
- Compiler: 4-5 часов
- Type system: 3-4 часа
- Тесты: 2 часа
- **Итого: ~1 день**

## 🎯 Приоритет

**Важно** - сильно улучшает работу с nullable значениями!
