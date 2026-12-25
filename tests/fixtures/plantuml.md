# Actividad y paquetes

```plantuml
@startuml
title Guardar un documento
start
:Pulsar Ctrl+S;
if (¿Tiene ruta?) then (no)
  :Pedir nombre;
else (sí)
endif
while (¿Cambió en disco?) is (sí)
  :Preguntar qué conservar;
endwhile (no)
fork
  :Escribir archivo;
fork again
  :Borrar recuperación;
end fork
stop
@enduml
```

```plantuml
@startuml
package "Interfaz" as ui {
  class Ventana {
    +dibujar()
  }
  class Pestaña
}
package "Núcleo" as core {
  class Parser {
    +parse()
  }
  class Buffer
}
Ventana *-- Pestaña
Pestaña --> Buffer
Buffer --> Parser : texto
@enduml
```
