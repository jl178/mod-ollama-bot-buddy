# Bundled header-only dependencies: cpp-httplib and nlohmann/json (both MIT).
if(TARGET modules)
    target_include_directories(modules PRIVATE ${CMAKE_CURRENT_LIST_DIR}/deps)
endif()
