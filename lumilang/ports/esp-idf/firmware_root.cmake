# LUMILANG_FIRMWARE_ROOT: the firmware tree that holds this engine, found by walking up to its tools/fetchdep.cmake. A build may
# reach the engine through the firmware's lumilang link or, as idf.py resolves a project folder, by its real path inside the
# lumilang-engine submodule; a fixed ../ count is right for only one of them.
set(LUMILANG_FIRMWARE_ROOT "")
set(lumilang_walk "${CMAKE_CURRENT_LIST_DIR}")
while(NOT LUMILANG_FIRMWARE_ROOT)
    get_filename_component(lumilang_parent "${lumilang_walk}" DIRECTORY)
    if(lumilang_parent STREQUAL lumilang_walk)
        message(FATAL_ERROR "lumilang: no firmware tree (tools/fetchdep.cmake) above ${CMAKE_CURRENT_LIST_DIR}")
    endif()
    set(lumilang_walk "${lumilang_parent}")
    if(EXISTS "${lumilang_walk}/tools/fetchdep.cmake")
        set(LUMILANG_FIRMWARE_ROOT "${lumilang_walk}")
    endif()
endwhile()
