# Bloques de código

```cpp
#include <vector>
// Suma los elementos.
template <typename T>
T sum(const std::vector<T>& values) {
    T total{};
    for (const T& v : values) total += v;
    return total;
}
```

```python
def fibonacci(n: int) -> list[int]:
    """Los n primeros."""
    a, b, out = 0, 1, []
    while len(out) < n:
        out.append(a)
        a, b = b, a + b
    return out
```

```rust
fn main() { let xs: Vec<u32> = (1..10).collect(); println!("{xs:?}"); }
```

```bash
cmake -S . -B build -G Ninja && cmake --build build   # compilar
```

```json
{ "nombre": "vellum", "version": "0.1.0", "gpu": true, "dependencias": ["skia", "sdl3"] }
```

```diff
- antes
+ después
```

## Línea muy larga

```cpp
const std::string muy_larga = "abcdefghij abcdefghij abcdefghij abcdefghij abcdefghij abcdefghij abcdefghij abcdefghij abcdefghij abcdefghij abcdefghij abcdefghij abcdefghij abcdefghij abcdefghij abcdefghij abcdefghij abcdefghij abcdefghij abcdefghij abcdefghij abcdefghij abcdefghij abcdefghij ";
```

## Sin lenguaje

```
texto    con     espacios
    y sangría
```

## Dentro de una lista

1. Primer paso:

   ```sh
   ./install.sh
   ```

2. Segundo paso.
