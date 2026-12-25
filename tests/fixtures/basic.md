# Documento de ejemplo

Este es un fixture pequeño y realista para probar el parser de vellum
más adelante. Combina los elementos más comunes de Markdown/GFM.

## Lista de tareas

- [x] Definir la arquitectura del proyecto
- [ ] Implementar el parser de `mdcore`
- [ ] Conectar `ParagraphBuilder` con Skia

## Un poco de código

Ejemplo de bloque de código con lenguaje declarado:

```c
int suma(int a, int b) {
    return a + b;
}
```

## Tabla

| Módulo   | Lenguaje | Responsabilidad                  |
|----------|----------|-----------------------------------|
| mdcore   | C11      | Parsear Markdown a un AST         |
| render   | C++20    | AST -> SkParagraph -> GPU (Skia)  |
| editor   | C++20    | Buffer de texto editable          |
| platform | C++20    | Ventana, input, clipboard (SDL3)  |

Texto final con **negrita**, *cursiva* y ~~tachado~~ para cubrir
inline styling básico de CommonMark/GFM.
