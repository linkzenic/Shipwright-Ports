# Preserve the renderer ABI while adding independent logical/physical HUD framebuffer dimensions.
find_package(Git REQUIRED)
set(screen_patches libultraship-dual-screen)
if(ANDROID)
    list(APPEND screen_patches libultraship-vulkan libultraship-map-alpha libultraship-android-frame-pacing)
elseif(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    list(APPEND screen_patches libultraship-duo-metal)
endif()
foreach(patch_name IN LISTS screen_patches)
    set(dual_render_patch "${CMAKE_CURRENT_LIST_DIR}/patches/${patch_name}.patch")
    set(dual_render_root "${CMAKE_SOURCE_DIR}/libultraship")
    execute_process(COMMAND "${GIT_EXECUTABLE}" apply --reverse --check "${dual_render_patch}"
        WORKING_DIRECTORY "${dual_render_root}" RESULT_VARIABLE dual_render_applied
        OUTPUT_QUIET ERROR_QUIET)
    if(NOT dual_render_applied EQUAL 0)
        execute_process(COMMAND "${GIT_EXECUTABLE}" apply --check "${dual_render_patch}"
            WORKING_DIRECTORY "${dual_render_root}" RESULT_VARIABLE dual_render_clean
            OUTPUT_QUIET ERROR_QUIET)
        if(NOT dual_render_clean EQUAL 0)
            message(FATAL_ERROR "Dual-screen renderer patch ${patch_name} does not match libultraship; preserve local changes and review the dependency.")
        endif()
        execute_process(COMMAND "${GIT_EXECUTABLE}" apply "${dual_render_patch}"
            WORKING_DIRECTORY "${dual_render_root}" RESULT_VARIABLE dual_render_result)
        if(NOT dual_render_result EQUAL 0)
            message(FATAL_ERROR "Could not apply dual-screen renderer support")
        endif()
    endif()
endforeach()
