# Optional Chaining для Ran 1.0

## 🎯 Синтаксис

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
