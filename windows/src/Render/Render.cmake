# Outputs draw some layers into a picture first (QQuickShaderEffectSource) and read frames back (QRhi).
find_package(Qt6 REQUIRED COMPONENTS GuiPrivate QuickPrivate)
target_link_libraries(AmvonRender PUBLIC Qt6::GuiPrivate Qt6::QuickPrivate)
