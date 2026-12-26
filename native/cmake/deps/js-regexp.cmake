# quickjs-ng v0.18.0 (MIT). Fetch only the standalone regexp engine and Unicode
# tables. Check all seven inputs on each configure, including offline builds.
function(anatomia_quickjs_regexp)
  set(revision d7215b0ad3fc2c562e8317fd9bca058fd4863804)
  set(root "${FETCHCONTENT_BASE_DIR}/quickjs-${revision}")
  if(FETCHCONTENT_SOURCE_DIR_QUICKJS)
    set(root "${FETCHCONTENT_SOURCE_DIR_QUICKJS}")
  endif()
  set(pins
    libregexp.c         af13e996abb1767fe0cdfda123c45b811d53688d403a2ac47142e97bf79f1fae
    libunicode.c        c4724e77ec5f122373d2635b6d481cfb5d96024a38453a54a0830007c4b5f3c9
    libregexp.h         53ff95a038f7001b752c455d195d998e2955f0ae4ed62a002c13eca798db3ceb
    libunicode.h        ad13f66aaea3fab1616e84b9c048f2a315e1bdbab628b966617a7a3e55bcba2b
    libregexp-opcode.h  2a98d646089f3a72f25480116297c5fdb5b28fd9f815447273951f4ade4a115e
    libunicode-table.h  5840a921ac11664b505ee37b1219f518fff2a04972fe848b4bdf1e85c5a0bd83
    cutils.h             dffec8bea17f08108da5a91c1178804754698bbbb6202dc100268e78e8c5b770)
  while(pins)
    list(POP_FRONT pins name hash)
    set(path "${root}/${name}")
    if(NOT EXISTS "${path}" AND NOT FETCHCONTENT_SOURCE_DIR_QUICKJS AND NOT FETCHCONTENT_FULLY_DISCONNECTED)
      file(MAKE_DIRECTORY "${root}")
      file(DOWNLOAD "https://raw.githubusercontent.com/quickjs-ng/quickjs/${revision}/${name}"
        "${path}.part" EXPECTED_HASH "SHA256=${hash}" TLS_VERIFY ON TIMEOUT 120)
      file(RENAME "${path}.part" "${path}")
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${path}")
    file(SHA256 "${path}" actual)
    if(NOT actual STREQUAL hash)
      message(FATAL_ERROR "Unexpected quickjs-ng input: ${path}")
    endif()
  endwhile()
  add_library(quickjs_regexp STATIC "${root}/libregexp.c" "${root}/libunicode.c")
  target_include_directories(quickjs_regexp SYSTEM PUBLIC "${root}")
  lorica_harden_target(quickjs_regexp)
  if(LUDIARS_CXX_SANITIZE STREQUAL "asan-ubsan")
    ludiars_cxx_enable_sanitizers(quickjs_regexp)
  endif()
endfunction()
anatomia_quickjs_regexp()
