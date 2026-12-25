// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>

#include "render/gpu_choice.h"

using vellum::render::can_skip_nvidia;
using vellum::render::gpu_score;

TEST_CASE("La GPU de la pantalla gana a la discreta", "[gpu]") {
    constexpr auto screen = "AMD Radeon 740M Graphics";
    CHECK(gpu_score(screen, "AMD Radeon 740M Graphics", false) >
          gpu_score(screen, "NVIDIA GeForce RTX 4050 Laptop GPU", true));
}

TEST_CASE("Sin saber qué GPU maneja la pantalla se prefiere la discreta", "[gpu]") {
    CHECK(gpu_score("", "NVIDIA GeForce RTX 4050 Laptop GPU", true) >
          gpu_score("", "AMD Radeon 740M Graphics", false));
    // Un nombre vacío no cuenta como coincidencia.
    CHECK(gpu_score("", "", false) == 1);
}

TEST_CASE("El controlador de NVIDIA solo se omite si la pantalla es de otro", "[gpu]") {
    CHECK(can_skip_nvidia("AMD Radeon 740M Graphics"));
    CHECK(can_skip_nvidia("Intel(R) Iris(R) Xe Graphics"));
    CHECK_FALSE(can_skip_nvidia("NVIDIA GeForce RTX 4050 Laptop GPU"));
    CHECK_FALSE(can_skip_nvidia("Microsoft Basic Display Adapter"));
    CHECK_FALSE(can_skip_nvidia(""));
}
