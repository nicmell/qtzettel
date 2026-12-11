qt_add_library(qtzettel_core STATIC
    apppaths.cpp apppaths.h
    fileoperations.cpp fileoperations.h
    gitlibrary.cpp gitlibrary.h
    repository.h
    repositoryregistry.cpp repositoryregistry.h
)
target_include_directories(qtzettel_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(qtzettel_core
    PUBLIC Qt6::Core StorageKit::StorageKit
    PRIVATE
        Qt6::Sql Qt6::Concurrent Qt6::Network
        git2 md4c qt6keychain OpenSSL::Crypto
)
qtzettel_checks(qtzettel_core)
