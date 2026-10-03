# ============================================================================
# e3d — engine 3D por rasterização em software
# Build de HOST (macOS / Linux / Windows). O alvo ESP32 usa o build do ESP-IDF,
# em engine/esp32/, que registra ESTAS MESMAS fontes como componente. Não há
# código duplicado entre os dois: só o backend muda.
# ============================================================================
cmake_minimum_required(VERSION 3.20)
project(e3d LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    # -O2 é a variável de controle do experimento (documento, §4.5.3). RelWithDebInfo
    # usa -O2 e mantém símbolos, então o que se mede aqui casa com o do alvo.
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "" FORCE)
endif()

option(E3D_BUILD_TESTS "Compila a suíte de testes" ON)
option(E3D_BUILD_DEMO  "Compila o viewer SDL2"     ON)

# ---------------------------------------------------------------------------
# Avisos: o núcleo roda em hardware onde um overflow silencioso vira um bug de
# renderização impossível de localizar. Erros de conversão são especialmente
# relevantes com ponto fixo (F1b), onde int16/int32/int64 se misturam.
# ---------------------------------------------------------------------------
add_library(e3d_warnings INTERFACE)
if(MSVC)
    target_compile_options(e3d_warnings INTERFACE /W4)
else()
    target_compile_options(e3d_warnings INTERFACE
        -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
endif()

# ---------------------------------------------------------------------------
# Restrições do alvo embarcado, espelhadas no host.
# Sem exceções e sem RTTI porque o tamanho do binário é métrica do experimento
# (R3) e porque nada no núcleo lança. Espelhar no host faz uma dependência
# acidental de exceções aparecer aqui, e não só ao portar para o ESP32.
#
# Aplicado explicitamente, alvo a alvo, e NUNCA de forma transitiva: a suíte de
# testes é artefato de host, nunca embarca, e o doctest precisa de exceções para
# que REQUIRE consiga abortar o caso de teste. Sem isso, um REQUIRE que falha
# vira um CHECK e o teste segue executando sobre estado inválido.
# ---------------------------------------------------------------------------
add_library(e3d_embedded_flags INTERFACE)
if(NOT MSVC)
    target_compile_options(e3d_embedded_flags INTERFACE -fno-exceptions -fno-rtti)
endif()

# ---------------------------------------------------------------------------
# e3d_core — o núcleo portável. Não conhece plataforma nenhuma.
# ---------------------------------------------------------------------------
add_library(e3d_core STATIC
    src/assert_host.cpp
)
target_include_directories(e3d_core PUBLIC include)
target_link_libraries(e3d_core PRIVATE e3d_embedded_flags e3d_warnings)
target_compile_definitions(e3d_core PUBLIC
    $<$<CONFIG:Debug>:E3D_DEBUG=1>
    $<$<CONFIG:RelWithDebInfo>:E3D_DEBUG=1>
)

# ---------------------------------------------------------------------------
# e3d_headless — backend sem janela. Base dos testes golden e do CI.
# ---------------------------------------------------------------------------
add_library(e3d_headless STATIC
    backends/headless/headless_display.cpp
    backends/headless/ppm.cpp
)
target_include_directories(e3d_headless PUBLIC backends)
target_link_libraries(e3d_headless PUBLIC e3d_core PRIVATE e3d_embedded_flags e3d_warnings)

# ---------------------------------------------------------------------------
# e3d_sdl2 — backend de desenvolvimento.
# ---------------------------------------------------------------------------
find_package(SDL2 QUIET)
if(NOT SDL2_FOUND)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(SDL2 IMPORTED_TARGET sdl2)
    endif()
endif()

set(E3D_HAVE_SDL2 FALSE)
if(TARGET SDL2::SDL2 OR TARGET PkgConfig::SDL2 OR SDL2_FOUND)
    set(E3D_HAVE_SDL2 TRUE)
endif()

if(E3D_HAVE_SDL2)
    add_library(e3d_sdl2 STATIC
        backends/sdl2/sdl_display.cpp
        backends/sdl2/sdl_clock.cpp
        backends/sdl2/sdl_input.cpp
    )
    target_include_directories(e3d_sdl2 PUBLIC backends)
    target_link_libraries(e3d_sdl2 PUBLIC e3d_core PRIVATE e3d_embedded_flags e3d_warnings)

    if(TARGET SDL2::SDL2)
        target_link_libraries(e3d_sdl2 PUBLIC SDL2::SDL2)
    elseif(TARGET PkgConfig::SDL2)
        target_link_libraries(e3d_sdl2 PUBLIC PkgConfig::SDL2)
    else()
        target_include_directories(e3d_sdl2 PUBLIC ${SDL2_INCLUDE_DIRS})
        target_link_libraries(e3d_sdl2 PUBLIC ${SDL2_LIBRARIES})
    endif()
else()
    message(STATUS "e3d: SDL2 não encontrado — o viewer não será compilado")
endif()

# ---------------------------------------------------------------------------
# apps
# ---------------------------------------------------------------------------
if(E3D_BUILD_DEMO AND E3D_HAVE_SDL2)
    add_executable(e3d_demo apps/demo/main.cpp)
    target_link_libraries(e3d_demo PRIVATE e3d_sdl2 e3d_headless e3d_embedded_flags e3d_warnings)

    # O fator "aritmética" é escolhido em tempo de compilação, não por argumento:
    # é assim que o binário de medição funciona (documento, §4.7). Um segundo
    # executável permite comparar os dois caminhos lado a lado.
    add_executable(e3d_demo_fixed apps/demo/main.cpp)
    target_compile_definitions(e3d_demo_fixed PRIVATE E3D_DEMO_FIXED=1)
    target_link_libraries(e3d_demo_fixed
        PRIVATE e3d_sdl2 e3d_headless e3d_embedded_flags e3d_warnings)
endif()

# Qualidade visual das 32 configurações, medida no host sobre a órbita completa.
# Não depende do SDL2: renderiza no backend headless e escreve um CSV.
add_executable(e3d_qualidade apps/qualidade/main.cpp)
target_link_libraries(e3d_qualidade PRIVATE e3d_headless e3d_embedded_flags e3d_warnings)

# ---------------------------------------------------------------------------
# testes
# ---------------------------------------------------------------------------
if(E3D_BUILD_TESTS)
    enable_testing()

    add_library(doctest INTERFACE)
    target_include_directories(doctest INTERFACE third_party/doctest)

    add_executable(e3d_tests
        tests/support/test_main.cpp
        tests/unit/test_color.cpp
        tests/unit/test_framebuffer.cpp
        tests/unit/test_band_renderer.cpp
        tests/unit/test_angle.cpp
        tests/unit/test_vec.cpp
        tests/unit/test_transform.cpp
        tests/unit/test_geometry.cpp
        tests/unit/test_line.cpp
        tests/unit/test_raster.cpp
        tests/unit/test_visibility.cpp
        tests/unit/test_light.cpp
        tests/unit/test_fixed.cpp
        tests/golden/test_golden.cpp
        tests/golden/test_golden_cube.cpp
        tests/golden/test_golden_solid.cpp
        tests/golden/test_golden_visibility.cpp
        tests/golden/test_golden_shading.cpp
        tests/golden/test_golden_scenes.cpp
        tests/golden/test_golden_fixed.cpp
    )
    target_include_directories(e3d_tests PRIVATE tests)
    # Sem e3d_embedded_flags aqui, de propósito: o doctest precisa de exceções.
    # Ligar objetos compilados com e sem -fno-exceptions é legítimo — a opção é
    # de geração de código por unidade de tradução, e nada no núcleo lança.
    # e3d_core vem transitivamente por e3d_headless; listá-lo de novo faria o
    # linker reclamar de biblioteca duplicada.
    target_link_libraries(e3d_tests PRIVATE e3d_headless doctest e3d_warnings)

    set(E3D_ARTIFACT_DIR "${CMAKE_CURRENT_BINARY_DIR}/test-artifacts")
    file(MAKE_DIRECTORY "${E3D_ARTIFACT_DIR}")
    # Caminhos absolutos para que a suíte rode de qualquer diretório de trabalho.
    target_compile_definitions(e3d_tests PRIVATE
        E3D_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/golden/data"
        E3D_ARTIFACT_DIR="${E3D_ARTIFACT_DIR}"
    )

    add_test(NAME e3d_tests COMMAND e3d_tests)
endif()

# ---------------------------------------------------------------------------
message(STATUS "e3d: build=${CMAKE_BUILD_TYPE} sdl2=${E3D_HAVE_SDL2} testes=${E3D_BUILD_TESTS}")
