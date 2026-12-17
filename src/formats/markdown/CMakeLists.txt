qtzettel_add_format(markdown REQUIRED
    SOURCES
        frontmatter.cpp frontmatter.h
        linkformatter.cpp linkformatter.h
        markdowndocument.h
        markdownformat.cpp markdownformat.h
        markdownparser.cpp markdownparser.h
        notemetadata.cpp notemetadata.h
        notevariables.cpp notevariables.h
        snippetstore.cpp snippetstore.h
        tasks.cpp tasks.h
        textops.cpp textops.h
        triggerdetector.cpp triggerdetector.h
    LIBRARIES md4c
)
