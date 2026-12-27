# Corrected outputs use the pictures of layers (QQuickShaderEffectSource); signals are drawn and read back by themselves (QRhi).
find_package(Qt6 REQUIRED COMPONENTS GuiPrivate QuickPrivate)
target_link_libraries(AmvonScreens PUBLIC Qt6::GuiPrivate Qt6::QuickPrivate)
if(WIN32)
  target_link_libraries(AmvonScreens PUBLIC user32 dwmapi ole32 uuid)
endif()
