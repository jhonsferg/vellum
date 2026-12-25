<div align="center">
  <img src="img/logo.svg" alt="logo" width="240">
  <h1>Proyecto de ejemplo</h1>
  <p><b>HTML centrado</b> con <a href="https://example.com">enlace</a> y <kbd>Ctrl</kbd>+<kbd>E</kbd></p>
  <p>
    <a href="otro.md"><img src="img/badge_build.svg" alt="build"></a>
    <a href="#licencia"><img src="img/badge_license.svg" alt="license"></a>
  </p>
</div>

[![build](img/badge_build.svg)](otro.md) [![license](img/badge_license.svg)](#licencia) Badges en Markdown, en línea con el texto.

## Badges remotos

[![CI](https://img.shields.io/badge/ci-passing-brightgreen)](https://example.com/ci) ![version](https://img.shields.io/badge/version-0.1.0-blue) ![estrellas](https://img.shields.io/badge/stars-%E2%98%85%20128-yellow)

## Estilos HTML

Texto <b>negrita</b>, <i>cursiva</i>, <u>subrayado</u>, <s>tachado</s>, <mark>marcado</mark>, H<sub>2</sub>O, x<sup>2</sup>, <code>código</code> y <kbd>Esc</kbd>.

<ul>
  <li>elemento HTML uno</li>
  <li>elemento <em>HTML</em> dos</li>
</ul>

<details>
<summary>Resumen desplegado</summary>
Contenido del detalle.
</details>

<p align="right">Alineado a la derecha</p>

## Imágenes

Imagen con ancho fijo en línea: <img src="img/paisaje.png" width="160"> y texto después.

![no existe](img/falta.png)

| Badge | Enlace |
|---|---|
| ![build](img/badge_build.svg) | [otro documento](otro.md#sección-destino) |

## Enlaces a ficheros

- [Otro documento](otro.md)
- [Otro documento, a una sección](otro.md#sección-destino)
- [Ruta con espacios](con%20espacios.md)
- [Carpeta con README](carpeta/)
- [Imagen en el visor del sistema](img/paisaje.png)
- [Ejecutable, que no debe abrirse](peligro.sh)
- [Esquema no permitido](javascript:alert(1))

## Licencia

MIT.
