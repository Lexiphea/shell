# Version
add_executable(version version.cpp)
target_compile_definitions(version PRIVATE
    PROJECT_NAME="${PROJECT_NAME}"
    VERSION="${VERSION}"
    GIT_REVISION="${GIT_REVISION}"
    DISTRIBUTOR="${DISTRIBUTOR}"
)
install(TARGETS version DESTINATION "${INSTALL_LIBDIR}")

# Launcher calculator, run on demand by the plugin's Soulver singleton. Loads libSoulverWrapper.so at runtime
add_executable(caelestia-soulver soulver-helper.cpp)
target_link_libraries(caelestia-soulver PRIVATE ${CMAKE_DL_LIBS})
install(TARGETS caelestia-soulver DESTINATION "${INSTALL_LIBDIR}")
