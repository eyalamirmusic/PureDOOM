set(CMAKE_FOLDER Tests)

find_package(NanoTest REQUIRED)

# The window into the running simulation. A library of its own so every test
# binary links the same shim rather than recompiling it.
add_library(doom-sim-probe STATIC SimProbe.cpp SimProbe.h)

# eacp-core is named here rather than inherited: doom-engine links it PRIVATE,
# because it is the engine's own implementation choice. The tests use
# <eacp/Core/Utils/Environment.h> directly - Iwad.h sets DOOMWADDIR for
# TestMain, DemoReplay reads DOOM_UPDATE_GOLDENS - so they depend on it in
# their own right and say so.
target_link_libraries(doom-sim-probe PUBLIC doom-engine eacp-core)
target_include_directories(doom-sim-probe PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# The probe boots the engine with -config Tests/doom-tests.cfg. Without it,
# M_LoadDefaults reads the developer's own ~/.doomrc, and screenblocks alone
# (10 in a real config, 9 by default) changes every rendered frame - so the frame
# goldens would only agree with the machine that recorded them.
target_compile_definitions(doom-sim-probe PUBLIC
        PUREDOOM_TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

# NanoTest registers one ctest case per test and re-runs the binary with
# --test <name>, so each of these gets a fresh process and therefore a fresh
# Doom::initGame. That matters more than it sounds: the engine is a few hundred
# globals and a zone allocator, and tests that shared a process would have to be
# ordered by hand.
nano_add_executable(SimTests
        NO_MAIN
        SOURCES
        TestMain.cpp
        DemoReplay.h
        MenuReplay.h
        AutomapReplay.h
        FinaleReplay.h
        IntermissionReplay.h
        Sim/DemoTests.cpp
        Sim/WadTests.cpp
        Sim/LevelTests.cpp
        Sim/TextureTests.cpp
        Sim/ReplayTests.cpp
        Sim/ScenarioTests.cpp
        Sim/SaveGameTests.cpp
        Sim/OwnershipTests.cpp
        Sim/MenuTests.cpp
        Sim/AutomapTests.cpp
        Sim/FinaleTests.cpp
        Sim/CastCallTests.cpp
        Sim/IntermissionTests.cpp
        Port/GeometryTests.cpp
        Port/AutomapTests.cpp
        Port/WipeTests.cpp
        Port/GenmidiTests.cpp
        Port/OplTests.cpp
        Port/TouchTests.cpp
        ${CMAKE_SOURCE_DIR}/examples/EACP/EngineAccess.cpp
        ${CMAKE_SOURCE_DIR}/examples/EACP/TouchControls.cpp
        ${CMAKE_SOURCE_DIR}/examples/EACP/Genmidi.cpp
        ${CMAKE_SOURCE_DIR}/examples/EACP/OplPlayer.cpp
        TARGETS doom-sim-probe)

# The emulated OPL3. The music player is the one half of the audio path a test
# can drive - the chip is arithmetic, so it renders without a device - which is
# why the dependency is at the root rather than with the app.
#
# eacp-network is for the shareware IWAD, which is not in the repository:
# TestMain fetches it through OnlineResource (examples/EACP/Iwad.h, the same
# code the app runs) on the first test that boots, and every later process finds
# it on disk. It is built whatever PUREDOOM_BUILD_EACP_EXAMPLE says - Network is
# one of the modules eacp compiles before it stops at Graphics.
target_link_libraries(SimTests PRIVATE nuked-opl3 eacp-network)

# examples/EACP is otherwise ungated in the engine-only loop: with
# -DPUREDOOM_BUILD_EACP_EXAMPLE=OFF nothing builds the app, so an engine change can
# break EngineAccess.cpp - which includes the engine's headers directly - with every
# test still green. (CI builds the app on every row, but that is after the push.)
# Compiling it here makes that a build failure in the
# ordinary suite, and lets Port/GeometryTests drive the world-geometry builder
# headlessly. Only EngineAccess.cpp is reachable this way; the rest of the port is
# GPU-bound and still needs the app build.
target_include_directories(SimTests PRIVATE ${CMAKE_SOURCE_DIR}/examples/EACP)

# The arithmetic underneath the simulation. Pure functions over tables the engine
# ships with, so these boot nothing and are free to share a process - which is
# why they are their own binary rather than more cases in SimTests.
nano_add_executable(PrimitiveTests
        SOURCES
        Sim/PrimitiveTests.cpp
        Sim/MathTests.cpp
        Sim/EngineTests.cpp
        Sim/StateClusterTests.cpp
        Sim/GeometryTests.cpp
        Sim/CheatTests.cpp
        TARGETS doom-sim-probe)

# What a frame of world geometry costs the CPU. A benchmark, not a test: it
# asserts nothing, ctest never runs it, and its output is a number to read. It
# links the same headless EngineAccess.cpp SimTests does, so it needs no GPU -
# the only part of the real frame it cannot see is the upload, which is measured
# in the app.
#
# Build and run it in Release. A Debug figure is a measurement of the standard
# library's bounds checks.
add_executable(port-bench Bench/GeometryBench.cpp
        ${CMAKE_SOURCE_DIR}/examples/EACP/EngineAccess.cpp)

target_link_libraries(port-bench PRIVATE doom-sim-probe eacp-network)
target_include_directories(port-bench PRIVATE ${CMAKE_SOURCE_DIR}/examples/EACP)

# Re-records the goldens - one demo per process, because the engine only boots
# once. Run it when a change to the simulation was *intended*; the diff on
# Goldens/ is then the reviewable record of what it changed.
set(RECORD_GOLDENS_COMMANDS "")
foreach (case IN ITEMS
        demo1 demo2 demo3 wadDirectory menu automap finale intermissionFrames)
    list(APPEND RECORD_GOLDENS_COMMANDS
            COMMAND ${CMAKE_COMMAND} -E env DOOM_UPDATE_GOLDENS=1
            $<TARGET_FILE:SimTests> --test Sim/${case})
endforeach ()

add_custom_target(record-goldens
        ${RECORD_GOLDENS_COMMANDS}
        DEPENDS SimTests
        VERBATIM
        COMMENT "Re-recording DOOM simulation goldens")
