function(anatomia_configure_target target)
  target_link_libraries(${target} PUBLIC ludiars_cxx_usage PRIVATE ludiars_cxx_warnings)
  target_include_directories(${target} PUBLIC "${PROJECT_SOURCE_DIR}/src")
  ludiars_cxx_mark_warnings_compliant(${target})
  ludiars_cxx_mark_logic_layer(${target})
  lorica_harden_target(${target})
endfunction()

# Celeritas needs the Lorica contract runtime, a shared library. Windows looks for it beside the
# executable and otherwise stops the process at start.
function(anatomia_place_runtime target)
  if(WIN32)
    set(runtime_dlls "$<TARGET_RUNTIME_DLLS:${target}>")
    add_custom_command(TARGET ${target} POST_BUILD COMMAND_EXPAND_LISTS VERBATIM
      COMMAND "$<$<BOOL:${runtime_dlls}>:${CMAKE_COMMAND};-E;copy_if_different;${runtime_dlls};$<TARGET_FILE_DIR:${target}>>")
  endif()
endfunction()

# A layer can supply sources here or via target_sources in its own CMakeLists.txt.
function(anatomia_add_library layer)
  set(target "anatomia_${layer}")
  add_library(${target} STATIC ${ARGN})
  anatomia_configure_target(${target})
  target_link_libraries(${target} PUBLIC anatomia_types)
  set_property(GLOBAL APPEND PROPERTY ANATOMIA_LAYERS ${target})
endfunction()

# Watch directory membership, including additions not yet tracked by Git.
# Enumerate only direct children. Target sources remain explicit in each layer.
function(anatomia_entries output directory)
  if(NOT IS_DIRECTORY "${directory}")
    get_filename_component(parent "${directory}" DIRECTORY)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${parent}")
    set(${output} "" PARENT_SCOPE)
    return()
  endif()
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${directory}")
  # Read literal names, regardless of the caller's directory display settings.
  if(CMAKE_HOST_WIN32)
    # Enumerate the process working directory literally and write UTF-8 with LF separators.
    # Keep the script constant so paths never need to be parsed as PowerShell code.
    execute_process(
      COMMAND "$ENV{SystemRoot}/System32/WindowsPowerShell/v1.0/powershell.exe"
        -NoLogo -NoProfile -NonInteractive -Command
        [=[$ErrorActionPreference = 'Stop'; [Console]::OutputEncoding = [System.Text.UTF8Encoding]::new($false); foreach ($entry in [IO.Directory]::GetFileSystemEntries([Environment]::CurrentDirectory)) { [Console]::Write([IO.Path]::GetFileName($entry) + [char]10) }]=]
      WORKING_DIRECTORY "${directory}" ENCODING UTF-8
      COMMAND_ERROR_IS_FATAL ANY OUTPUT_VARIABLE entries)
  else()
    execute_process(COMMAND /bin/ls -1A --quoting-style=literal
      WORKING_DIRECTORY "${directory}" COMMAND_ERROR_IS_FATAL ANY OUTPUT_VARIABLE entries)
  endif()
  if(entries MATCHES ";")
    message(FATAL_ERROR "Cannot represent a semicolon in a CMake list of entries in ${directory}")
  endif()
  string(REPLACE "\n" ";" entries "${entries}")
  list(FILTER entries EXCLUDE REGEX "^$")
  foreach(entry IN LISTS entries)
    if(NOT EXISTS "${directory}/${entry}" AND NOT IS_SYMLINK "${directory}/${entry}")
      message(FATAL_ERROR "Invalid directory entry in ${directory}: ${entry}")
    endif()
  endforeach()
  list(SORT entries)
  set(${output} "${entries}" PARENT_SCOPE)
endfunction()

function(anatomia_add_layers root)
  set(layers)
  foreach(group IN ITEMS "." common domains knowledge web)
    get_filename_component(parent "${root}/${group}" ABSOLUTE)
    anatomia_entries(children "${parent}")
    foreach(child IN LISTS children)
      set(directory "${parent}/${child}")
      if(IS_DIRECTORY "${directory}" AND NOT IS_SYMLINK "${directory}")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${directory}")
        if(EXISTS "${directory}/CMakeLists.txt")
          list(APPEND layers "${directory}")
        endif()
      endif()
    endforeach()
  endforeach()
  list(SORT layers)
  foreach(directory IN LISTS layers)
    add_subdirectory("${directory}")
  endforeach()
endfunction()
