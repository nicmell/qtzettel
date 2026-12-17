#pragma once

#include <QByteArray>
#include <QFuture>
#include <QIODevice>
#include <QPdfDocument>
#include <QPromise>
#include <QSizeF>
#include <QString>
#include <QUrl>
#include <QtClassHelperMacros>

#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <type_traits>
#include <unordered_map>
#include <utility>

class QThread;

// The file of a load: its bytes, or else the file at `url`, which stays open
// while the document is open.
struct PdfSource {
  QByteArray bytes;
  QUrl url;
  // Empty: no password.
  QString password;
};

// What a load of a file gives.
struct PdfOpened {
  enum class Status { Ready, NeedsPassword, Broken, Unsupported };

  Status status = Status::Broken;
  int pageCount = 0;
  // In points.
  QSizeF firstPage;
};

// The one thread of the process that calls Qt PDF for the views, with a queue
// of tasks. The document of each PdfFile lives and goes away there. README.md,
// "PDF", has the reason.
class PdfEngine final {
public:
  // The order of the queue: each task of a lane runs before each task of the
  // lanes after it, and the tasks of one lane run in the order of their posts.
  enum class Lane { Visible, Near, Find, Thumbnail };

  // The document of a file, on the engine thread.
  struct Document {
    // What `pdf` reads while it is open. It goes after `pdf`.
    std::unique_ptr<QIODevice> device;
    QPdfDocument pdf;
  };

  // Pages of a file, from `first` to `last`.
  struct PageRange {
    int first = 0;
    int last = -1;
  };

  // A task of the queue.
  struct Task {
    // The number of a PdfFile, or 0 for none.
    int file = 0;
    Lane lane = Lane::Visible;
    // The page of `file` that the task is for, or -1. A task of the lane
    // Visible for a page out of the view of its file runs as one of Near.
    int page = -1;
    // On the engine thread, with the document of `file`, or with null when
    // the file has none. The engine pauses after it only when `file` has a
    // document before or after it: README.md, "PDF".
    std::function<void(Document *)> run;
    // In place of `run`, for a task that the queue drops: after its cancel,
    // and at the end of the engine. Can be empty.
    std::function<void()> drop;
    // True once the task is not wanted. Can be empty.
    std::function<bool()> cancelled;
  };

  ~PdfEngine();
  Q_DISABLE_COPY_MOVE(PdfEngine)

  // The engine of the process: the first call makes it, and the end of the
  // QCoreApplication destroys it. Null after that end.
  [[nodiscard]] static PdfEngine *instance();
  // The engine of the process, or null when no call of instance() made it, or
  // after its end.
  [[nodiscard]] static PdfEngine *existing();

  void post(Task task);
  // Runs `task`, a function of a `Document *` that gives a Result, on the
  // engine thread with the document of `file`, or with null for a file with no
  // document. A cancel of the future before the run drops the task.
  template <typename Result, typename Work>
  QFuture<Result> run(int file, Lane lane, Work task, int page = -1) {
    auto promise = std::make_shared<QPromise<Result>>();
    QFuture<Result> future = promise->future();
    promise->start();
    post({.file = file,
          .lane = lane,
          .page = page,
          .run =
              [promise, work = std::move(task)](Document *document) {
                if constexpr (std::is_void_v<Result>) {
                  work(document);
                } else {
                  promise->addResult(work(document));
                }
                promise->finish();
              },
          .drop =
              [promise] {
                promise->future().cancel();
                promise->finish();
              },
          .cancelled = [promise] { return promise->isCanceled(); }});
    return future;
  }
  // Loads `source` into the document of `file`, which the first load makes.
  [[nodiscard]] QFuture<PdfOpened> load(int file, PdfSource source);
  // Loads `device` into `pdf` while no other call of it loads. Each load of
  // the process goes through it: README.md, "PDF".
  static void loadAlone(QPdfDocument &pdf, QIODevice *device);
  // Removes the document of `file`, after the tasks of the lane Visible that
  // came before.
  void close(int file);
  // The view of `file` shows `pages`.
  void setShownPages(int file, PageRange pages);

private:
  PdfEngine();
  static void end();
  void work();
  // Waits for the next task. None at the end of the engine.
  std::optional<Task> next();
  // The lane in which `task` runs now. m_mutex is held.
  [[nodiscard]] Lane laneOf(const Task &task) const;
  // The document of `file`, which this call makes when the file has none.
  Document &documentFor(int file);

  std::mutex m_mutex;
  std::condition_variable m_wake;
  // m_mutex guards them.
  std::deque<Task> m_queue;
  bool m_ending = false;
  // The pages in view of each file that has a view.
  std::unordered_map<int, PageRange> m_shown;
  // Only the engine thread uses it.
  std::unordered_map<int, std::unique_ptr<Document>> m_documents;
  std::unique_ptr<QThread> m_thread;
};
