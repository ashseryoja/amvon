if(WIN32)
  target_link_libraries(AmvonMediaAudio PUBLIC avrt d3d11 dxgi ole32 advapi32 windowsapp CoreMessaging)
elseif(APPLE)
  # Only for development: the browser uses the web engine of the system there.
  target_link_libraries(AmvonMediaAudio PUBLIC "-framework AppKit" "-framework WebKit")
  set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/Browser/WebPageMac.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc" SKIP_PRECOMPILE_HEADERS ON)
endif()
