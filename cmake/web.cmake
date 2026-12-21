# Browser build (Emscripten, WebAssembly). docs/WEBDEV.md.
# Included after add_subdirectory(tools/psyz/psyz) when SOTN_WEB is ON.
#
# psyz links every module statically (PSYZ_STATIC_MODULES) with GNU ld -r,
# objcopy and objdump. Wasm objects have none of those edits, so the two
# psyz functions below are replaced: tools/web/wasm_link.py does the
# pre-link, and the host link goes through its signature fix in place of the
# GNU ld error parser (vita_link_launcher.cmake).

get_filename_component(SOTN_WASM_LD "${CMAKE_C_COMPILER}" DIRECTORY)
set(SOTN_WASM_LD "${SOTN_WASM_LD}/../bin/wasm-ld")
set(SOTN_WASM_LINK "${CMAKE_SOURCE_DIR}/tools/web/wasm_link.py")

function(psyz_vita_module target)
    cmake_parse_arguments(ARG "" "HOST" "SOURCES" ${ARGN})
    add_library(${target} OBJECT ${ARG_SOURCES} ${PSYZ_MODULE_GLUE})
    target_include_directories(${target} PRIVATE ${PSYZ_MODULE_INCLUDE_DIR})
    target_compile_definitions(${target} PRIVATE PSYZ_MODULE_NAME="${target}")
    if(NOT ARG_HOST)
        return()
    endif()
    set(_dir "${CMAKE_CURRENT_BINARY_DIR}/psyz_vita_ovl")
    set(_obj "${_dir}/${target}.o")
    set(_entry "${_dir}/${target}_entry.c")
    set(_rsp "${_dir}/${target}.objs")
    file(GENERATE OUTPUT "${_rsp}"
        CONTENT "$<JOIN:$<TARGET_OBJECTS:${target}>,\n>\n")
    add_custom_command(
        OUTPUT "${_obj}" "${_entry}"
        COMMAND "${SOTN_PYTHON3}" "${SOTN_WASM_LINK}" ovl ${target} "${_rsp}"
                "${_obj}" "${_entry}" "${PSYZ_VITA_MODULE_HEADER}"
                "${SOTN_WASM_LD}" "${CMAKE_C_COMPILER}"
        DEPENDS ${target} $<TARGET_OBJECTS:${target}> "${_rsp}"
                "${SOTN_WASM_LINK}"
        COMMENT "Pre-linking wasm overlay ${target}"
        VERBATIM
        COMMAND_EXPAND_LISTS)
    set_source_files_properties("${_obj}" PROPERTIES
        EXTERNAL_OBJECT TRUE GENERATED TRUE)
    set_source_files_properties("${_entry}" PROPERTIES GENERATED TRUE)
    target_sources(${ARG_HOST} PRIVATE "${_obj}" "${_entry}")
    set_property(TARGET ${ARG_HOST} APPEND PROPERTY PSYZ_VITA_MODULES ${target})
endfunction()

function(psyz_vita_host_exports target)
    set_property(TARGET ${target} PROPERTY RULE_LAUNCH_LINK
        "${SOTN_PYTHON3} ${SOTN_WASM_LINK} link ${CMAKE_CURRENT_BINARY_DIR}/sigfix ${CMAKE_C_COMPILER} --")
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${SOTN_WASM_LINK}")
    cmake_language(EVAL CODE
        "cmake_language(DEFER CALL psyz_vita_emit_registry [[${target}]])")
endfunction()

# sotn_web_configure(<host target>): build/web/index.js + index.wasm, loaded
# by web/index.html through tools/web/serve.py.
function(sotn_web_configure target)
    target_sources(${target} PRIVATE src/pc/web.c src/pc/web_bridge.c)
    set_target_properties(${target} PROPERTIES OUTPUT_NAME "index" SUFFIX ".js")
    target_link_options(${target} PRIVATE
        "-O2"
        "--profiling-funcs" # function names in a trap's stack
        "-sASYNCIFY"
        # PS1 code calls through pointers of another type (g_api without
        # prototypes, entity update tables); wasm traps on that
        "-sEMULATE_FUNCTION_POINTER_CASTS=1"
        "-sASYNCIFY_STACK_SIZE=1048576"
        "-sALLOW_MEMORY_GROWTH=1"
        "-sINITIAL_MEMORY=268435456"
        "-sSTACK_SIZE=4194304"
        "-sMIN_WEBGL_VERSION=2"
        "-sMAX_WEBGL_VERSION=2"
        "-sENVIRONMENT=web"
        "-sFORCE_FILESYSTEM=1"
        "-sEXIT_RUNTIME=0"
        "-sASSERTIONS=1"
        # a module may name a symbol the host lacks: on the PC that module
        # fails only when it is opened; here the call traps
        "-sERROR_ON_UNDEFINED_SYMBOLS=0"
        "-sWARN_ON_UNDEFINED_SYMBOLS=0"
        "-sEXPORTED_FUNCTIONS=_main,_malloc,_free"
        "-sEXPORTED_RUNTIME_METHODS=FS,ccall,cwrap,UTF8ToString,stringToUTF8,lengthBytesUTF8,HEAPU8,HEAP16,HEAPU16,HEAP32,HEAPU32,callMain"
        # game data comes from the dev server on the first open (web.c)
        "-Wl,--wrap=fopen"
        "-Wl,--wrap=open")
endfunction()
