// swift lock.swift <input.pdf> <output.pdf> <password>: writes the input with a user password.
import Foundation
import PDFKit

let arguments = CommandLine.arguments
guard arguments.count == 4,
      let document = PDFDocument(url: URL(fileURLWithPath: arguments[1])) else {
    FileHandle.standardError.write("usage: swift lock.swift <input.pdf> <output.pdf> <password>\n".data(using: .utf8)!)
    exit(1)
}
let options: [PDFDocumentWriteOption: Any] = [
    .userPasswordOption: arguments[3],
    .ownerPasswordOption: arguments[3],
]
exit(document.write(to: URL(fileURLWithPath: arguments[2]), withOptions: options) ? 0 : 1)
