# Match vcpkg's native x64-linux triplet. Only compiler caching differs.
set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE static)
set(VCPKG_CMAKE_SYSTEM_NAME Linux)

# Meson ports (notably HarfBuzz) specify absolute compiler paths and do not
# inherit CMake's compiler launchers. Layer a native file over their generated
# configuration, keeping the original compile/link options and compiler ABI.
set(VCPKG_MESON_NATIVE_FILE "${CMAKE_CURRENT_LIST_DIR}/../meson-ccache.ini")
