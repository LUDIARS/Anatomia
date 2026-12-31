anatomia_add_library(domains_retune
  artifacts.cpp artifacts.hpp error.cpp gather.cpp graph_stats.cpp grouping.cpp json_diagnostic.cpp json_diagnostic.hpp llm.cpp load_taxonomy.cpp pipeline.cpp prompts.cpp register.cpp screens.cpp state.cpp
  steps.cpp taxonomy_ops.cpp taxonomy_store.cpp validation.cpp)
target_link_libraries(anatomia_domains_retune PRIVATE anatomia_js anatomia_core anatomia_domains_core anatomia_screens
  anatomia_supply)
