target_link_libraries(AmvonInterchange PUBLIC Qt6::Network Qt6::QuickDialogs2)
if(WIN32)
  target_link_libraries(AmvonInterchange PUBLIC shell32 ole32 user32 gdi32 shcore shlwapi windowsapp)
endif()
