if(NOT TARGET ICU::uc)
  find_package(ICU REQUIRED COMPONENTS uc)
endif()

anatomia_add_library(fs git_ignore.cpp repo_path.cpp source_extensions.cpp walk.cpp)
target_link_libraries(anatomia_fs PRIVATE ICU::uc)
target_sources(anatomia_fs PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES git_ignore.hpp repo_path.hpp source_extensions.hpp walk.hpp)
