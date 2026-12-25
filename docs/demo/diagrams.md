# Diagrams and formulas

The area under the bell curve is $\int_{-\infty}^{\infty} e^{-x^2}\,dx = \sqrt{\pi}$, and a matrix looks like this:

$$
A = \begin{pmatrix} 1 & 2 \\ 3 & 4 \end{pmatrix} \qquad \det A = -2
$$

```mermaid
flowchart LR
  A[Markdown file] --> B{Changed?}
  B -->|yes| C[Parse again]
  B -->|no| D[Paint]
  C --> D
```

```mermaid
sequenceDiagram
  User->>vellum: open
  vellum->>GPU: draw
  GPU-->>User: frame
```

```mermaid
pie title Time per frame
  "Layout" : 20
  "Paint" : 65
  "Present" : 15
```

```mermaid
classDiagram
  class Tab
  class Document {
    +reparse()
  }
  Tab *-- Document
```
