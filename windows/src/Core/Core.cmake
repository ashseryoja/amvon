if(APPLE)
  set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/src/Core/SystemMac.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
  target_link_libraries(AmvonCore PUBLIC "-framework AppKit")
endif()
