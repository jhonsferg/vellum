# Fórmulas y diagramas

En línea: $a^2 + b^2 = c^2$, y en bloque:

$$\int_{-\infty}^{\infty} e^{-x^2}\,dx = \sqrt{\pi}$$

$$A = \begin{pmatrix} 1 & 2 \\ 3 & 4 \end{pmatrix}$$

```mermaid
flowchart LR
    A[Archivo] --> B{¿Cambió?}
    B -->|sí| C[Volver a leer]
    B -->|no| D[Pintar]
    C --> D
```

```mermaid
sequenceDiagram
    Usuario->>vellum: abrir
    vellum->>GPU: dibujar
    GPU-->>Usuario: fotograma
```

```mermaid
pie title Tiempo por fotograma
    "Maquetación" : 20
    "Pintado" : 65
    "Presentación" : 15
```

```mermaid
gantt
    title Plan
    dateFormat YYYY-MM-DD
    section Editor
    Colores :done, a1, 2026-12-01, 10d
    Vista dividida :a2, after a1, 14d
```

```mermaid
erDiagram
    DOCUMENTO ||--o{ BLOQUE : contiene
    BLOQUE ||--o| IMAGEN : muestra
```

```mermaid
stateDiagram-v2
    [*] --> Vista
    Vista --> Editor : Ctrl+E
    Editor --> Vista : Ctrl+E
```

```plantuml
@startuml
class Documento { +reparse() }
class Pestaña
Pestaña *-- Documento
@enduml
```

## DOT y mapa mental

```dot
digraph {
    rankdir=LR
    node [shape=box, style=rounded]
    subgraph cluster_app { label="vellum"; analizador -> maquetado -> GPU }
    archivo [shape=cylinder]
    archivo -> analizador [label="markdown"]
}
```

```mermaid
mindmap
  root((vellum))
    Lectura
      Vista
      Modo lectura
    Escritura
      Editor
      Corrector
    Salida
      PDF
      HTML
```
