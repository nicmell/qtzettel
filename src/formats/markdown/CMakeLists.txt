qtzettel_add_format(markdown REQUIRED
    SOURCES
        codefont.cpp codefont.h
        editoractions.cpp editoractions.h
        editorcontroller.cpp editorcontroller.h
        frontmatter.cpp frontmatter.h
        linkformatter.cpp linkformatter.h
        linkrouter.cpp linkrouter.h
        markdowndocument.h
        markdownformat.cpp markdownformat.h
        markdownhighlighter.cpp markdownhighlighter.h
        markdownparser.cpp markdownparser.h
        markdownview.cpp markdownview.h
        notedocumentmodel.cpp notedocumentmodel.h
        notemetadata.cpp notemetadata.h
        notesession.cpp notesession.h
        notevariables.cpp notevariables.h
        opennote.cpp opennote.h
        outlinemodel.cpp outlinemodel.h
        pickermodel.cpp pickermodel.h
        richtextwriter.cpp richtextwriter.h
        snippetmodel.cpp snippetmodel.h
        snippetstore.cpp snippetstore.h
        tasks.cpp tasks.h
        textops.cpp textops.h
        triggerdetector.cpp triggerdetector.h
    LIBRARIES md4c
    QML_URI QtZettel.Markdown
    QML_FILES
        CodeBlock.qml EditorToolbar.qml ImageBlock.qml MarkdownConfigurationSection.qml
        MarkdownView.qml NoteEditor.qml NoteInformation.qml NoteView.qml OutlinePanel.qml
        SnippetsPage.qml TableBlock.qml TagsPanel.qml TextBlock.qml
    ICONS
        arrow-left arrow-u-up-left arrow-u-up-right at brackets-curly brackets-square caret-down
        caret-up chat-centered-dots check-square checks clipboard clipboard-text code code-block
        copy corners-out eye eye-closed file-plus file-text hash highlighter link list-bullets
        list-numbers lock-simple magnifying-glass pencil-simple plus quotes scissors selection-all
        square squares-four table text-aa text-b text-h text-h-five text-h-four text-h-one
        text-h-six text-h-three text-h-two text-italic text-strikethrough text-subscript
        text-superscript text-t text-underline trash x
)
