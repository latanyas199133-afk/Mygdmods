# Loaded immediately after project(GeodeBindings). The bindings target is
# created later in this directory, so defer the property change until directory
# processing is complete. DEFER expects the binary directory, not source dir.
function(_groupfinder_disable_bindings_unity)
    if (TARGET GeodeBindings)
        set_target_properties(GeodeBindings PROPERTIES UNITY_BUILD OFF)
        message(STATUS "Group Finder: disabled GeodeBindings Unity compilation for Android64")
    endif()
endfunction()

cmake_language(DEFER DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" CALL _groupfinder_disable_bindings_unity)
