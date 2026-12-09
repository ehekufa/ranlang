# Pattern Matching для Ran 1.0

## 🎯 Синтаксис

```ran
enum Shape {
    Circle(f64),
    Rectangle(f64, f64),
    Triangle(f64, f64, f64)
}

fn area(shape: Shape) -> f64 {
    match shape {
        Circle(r) => 3.14159 * r * r,
        Rectangle(w, h) => w * h,
        Triangle(a, b, c) => {
            let s = (a + b + c) / 2;
            sqrt(s * (s - a) * (s - b) * (s - c))
        }
    }
}

// Использование
let circle = Circle(5.0);
let rect = Rectangle(10.0, 20.0);

print("Площадь круга: " ++ to_string(area(circle)));
print("Площадь прямоугольника: " ++ to_string(area(rect)));
```

## 🔥 Guard Conditions

```ran
fn classify_number(n: i64) -> str {
    match n {
        0 => "ноль",
        x if x < 0 => "отрицательное",
        x if x > 0 && x < 10 => "маленькое положительное",
        x if x >= 10 => "большое положительное"
    }
}
```

## 📦 Destructuring в match

```ran
enum Result<T, E> {
    Ok(T),
    Err(E)
}

fn handle_result(result: Result<i64, str>) {
    match result {
        Ok(value) => print("Успех: " ++ to_string(value)),
        Err(error) => print("Ошибка: " ++ error)
    }
}
```

## 🎨 Nested Patterns

```ran
enum Tree {
    Leaf,
    Node(Tree, i64, Tree)
}

fn sum(tree: Tree) -> i64 {
    match tree {
        Leaf => 0,
        Node(left, value, right) => sum(left) + value + sum(right)
    }
}
```

## 🚀 Wildcard Patterns

```ran
fn first_char(s: str) -> str {
    match s {
        "" => "пустая строка",
        _ => s[0]
    }
}
```

## 📋 Реализация

### 1. Parser изменения
- Добавить `match` expression
- Парсить pattern branches
- Поддерживать guards (`if`)

### 2. Compiler изменения
- Генерировать код для pattern matching
- Оптимизация: использовать switch где возможно

### 3. Runtime
- Поддержка для enum с данными
- Pattern matching алгоритмы

## ⏱️ Оценка

- Дизайн: ✅ Готово
- Parser: 4-6 часов
- Compiler: 6-8 часов
- Тесты: 2-3 часа
- **Итого: ~1 день**

## 🎯 Приоритет

**Критично** - одна из самых мощных фич для выразительности кода!
