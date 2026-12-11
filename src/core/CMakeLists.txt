qt_add_library(qtzettel_core STATIC gitlibrary.cpp gitlibrary.h)
target_include_directories(qtzettel_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(qtzettel_core
    PUBLIC Qt6::Core
    PRIVATE
        Qt6::Sql Qt6::Concurrent Qt6::Network StorageKit::StorageKit
        git2 md4c qt6keychain OpenSSL::Crypto
)
qtzettel_checks(qtzettel_core)
