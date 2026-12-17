# This file is loaded immediately after the Geode bindings' project() call.
# Defer until the bindings target exists, then disable its Unity compilation.
# Some current Android64 binding sources include platform-specific headers that
# collide when combined into Unity translation units.
function(_groupfinder_disable_bindings_unity)
    if (TARGET GeodeBindings)
        set_target_properties(GeodeBindings PROPERTIES UNITY_BUILD OFF)
    endif()
endfunction()

cmake_language(DEFER DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" CALL _groupfinder_disable_bindings_unity)
