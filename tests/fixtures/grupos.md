# Grupos

```mermaid
flowchart TB
    U([Usuario]) --> A
    subgraph ui[Interfaz]
        A[Ventana] --> B[Pestañas]
    end
    subgraph core[Núcleo]
        C[Parser]:::hot --> D[(Árbol)]
        E[Buffer] --> C
    end
    subgraph gpu[Dibujo]
        F[Maquetado] --> G((Vulkan))
    end
    A --> E
    D --> F
    B -->|guardar| E
    G -.-> A
    ui --> gpu
    classDef hot fill:#ffd166,stroke:#e85d04,stroke-width:2px
    style G fill:#2a9d8f,color:#ffffff
```

```mermaid
stateDiagram-v2
    [*] --> Vista
    Vista --> Editor : Ctrl+E
    Editor --> Vista : Ctrl+E
    Editor --> Sucio : escribir
    Sucio --> Editor : guardar
    Vista --> [*]
```
