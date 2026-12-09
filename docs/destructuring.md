# Destructuring для Ran 1.0

## 🎯 Tuple Destructuring

```ran
let point = (10, 20);
let (x, y) = point;

print("X: " ++ to_string(x)); // X: 10
print("Y: " ++ to_string(y)); // Y: 20
```

## 📦 Array Destructuring

```ran
let numbers = [1, 2, 3, 4, 5];
let [first, second, ...rest] = numbers;

print(first);  // 1
print(second); // 2
print(rest);   // [3, 4, 5]
```

## 🎨 Object/Struct Destructuring

```ran
struct User {
    name: str,
    age: i64,
    email: str
}

let user = User { name: "Alice", age: 30, email: "alice@example.com" };

// Destructuring
let { name, age } = user;
print(name); // Alice
print(age);  // 30

// С переименованием
let { name: userName, email: userEmail } = user;
```

## 🔄 В функциях

```ran
fn get_coordinates() -> (f64, f64, f64) {
    return (10.0, 20.0, 30.0);
}

// Destructuring в вызове
let (x, y, z) = get_coordinates();

// Или прямо в параметрах (advanced)
fn distance((x1, y1): (f64, f64), (x2, y2): (f64, f64)) -> f64 {
    let dx = x2 - x1;
    let dy = y2 - y1;
    return sqrt(dx * dx + dy * dy);
}
```

## 📋 В циклах

```ran
let points = [(1, 2), (3, 4), (5, 6)];

for (x, y) in points {
    print("Point: (" ++ to_string(x) ++ ", " ++ to_string(y) ++ ")");
}
```

## 🎯 Nested Destructuring

```ran
struct Company {
    name: str,
    address: Address
}

struct Address {
    city: str,
    country: str
}

let company = Company {
    name: "Ran Inc",
    address: Address { city: "Moscow", country: "Russia" }
};

// Nested destructuring
let { name, address: { city, country } } = company;
print(name);    // Ran Inc
print(city);    // Moscow
print(country); // Russia
```

## 💡 Default Values

```ran
let { name, age = 18, email = "unknown" } = user;
```

## 📊 Swap Variables

```ran
let a = 1;
let b = 2;

// Swap без временной переменной
let (a, b) = (b, a);

print(a); // 2
print(b); // 1
```

## 📋 Реализация

### 1. Parser
- Распознавать destructuring patterns
- Поддержка tuples, arrays, structs
- Rest operator `...`

### 2. Compiler
- Генерировать код для извлечения значений
- Оптимизация временных переменных
- Проверка типов

### 3. Type System
- Вывод типов для деструктурированных переменных
- Проверка соответствия структуры

## ⏱️ Оценка

- Parser: 3-4 часа
- Compiler: 5-6 часов
- Type system: 2-3 часа
- Тесты: 2-3 часа
- **Итого: ~1 день**

## 🎯 Приоритет

**Важно** - делает код более лаконичным и выразительным!
