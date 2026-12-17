qt_add_library(qtzettel_core STATIC
    apppaths.cpp apppaths.h
    clock.h
    documentfacts.h
    documentformat.cpp documentformat.h
    documentindex.cpp documentindex.h
    fileoperations.cpp fileoperations.h
    filenames.cpp filenames.h
    filestore.cpp filestore.h
    formatregistry.cpp formatregistry.h
    gitcredentials.cpp gitcredentials.h
    githubclient.cpp githubclient.h
    gitlibrary.cpp gitlibrary.h
    gitrepository.cpp gitrepository.h
    htmlentities.cpp htmlentities.h
    importer.cpp importer.h
    keymanager.cpp keymanager.h
    knownhosts.cpp knownhosts.h
    linkformat.h
    linkresolver.cpp linkresolver.h
    localstate.cpp localstate.h
    recyclebin.cpp recyclebin.h
    remoteurl.cpp remoteurl.h
    repository.h
    repositoryconfig.cpp repositoryconfig.h
    repositoryregistry.cpp repositoryregistry.h
    searchquery.cpp searchquery.h
    secretstore.cpp secretstore.h
    syncservice.cpp syncservice.h
    sqlconnection.cpp sqlconnection.h
    textkey.h
    textfile.cpp textfile.h
    textvariables.cpp textvariables.h
    timer.cpp timer.h
)
target_include_directories(qtzettel_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(qtzettel_core
    PUBLIC Qt6::Core StorageKit::StorageKit
    PRIVATE
        Qt6::Sql Qt6::Concurrent Qt6::Network
        git2 qt6keychain OpenSSL::Crypto
)
qtzettel_checks(qtzettel_core)
