#include "gitlibrary.h"

#include <QByteArrayView>
#include <QTest>

#include <git2/common.h>
#include <git2/credential.h>
#include <git2/errors.h>
#include <md4c.h>

#include <memory>

class tst_Libraries : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void libgit2HasHttpsAndSsh();
  void libgit2AcceptsAnSshKeyFromMemory();
  void md4cReportsHighlightSpans();

private:
  GitLibrary m_gitLibrary;
};

void tst_Libraries::libgit2HasHttpsAndSsh() {
  const int features = git_libgit2_features();
  QVERIFY((features & GIT_FEATURE_HTTPS) != 0);
  QVERIFY((features & GIT_FEATURE_SSH) != 0);
}

void tst_Libraries::libgit2AcceptsAnSshKeyFromMemory() {
  git_credential *credential = nullptr;
  const int error = git_credential_ssh_key_memory_new(
      &credential, "git", nullptr, "not a key", nullptr);
  const std::unique_ptr<git_credential, decltype(&git_credential_free)> owner(
      credential, &git_credential_free);
  QVERIFY2(error == 0, git_error_last()->message);
}

void tst_Libraries::md4cReportsHighlightSpans() {
  int marks = 0;
  const MD_PARSER parser{
      .abi_version = 0,
      .flags = MD_FLAG_HIGHLIGHT,
      .enter_block = [](MD_BLOCKTYPE, void *, void *) { return 0; },
      .leave_block = [](MD_BLOCKTYPE, void *, void *) { return 0; },
      .enter_span =
          [](MD_SPANTYPE type, void *, void *userdata) {
            if (type == MD_SPAN_MARK) {
              ++*static_cast<int *>(userdata);
            }
            return 0;
          },
      .leave_span = [](MD_SPANTYPE, void *, void *) { return 0; },
      .text = [](MD_TEXTTYPE, const MD_CHAR *, MD_SIZE, void *) { return 0; },
      .debug_log = nullptr,
      .syntax = nullptr,
  };
  constexpr QByteArrayView markdown("==x==");
  QCOMPARE(md_parse(markdown.data(), static_cast<MD_SIZE>(markdown.size()),
                    &parser, &marks),
           0);
  QCOMPARE(marks, 1);
}

QTEST_GUILESS_MAIN(tst_Libraries)
#include "tst_libraries.moc"
