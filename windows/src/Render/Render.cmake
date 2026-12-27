# Outputs draw some layers into a picture first (QQuickShaderEffectSource) and read frames back (QRhi).
find_package(Qt6 REQUIRED COMPONENTS GuiPrivate QuickPrivate)
target_link_libraries(AmvonRender PUBLIC Qt6::GuiPrivate Qt6::QuickPrivate)
# Pictures that only the system can read (SystemPictureWin.cpp), names of all fonts (FontbookWin.cpp).
if(WIN32)
  target_link_libraries(AmvonRender PUBLIC windowscodecs ole32 uuid dwrite)
endif()
