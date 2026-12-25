anatomia_add_library(domains_retune
  error.cpp graph_stats.cpp grouping.cpp json_diagnostic.cpp json_diagnostic.hpp llm.cpp pipeline.cpp prompts.cpp register.cpp state.cpp
  steps.cpp taxonomy_ops.cpp validation.cpp)
target_link_libraries(anatomia_domains_retune PRIVATE anatomia_js anatomia_domains_core)
