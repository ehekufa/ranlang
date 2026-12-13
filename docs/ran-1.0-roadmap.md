# 🎯 Ran 1.0 - Roadmap на неделю

## 📅 План на 7 дней

### День 1-2: Основы синтаксиса
- [ ] **Multi-line strings** (`"""..."""`)
- [ ] **String interpolation** (`"Hello, {name}!"`)
- [ ] **Raw strings** (`r"no\escape"`)

### День 3-4: Pattern Matching
- [ ] **Match expressions**
- [ ] **Enum с данными**
- [ ] **Guards** (`if` условия в match)

### День 5-6: Продвинутое
- [ ] **Optional chaining** (`?.`)
- [ ] **Null coalescing** (`??`)
- [ ] **Destructuring** (`let (x, y) = point`)

### День 7: Полировка
- [ ] Тесты
- [ ] Документация
- [ ] Примеры

## 🔥 Целевые фичи

### 1. Multi-line Strings
```ran
let poem = """
Розы красные,
Фиалки синие,
Ran лучший язык,
Для меня и для тебя!
"""
```

### 2. String Interpolation
```ran
let name = "Мир"
print("Привет, {name}!")
print("2 + 2 = {2 + 2}")
```

### 3. Pattern Matching
```ran
enum Shape {
    Circle(f64),
    Rectangle(f64, f64)
}

fn area(shape: Shape) -> f64 {
    match shape {
        Circle(r) => 3.14159 * r * r,
        Rectangle(w, h) => w * h
    }
}
```

### 4. Optional Chaining
```ran
let len = user?.profile?.name?.length ?? 0
```

### 5. Destructuring
```ran
let point = (10, 20)
let (x, y) = point

let [first, second, ...rest] = array
```

## 📊 Прогресс

```
День 1: ░░░░░░░░░░ 0%
День 2: ░░░░░░░░░░ 0%
День 3: ░░░░░░░░░░ 0%
День 4: ░░░░░░░░░░ 0%
День 5: ░░░░░░░░░░ 0%
День 6: ░░░░░░░░░░ 0%
День 7: ░░░░░░░░░░ 0%
```

## 🎯 Приоритеты

1. **Критично:** String interpolation, Multi-line strings
2. **Важно:** Pattern matching, Optional chaining
3. **Nice to have:** Destructuring, Raw strings

---

**Поехали! 🚀**
