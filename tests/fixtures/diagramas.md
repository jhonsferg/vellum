# Diagramas y extras

> [!NOTE]
> Los diagramas se dibujan **de forma nativa**, sin navegador.

> [!TIP]
> Si algo no se entiende, se muestra el código :rocket:

> [!IMPORTANT]
> Importante.

> [!WARNING]
> Cuidado con `esto:fire:`.

> [!CAUTION]
> Peligro.

```mermaid
flowchart LR
    A([Abrir]) --> B[Parsear] --> C{¿Diagrama?}
    C -->|sí| D[(Skia)]
    C -. no .-> E[Texto]
    D ==> F((GPU))
    E ==> F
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

```plantuml
@startuml
title Guardar
actor Usuario
participant "Editor de texto" as E
database Disco
Usuario -> E : Ctrl+S
alt hay cambios
  E -> Disco : escribir
  Disco --> E : ok
else sin cambios
  E -> E : nada
end
note over E, Disco : La copia en memoria manda
@enduml
```

```yaml
# configuración
tema: oscuro
zoom: 1.5
activo: true
```

```sql
SELECT id, name FROM users WHERE age > 18 -- adultos
```

```diff
@@ -1 +1 @@
- antes
+ después
```

## Grupos

```mermaid
flowchart LR
    subgraph app [Aplicación]
        direction TB
        UI[Interfaz] --> Core[Núcleo C]
    end
    subgraph gpu [Render]
        Skia --> Vulkan[(GPU)]
    end
    Archivo>archivo.md] --> app
    Core --> Skia
```

## Clases

```mermaid
classDiagram
    class Documento {
        -texto : string
        +parse() Nodo
    }
    class Pestana {
        +bool sucia
        +guardar()
    }
    class Vista {
        <<interface>>
        +dibujar()
    }
    Pestana "1" *-- "1" Documento : contiene
    Vista <|.. Preview
    Vista <|.. Editor
    Editor --> Pestana
```
