# What makes Amvon.exe a program of Windows: icon, version, description, manifest.
if(WIN32)
  configure_file(${CMAKE_CURRENT_LIST_DIR}/Amvon.rc.in ${CMAKE_BINARY_DIR}/generated/Amvon.rc @ONLY)
  target_sources(Amvon PRIVATE ${CMAKE_BINARY_DIR}/generated/Amvon.rc ${CMAKE_CURRENT_LIST_DIR}/Amvon.manifest)
  set_source_files_properties(${CMAKE_BINARY_DIR}/generated/Amvon.rc PROPERTIES INCLUDE_DIRECTORIES ${CMAKE_CURRENT_LIST_DIR})
  target_link_libraries(Amvon PRIVATE dwmapi shell32 user32)
endif()
