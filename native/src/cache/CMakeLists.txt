anatomia_add_library(cache_redis redis_client.cpp)
target_link_libraries(anatomia_cache_redis PRIVATE Lapilli::net lapilli_boost)

anatomia_add_library(cache cost_estimate.cpp embedding.cpp file_store.cpp instrumented.cpp json_order.cpp redis_store.cpp redis_text_store.cpp
  resolve.cpp session_context.cpp stats.cpp store.cpp transcript.cpp)
target_link_libraries(anatomia_cache PRIVATE anatomia_cache_redis anatomia_obs Lapilli::crypto)
target_sources(anatomia_cache_redis PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES redis_client.hpp)
target_sources(anatomia_cache PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES cost_estimate.hpp embedding.hpp instrumented.hpp json_order.hpp
    redis_store.hpp redis_text_store.hpp session_context.hpp stats.hpp
    store.hpp transcript.hpp)
