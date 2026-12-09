# The web build of PureDoomEACP: included from examples/EACP/CMakeLists.txt
# under Emscripten only. docs/BUILD.md, "The web build", is the account.

# A page cannot download the IWAD into Application Support the way Iwad.h does
# natively, so the build fetches the same file from the same URL, checks it is
# the copy every golden describes, and embeds it in the program's file system.
# It is fetched once per build directory; a copy already there with the right
# hash is kept.
set(PUREDOOM_WEB_IWAD_URL
        "https://raw.githubusercontent.com/Daivuk/PureDOOM/master/doom1.wad")
set(PUREDOOM_WEB_IWAD_SHA1 "5b2e249b9c5133ec987b3ea77596381dc0d6bc1d")
set(PUREDOOM_WEB_IWAD "${CMAKE_BINARY_DIR}/iwad/doom1.wad")

if (EXISTS "${PUREDOOM_WEB_IWAD}")
    file(SHA1 "${PUREDOOM_WEB_IWAD}" existing_iwad_sha1)
endif ()

if (NOT existing_iwad_sha1 STREQUAL PUREDOOM_WEB_IWAD_SHA1)
    message(STATUS "PureDOOM: fetching the shareware IWAD for the web build")
    file(DOWNLOAD "${PUREDOOM_WEB_IWAD_URL}" "${PUREDOOM_WEB_IWAD}"
            EXPECTED_HASH SHA1=${PUREDOOM_WEB_IWAD_SHA1}
            TLS_VERIFY ON
            STATUS iwad_status)
    list(GET iwad_status 0 iwad_code)

    if (NOT iwad_code EQUAL 0)
        list(GET iwad_status 1 iwad_message)
        message(FATAL_ERROR "PureDOOM: could not fetch ${PUREDOOM_WEB_IWAD_URL}: "
                "${iwad_message}")
    endif ()
endif ()

# Where the IWAD sits in the in-memory file system; Iwad.h points DOOMWADDIR
# at it. --embed-file rather than --preload-file: it goes into the wasm, which
# eacp's single-file link puts into the .js, so the page still loads one script
# and fetches nothing else.
set(PUREDOOM_WEB_IWAD_DIR "/doom")
target_compile_definitions(PureDoomEACP PRIVATE
        PUREDOOM_WEB_IWAD_DIR="${PUREDOOM_WEB_IWAD_DIR}")
target_link_options(PureDoomEACP PRIVATE
        "SHELL:--embed-file \"${PUREDOOM_WEB_IWAD}@${PUREDOOM_WEB_IWAD_DIR}/doom1.wad\"")
set_property(TARGET PureDoomEACP APPEND PROPERTY LINK_DEPENDS "${PUREDOOM_WEB_IWAD}")

# eacp's link settings, its generic page (PureDoomEACP.html) and its
# PureDoomEACP-run target, as an eacp_add_app gets on the web.
eacp_web_executable(PureDoomEACP
        DESCRIPTION "DOOM on eacp's WebGPU, input and MakeASound's Web Audio.")

# The page the site deploys: the game's canvas filling the window, rather than
# eacp's generic page with its header and output pane. puredoom-web lays out
# <build>/web-site as a static site - index.html beside PureDoomEACP.js - which
# is what the Pages workflow uploads.
set(PUREDOOM_WEB_SITE "${CMAKE_BINARY_DIR}/web-site")
set(PUREDOOM_WEB_FILES "$<TARGET_FILE:PureDoomEACP>")

if (NOT EACP_WEB_SINGLE_FILE)
    list(APPEND PUREDOOM_WEB_FILES
            "$<TARGET_FILE_DIR:PureDoomEACP>/$<TARGET_FILE_BASE_NAME:PureDoomEACP>.wasm")
endif ()

add_custom_target(puredoom-web
        COMMAND "${CMAKE_COMMAND}" -E rm -rf "${PUREDOOM_WEB_SITE}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${PUREDOOM_WEB_SITE}"
        COMMAND "${CMAKE_COMMAND}" -E copy
        "${CMAKE_CURRENT_LIST_DIR}/index.html" "${PUREDOOM_WEB_SITE}/index.html"
        COMMAND "${CMAKE_COMMAND}" -E copy ${PUREDOOM_WEB_FILES} "${PUREDOOM_WEB_SITE}"
        COMMENT "Laying out the PureDOOM web site in ${PUREDOOM_WEB_SITE}"
        VERBATIM)
add_dependencies(puredoom-web PureDoomEACP)
