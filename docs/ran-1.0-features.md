# Ran 1.0 - Новые возможности

## 🔤 Multi-line Strings ✅

```ran
let poem = """
Розы красные,
Фиалки синие,
Ran лучший язык,
Для меня и для тебя!
""";
```

**Статус:** ✅ Реализовано в lexer

---

## 🔗 String Concatenation (оператор `++`)

```ran
let first = "Привет";
let second = "Мир";
let greeting = first ++ ", " ++ second ++ "!";
print(greeting); // Привет, Мир!
```

**Статус:** ⏳ В разработке

---

## 📝 Format Function

```ran
let name = "Мир";
print(format("Привет, {0}!", name)); // Привет, Мир!

let x = 10;
let y = 20;
print(format("{0} + {1} = {2}", to_string(x), to_string(y), "30"));
```

**Статус:** 📝 Запланировано

---

## 🎯 Pattern Matching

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

**Статус:** 📝 Запланировано

---

## 🔗 Optional Chaining

```ran
let user = get_user();
let len = user?.profile?.name?.length ?? 0;
```

**Статус:** 📝 Запланировано

---

## 📦 Destructuring

```ran
let point = (10, 20);
let (x, y) = point;

let [first, ...rest] = array;
```

**Статус:** 📝 Запланировано

---

## 🚀 Generics

```ran
fn max<T: Comparable>(a: T, b: T) -> T {
    if a > b { a } else { b }
}

let x = max(10, 20);
let y = max("abc", "xyz");
```

**Статус:** 📝 Запланировано

---

## 🔄 Async/Await

```ran
async fn fetch_data(url: str) -> Data {
    let response = await http.get(url);
    response.json()
}

let data = await fetch_data("https://api.example.com/data");
```

**Статус:** 📝 Запланировано
