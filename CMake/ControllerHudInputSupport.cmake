# Keep per-controller HUD input helpers reproducible at the shared dependency pin.
find_package(Git REQUIRED)
set(hud_input_patch "${CMAKE_CURRENT_LIST_DIR}/patches/libultraship-hud-bindings.patch")
set(hud_input_root "${CMAKE_SOURCE_DIR}/libultraship")
execute_process(COMMAND "${GIT_EXECUTABLE}" apply --reverse --check "${hud_input_patch}"
    WORKING_DIRECTORY "${hud_input_root}" RESULT_VARIABLE hud_input_applied
    OUTPUT_QUIET ERROR_QUIET)
if(NOT hud_input_applied EQUAL 0)
    execute_process(COMMAND "${GIT_EXECUTABLE}" apply --check "${hud_input_patch}"
        WORKING_DIRECTORY "${hud_input_root}" RESULT_VARIABLE hud_input_clean
        OUTPUT_QUIET ERROR_QUIET)
    if(NOT hud_input_clean EQUAL 0)
        message(FATAL_ERROR "Controller HUD input patch does not match libultraship; preserve local changes and review the dependency.")
    endif()
    execute_process(COMMAND "${GIT_EXECUTABLE}" apply "${hud_input_patch}"
        WORKING_DIRECTORY "${hud_input_root}" RESULT_VARIABLE hud_input_result)
    if(NOT hud_input_result EQUAL 0)
        message(FATAL_ERROR "Could not apply controller HUD input support")
    endif()
endif()
