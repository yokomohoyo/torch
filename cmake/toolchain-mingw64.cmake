# Cross-compile Windows binaries on Linux with MinGW-w64 (posix threads).
#   cmake -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw64.cmake \
#         -DTORCH_WIN_LIBS=/path/to/mingw64
# TORCH_WIN_LIBS holds include/, lib/ and bin/ of the dependencies, for example
# unpacked MSYS2 mingw64 packages.
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_C_COMPILER x86_64-w64-mingw32-gcc-posix)
set(CMAKE_CXX_COMPILER x86_64-w64-mingw32-g++-posix)
set(CMAKE_RC_COMPILER x86_64-w64-mingw32-windres)

set(TORCH_WIN_LIBS "" CACHE PATH "Prefix of the Windows dependencies")
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES TORCH_WIN_LIBS)
set(CMAKE_FIND_ROOT_PATH ${TORCH_WIN_LIBS} /usr/x86_64-w64-mingw32)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
if(TORCH_WIN_LIBS)
  get_filename_component(TORCH_WIN_SYSROOT "${TORCH_WIN_LIBS}" DIRECTORY)
  set(ENV{PKG_CONFIG_LIBDIR} "${TORCH_WIN_LIBS}/lib/pkgconfig")
  set(ENV{PKG_CONFIG_SYSROOT_DIR} "${TORCH_WIN_SYSROOT}")
endif()
