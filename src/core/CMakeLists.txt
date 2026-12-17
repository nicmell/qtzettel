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
    frontmatter.cpp frontmatter.h
    gitcredentials.cpp gitcredentials.h
    githubclient.cpp githubclient.h
    gitlibrary.cpp gitlibrary.h
    gitrepository.cpp gitrepository.h
    htmlentities.cpp htmlentities.h
    keymanager.cpp keymanager.h
    knownhosts.cpp knownhosts.h
    linkformatter.cpp linkformatter.h
    linkresolver.cpp linkresolver.h
    localstate.cpp localstate.h
    markdowndocument.h
    markdownformat.cpp markdownformat.h
    markdownparser.cpp markdownparser.h
    notemetadata.cpp notemetadata.h
    notevariables.cpp notevariables.h
    recyclebin.cpp recyclebin.h
    remoteurl.cpp remoteurl.h
    repository.h
    repositoryconfig.cpp repositoryconfig.h
    repositoryregistry.cpp repositoryregistry.h
    searchquery.cpp searchquery.h
    secretstore.cpp secretstore.h
    snippetstore.cpp snippetstore.h
    syncservice.cpp syncservice.h
    sqlconnection.cpp sqlconnection.h
    tasks.cpp tasks.h
    textkey.h
    textfile.cpp textfile.h
    textops.cpp textops.h
    textvariables.cpp textvariables.h
    timer.cpp timer.h
    triggerdetector.cpp triggerdetector.h
)
target_include_directories(qtzettel_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(qtzettel_core
    PUBLIC Qt6::Core StorageKit::StorageKit
    PRIVATE
        Qt6::Sql Qt6::Concurrent Qt6::Network
        git2 md4c qt6keychain OpenSSL::Crypto
)
qtzettel_checks(qtzettel_core)
