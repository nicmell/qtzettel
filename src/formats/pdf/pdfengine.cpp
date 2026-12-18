#include "pdfengine.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QThread>
#include <StorageKit/File.h>

#include <algorithm>
#include <chrono>
#include <thread>

using namespace std::chrono_literals;

namespace {

// The engine of the process, while it exists.
struct EngineSlot {
  std::mutex mutex;
  std::unique_ptr<PdfEngine> engine;
  bool ended = false;
};

EngineSlot &engineSlot() {
  static EngineSlot slot;
  return slot;
}

std::unique_ptr<QIODevice> deviceOf(const PdfSource &source) {
  if (source.url.isEmpty()) {
    auto buffer = std::make_unique<QBuffer>();
    buffer->setData(source.bytes);
    return buffer;
  }
  return std::make_unique<StorageKit::File>(source.url);
}

PdfOpened::Status statusOf(const QPdfDocument &pdf) {
  if (pdf.status() == QPdfDocument::Status::Ready) {
    return PdfOpened::Status::Ready;
  }
  switch (pdf.error()) {
  case QPdfDocument::Error::IncorrectPassword:
    return PdfOpened::Status::NeedsPassword;
  case QPdfDocument::Error::UnsupportedSecurityScheme:
    return PdfOpened::Status::Unsupported;
  default:
    return PdfOpened::Status::Broken;
  }
}

// load() closes an open document, and the close forgets its password.
PdfOpened opened(PdfEngine::Document &document, const PdfSource &source) {
  document.pdf.close();
  document.device = deviceOf(source);
  if (!document.device->open(QIODevice::ReadOnly)) {
    return {};
  }
  document.pdf.setPassword(source.password);
  PdfEngine::loadAlone(document.pdf, document.device.get());
  const PdfOpened::Status status = statusOf(document.pdf);
  if (status != PdfOpened::Status::Ready) {
    return {.status = status, .pageCount = 0, .firstPage = {}};
  }
  return {.status = status,
          .pageCount = document.pdf.pageCount(),
          .firstPage = document.pdf.pagePointSize(0)};
}

} // namespace

PdfEngine::PdfEngine() : m_thread(QThread::create([this] { work(); })) {
  m_thread->setObjectName(QStringLiteral("PdfEngine"));
  m_thread->start();
}

PdfEngine::~PdfEngine() {
  {
    const std::scoped_lock lock(m_mutex);
    m_ending = true;
  }
  m_wake.notify_all();
  std::ignore = m_thread->wait();
}

PdfEngine *PdfEngine::instance() {
  EngineSlot &slot = engineSlot();
  const std::scoped_lock lock(slot.mutex);
  if (!slot.engine && !slot.ended) {
    slot.engine.reset(new PdfEngine);
    qAddPostRoutine(&PdfEngine::end);
  }
  return slot.engine.get();
}

PdfEngine *PdfEngine::existing() {
  EngineSlot &slot = engineSlot();
  const std::scoped_lock lock(slot.mutex);
  return slot.engine.get();
}

void PdfEngine::post(Task task) {
  std::unique_lock lock(m_mutex);
  if (m_ending) {
    lock.unlock();
    if (task.drop) {
      task.drop();
    }
    return;
  }
  m_queue.push_back(std::move(task));
  lock.unlock();
  m_wake.notify_one();
}

QFuture<PdfOpened> PdfEngine::load(int file, PdfSource source) {
  return run<PdfOpened>(
      file, Lane::Visible,
      [this, file, read = std::move(source)](Document *document) {
        return opened(document != nullptr ? *document : documentFor(file),
                      read);
      });
}

void PdfEngine::loadAlone(QPdfDocument &pdf, QIODevice *device) {
  static std::mutex loading;
  const std::scoped_lock lock(loading);
  pdf.load(device);
}

void PdfEngine::close(int file) {
  {
    const std::scoped_lock lock(m_mutex);
    m_shown.erase(file);
  }
  post({.file = file,
        .lane = Lane::Visible,
        .page = -1,
        .run = [this, file](Document *) { m_documents.erase(file); },
        .drop = {},
        .cancelled = {}});
}

void PdfEngine::setShownPages(int file, PageRange pages) {
  const std::scoped_lock lock(m_mutex);
  m_shown.insert_or_assign(file, pages);
}

void PdfEngine::end() {
  std::unique_ptr<PdfEngine> ending;
  {
    EngineSlot &slot = engineSlot();
    const std::scoped_lock lock(slot.mutex);
    ending = std::move(slot.engine);
    slot.ended = true;
  }
}

void PdfEngine::work() {
  while (std::optional<Task> task = next()) {
    if (task->cancelled && task->cancelled()) {
      if (task->drop) {
        task->drop();
      }
      continue;
    }
    const auto found = m_documents.find(task->file);
    const bool hadDocument = found != m_documents.end();
    task->run(hadDocument ? found->second.get() : nullptr);
    // The lock of Qt PDF is not fair: README.md, "PDF".
    if (hadDocument || m_documents.contains(task->file)) {
      std::this_thread::sleep_for(1ms);
    }
  }
  std::deque<Task> rest;
  {
    const std::scoped_lock lock(m_mutex);
    rest.swap(m_queue);
  }
  for (const Task &task : rest) {
    if (task.drop) {
      task.drop();
    }
  }
  m_documents.clear();
}

std::optional<PdfEngine::Task> PdfEngine::next() {
  std::unique_lock lock(m_mutex);
  m_wake.wait(lock, [this] { return m_ending || !m_queue.empty(); });
  if (m_ending) {
    return std::nullopt;
  }
  const auto first = std::ranges::min_element(
      m_queue, {}, [this](const Task &task) { return laneOf(task); });
  Task task = std::move(*first);
  m_queue.erase(first);
  return task;
}

PdfEngine::Lane PdfEngine::laneOf(const Task &task) const {
  if (task.lane != Lane::Visible || task.page < 0) {
    return task.lane;
  }
  const auto shown = m_shown.find(task.file);
  const bool outside =
      shown != m_shown.end() &&
      (task.page < shown->second.first || task.page > shown->second.last);
  return outside ? Lane::Near : Lane::Visible;
}

PdfEngine::Document &PdfEngine::documentFor(int file) {
  auto &document = m_documents[file];
  if (!document) {
    document = std::make_unique<Document>();
  }
  return *document;
}
