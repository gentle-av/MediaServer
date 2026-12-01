#pragma once

#include "html-server/app/App.h"
#include "profilers/Profiler.h"
#include <atomic>
#include <memory>
#include <thread>
class MusicDatabase;
class PlaylistDatabase;
class MusicRepository;
class PlaylistRepository;
class MetadataCache;
class MusicLibraryController;
class MusicScanController;
class PlaylistController;
class PlayerController;
class VideoController;
class PowerController;
class AlbumArtController;
class AlbumManagementController;
class MusicMetadataController;
class MusicPlaybackController;
class MonitorController;
class SubtitleController;
class BookDatabase;
class BookService;
class BookController;
class BookmarkController;
class BookRepository;
class BookScanController;
class AuthorInfoController;
class BookTocController;

class MediaServerCore {
public:
  MediaServerCore(int argc, char *argv[]);
  ~MediaServerCore();
  bool run();
  void shutdown();
  bool isRunning() const { return running.load(); }

private:
  bool initialize();
  bool initializeDatabases();
  bool initializeRepositories();
  bool initializeServices();
  bool initializeServer();
  bool initializeCors();
  bool initializeControllers();
  bool startServer();
  void runMainLoop();
  std::unique_ptr<Profiler> profiler;
  ProfileConfig config;
  std::shared_ptr<MusicDatabase> musicDb;
  std::shared_ptr<PlaylistDatabase> playlistDb;
  std::shared_ptr<MusicRepository> musicRepo;
  std::shared_ptr<PlaylistRepository> playlistRepo;
  std::shared_ptr<MetadataCache> cache;
  std::unique_ptr<App> app;
  std::unique_ptr<MusicLibraryController> libraryController;
  std::unique_ptr<MusicScanController> scanController;
  std::unique_ptr<PlaylistController> playlistController;
  std::shared_ptr<PlayerController> playerController;
  std::unique_ptr<VideoController> videoController;
  std::unique_ptr<PowerController> powerController;
  std::unique_ptr<AlbumArtController> albumArtController;
  std::unique_ptr<AlbumManagementController> albumManagementController;
  std::unique_ptr<MusicMetadataController> metadataController;
  std::unique_ptr<MusicPlaybackController> playbackController;
  std::unique_ptr<MonitorController> monitorController;
  std::unique_ptr<SubtitleController> subtitleController;
  std::shared_ptr<BookDatabase> bookDb;
  std::shared_ptr<BookService> bookService;
  std::unique_ptr<BookController> bookController;
  std::unique_ptr<BookmarkController> bookmarkController;
  std::shared_ptr<BookRepository> bookRepo;
  std::unique_ptr<BookScanController> bookScanController;
  std::unique_ptr<BookTocController> bookTocController;
  std::unique_ptr<AuthorInfoController> authorInfoController;
  std::atomic<bool> running{true};
  std::jthread mainLoopThread;
};
