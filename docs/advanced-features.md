# Generics для Ran 1.0

## 🎯 Базовый синтаксис

```ran
fn max<T: Comparable>(a: T, b: T) -> T {
    if a > b { a } else { b }
}

let x = max(10, 20);           // T = i64
let y = max(3.14, 2.71);       // T = f64
let z = max("abc", "xyz");     // T = str
```

## 📦 Generic Structures

```ran
struct Box<T> {
    value: T
}

fn new_box<T>(value: T) -> Box<T> {
    return Box { value: value };
}

let int_box = new_box(42);
let str_box = new_box("hello");
```

## 🔄 Generic Enums

```ran
enum Result<T, E> {
    Ok(T),
    Err(E)
}

enum Option<T> {
    Some(T),
    None
}

fn divide(a: f64, b: f64) -> Result<f64, str> {
    if b == 0 {
        return Err("Деление на ноль");
    }
    return Ok(a / b);
}
```

## 🎨 Trait Bounds

```ran
trait Printable {
    fn to_string(self) -> str;
}

trait Comparable {
    fn compare(self, other: Self) -> i64;
}

fn print_if_printable<T: Printable>(value: T) {
    print(value.to_string());
}

fn find_max<T: Comparable>(items: [T]) -> T? {
    if items.length == 0 {
        return None;
    }
    let mut max = items[0];
    for item in items {
        if item.compare(max) > 0 {
            max = item;
        }
    }
    return Some(max);
}
```

## 📋 Реализация

### 1. Parser
- Парсить generic параметры `<T, E>`
- Trait bounds: `T: Trait`
- Generic types в expressions

### 2. Type System
- Type inference для generics
- Monomorphization или type erasure
- Проверка trait bounds

### 3. Compiler
- Генерация кода для каждого типа
- Оптимизация дублирования

## ⏱️ Оценка: 2-3 дня

---

# Async/Await для Ran 1.0

## 🎯 Базовый синтаксис

```ran
async fn fetch_data(url: str) -> Data {
    let response = await http.get(url);
    let json = await response.json();
    return json;
}

// Использование
async fn main() {
    let data = await fetch_data("https://api.example.com/data");
    print(data);
}
```

## 🔗 Параллельное выполнение

```ran
async fn fetch_all() -> [Data] {
    let f1 = fetch_data("url1");
    let f2 = fetch_data("url2");
    let f3 = fetch_data("url3");
    
    // Параллельное ожидание
    return await Promise.all([f1, f2, f3]);
}
```

## 🔄 Async Iterators

```ran
async fn* generate_numbers() -> Generator<i64> {
    for i in 0..10 {
        await sleep(100);
        yield i;
    }
}

async fn main() {
    for await num in generate_numbers() {
        print(num);
    }
}
```

## 🎨 Error Handling

```ran
async fn safe_fetch(url: str) -> Result<Data, Error> {
    try {
        let data = await fetch_data(url);
        return Ok(data);
    } catch error {
        return Err(error);
    }
}
```

## 📋 Реализация

### 1. Runtime
- Event loop
- Promise/Future implementation
- Task scheduler

### 2. Compiler
- Transform async functions в state machines
- Await points
- Continuation passing

### 3. Standard Library
- HTTP client
- File I/O
- Timers
- Channels

## ⏱️ Оценка: 3-4 дня

## 🎯 Приоритет

**Важно для будущего** - необходимо для сетевых приложений!
