add_executable(oneui_remote_component_gallery
    main.cpp
)

target_link_libraries(oneui_remote_component_gallery
    PRIVATE
        oneui
)

target_compile_definitions(oneui_remote_component_gallery
    PRIVATE
        UNICODE
        _UNICODE
)

if(WIN32)
    add_custom_command(TARGET oneui_remote_component_gallery POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:oneui> $<TARGET_FILE_DIR:oneui_remote_component_gallery>)
endif()

if(MINGW)
    target_link_options(oneui_remote_component_gallery
        PRIVATE
            -static-libgcc
            -static-libstdc++
    )
    target_link_libraries(oneui_remote_component_gallery
        PRIVATE
            -Wl,-Bstatic
            winpthread
            -Wl,-Bdynamic
    )
endif()
