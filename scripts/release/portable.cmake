# Only used by the portable builds. The Linux system loader must also
# be available at runtime alongside the installed GPU driver.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  add_library(vulkan SHARED IMPORTED GLOBAL)
  set_target_properties(vulkan PROPERTIES
    IMPORTED_LOCATION "${CMAKE_SYSROOT}/usr/lib/x86_64-linux-gnu/libvulkan.so.1"
    IMPORTED_SONAME "libvulkan.so.1")
  add_library(Vulkan::Loader ALIAS vulkan)
endif()

function(prepare_package)
  if(NOT TARGET town)
    return()
  endif()
  get_target_property(defs town COMPILE_DEFINITIONS)
  list(FILTER defs EXCLUDE REGEX "^TOWN_SHADER_DIR=")
  set_property(TARGET town PROPERTY COMPILE_DEFINITIONS "${defs}" "TOWN_SHADER_DIR=\"shaders\"")
  if(WIN32)
    target_compile_options(Jolt PUBLIC "$<$<COMPILE_LANGUAGE:CXX>:-includetype_traits>")
  endif()
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set_property(TARGET town PROPERTY SKIP_BUILD_RPATH TRUE)
    target_link_libraries(town PRIVATE dl m pthread)
  endif()
  if(APPLE)
    set_target_properties(town PROPERTIES
      MACOSX_BUNDLE_GUI_IDENTIFIER "com.github.axelhj.Claudinator"
      MACOSX_BUNDLE_BUNDLE_NAME "Peace-keeping at speed 3"
      MACOSX_BUNDLE_BUNDLE_VERSION "1"
      MACOSX_BUNDLE_SHORT_VERSION_STRING "1.0.0")
  endif()
endfunction()
cmake_language(DEFER CALL prepare_package)
