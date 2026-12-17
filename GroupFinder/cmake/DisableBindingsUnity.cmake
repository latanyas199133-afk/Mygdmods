# Loaded immediately after project(GeodeBindings). The bindings target is
# created later in this directory, so defer target changes until directory
# processing is complete. DEFER expects the binary directory, not source dir.
function(_groupfinder_configure_android_bindings)
    if (TARGET GeodeBindings)
        # Avoid the upstream bindings Unity-build collision.
        set_target_properties(GeodeBindings PROPERTIES UNITY_BUILD ON)
        message(STATUS "Group Finder: enabled GeodeBindings Unity compilation after filtering platform-incompatible sources")

        # The Android bindings build must not compile the Windows-only Cocos
        # file. It redeclares init() against the Win32 header in the Android
        # NDK build and causes CCFileUtilsWin32.cpp to fail compilation.
        if (ANDROID OR CMAKE_SYSTEM_NAME STREQUAL "Android")
            get_target_property(_groupfinder_binding_sources GeodeBindings SOURCES)
            if (_groupfinder_binding_sources)
                set(_groupfinder_filtered_sources "")
                set(_groupfinder_removed_win32 FALSE)
                foreach(_source IN LISTS _groupfinder_binding_sources)
                    if (_source MATCHES "(^|[/\\\\])CCFileUtilsWin32\\.cpp$")
                        set(_groupfinder_removed_win32 TRUE)
                    else()
                        list(APPEND _groupfinder_filtered_sources "${_source}")
                    endif()
                endforeach()
                if (_groupfinder_removed_win32)
                    set_property(TARGET GeodeBindings PROPERTY SOURCES "${_groupfinder_filtered_sources}")
                    message(STATUS "Group Finder: excluded Windows-only CCFileUtilsWin32.cpp from Android bindings")
                else()
                    message(WARNING "Group Finder: CCFileUtilsWin32.cpp was not found in GeodeBindings sources")
                endif()
            endif()
        endif()
    endif()
endfunction()

cmake_language(DEFER DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" CALL _groupfinder_configure_android_bindings)
