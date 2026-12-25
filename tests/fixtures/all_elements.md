# Muestrario de Markdown

Párrafo con **negrita**, *cursiva*, ***ambas a la vez***, ~~tachado~~ y `código en línea`.
Un salto suave continúa la línea, y dos espacios al final  
fuerzan un salto duro. Acentos: áéíóú ñ ¿? ¡! Emoji: 🚀 ✅

Enlaces: [en línea](https://skia.org "Skia"), [por referencia][md4c], autoenlace <https://commonmark.org>,
enlace GFM www.example.com, [ir a las tablas](#tablas) y [otro documento](basic.md).

[md4c]: https://github.com/mity/md4c

Escapes: \*sin cursiva\*, \# sin título. Entidades: &amp; &copy; &lt;tag&gt; &#8364; &rarr;

## Encabezados

### Nivel 3

#### Nivel 4

##### Nivel 5

###### Nivel 6

Encabezado Setext
-----------------

## Listas

- Viñeta de primer nivel
  - Segundo nivel
    - Tercer nivel
- Otra con **formato** y un texto suficientemente largo para comprobar que el ajuste de línea respeta la sangría del ítem sin volver al margen izquierdo de la ventana.

1. Primero
2. Segundo
   1. Anidado numerado
   2. Otro
3. Tercero

7) Empieza en siete (lista aparte, con paréntesis)
8) Ocho

### Tareas

- [x] Tarea completada
- [ ] Tarea pendiente
  - [x] Subtarea hecha

### Contenido dentro de un ítem

1. Ítem con un segundo párrafo y un bloque de código:

   Segundo párrafo del mismo ítem.

   ```sh
   cmake --preset dev && cmake --build build/dev   # compilar
   ```

2. Ítem con cita:

   > Cita dentro de una lista.

## Citas

> Una cita simple con *énfasis* que continúa
en una línea perezosa.
>
> > Cita anidada en segundo nivel.
>
> - Lista dentro de la cita
> - Segundo elemento
>
> ```json
> {"clave": "valor", "n": 42, "ok": true}
> ```

## Código

```cpp
#include <iostream>

// Comentario de línea
int main() {
    const char* saludo = "hola";
    std::cout << saludo << 42 << '\n';
    return 0;
}
```

```python
def fibonacci(n: int) -> int:
    """Devuelve el n-ésimo término."""
    return n if n < 2 else fibonacci(n - 1) + fibonacci(n - 2)
```

```rust
fn main() {
    let mut total = 0u64;
    for i in 1..=10 { total += i; }
    println!("total = {total}");
}
```

    Bloque indentado (sin lenguaje)
    conserva    los    espacios.

## Tablas

| Izquierda | Centrado | Derecha |
|:----------|:--------:|--------:|
| `code`    | **negrita** | 1 234,50 |
| [enlace](https://skia.org) | *cursiva* | 7 |
| ~~tachado~~ | escapado \| barra | -0,5 |

| Columna corta | Descripción larga |
|---|---|
| A | Esta celda tiene mucho texto para forzar que la columna se ajuste y el contenido pase a varias líneas sin salirse de la tabla ni de la ventana, incluso cuando la ventana es estrecha. |

## Separadores

Antes del separador.

---

Después del separador.

***

## Imágenes

Imagen local con ruta relativa:

![Paisaje generado](img/paisaje.png)

Imagen que no existe y una remota:

![No existe](img/falta.png)

![Insignia remota](https://example.com/badge.svg)

## HTML

<!-- Este comentario no debe verse -->

<div align="center">
  Texto dentro de un bloque HTML<br>en dos líneas.
</div>

Atajo <kbd>Ctrl</kbd>+<kbd>E</kbd> y un salto<br>con etiqueta.

## Fin

Última línea del documento.
