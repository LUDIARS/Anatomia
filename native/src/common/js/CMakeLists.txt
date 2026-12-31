anatomia_add_library(js gzip.cpp json_diagnostic.cpp node_path.cpp object.cpp regex.cpp regex_syntax.cpp regex_syntax.hpp text.cpp)
target_link_libraries(anatomia_js PRIVATE quickjs_regexp ICU::uc ICU::i18n ZLIB::ZLIB)
target_sources(anatomia_js PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES gzip.hpp json_diagnostic.hpp node_path.hpp object.hpp regex.hpp text.hpp)
ludiars_cxx_enable_strict_warnings(anatomia_js)
if(LUDIARS_CXX_SANITIZE STREQUAL "asan-ubsan")
  ludiars_cxx_enable_sanitizers(anatomia_js IMPLICIT_CONVERSION UNSIGNED_INTEGER_OVERFLOW)
endif()
