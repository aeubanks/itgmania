#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "RageFile.h"
#include "RageFileManager.h"
#include "RageUtil.h"

#if !defined(_WIN32)
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace {

const char* kTestDir = "/unit_test_ragefile/";

void RemoveTestDir() {
  // FIXME: CreateDir leaves a newdir.temp.newdir file behind, and the stale
  // cache hides it from DeleteRecursive. Flush first so cleanup can see it.
  FILEMAN->FlushDirCache(kTestDir);
  FILEMAN->DeleteRecursive(kTestDir);
}

void WriteFile(const std::string& path, const std::string& data) {
  RageFile file;
  ASSERT_TRUE(file.Open(path, RageFile::WRITE));
  ASSERT_EQ(file.Write(data), static_cast<int>(data.size()));
  file.Close();
}

std::string GetMountRoot(const std::string& mount_point) {
  std::vector<RageFileManager::DriverLocation> mounts;
  FILEMAN->GetLoadedDrivers(mounts);
  for (const auto& m : mounts) {
    if (m.mount_point_ == mount_point) {
      return m.root_;
    }
  }
  return {};
}

struct ScopedMount {
  std::string type;
  std::string root;
  std::string mount_point;
  bool mounted = false;

  ScopedMount(std::string t, std::string r, std::string mp)
      : type(std::move(t)), root(std::move(r)), mount_point(std::move(mp)) {
    mounted = FILEMAN->Mount(type, root, mount_point);
  }
  ~ScopedMount() {
    if (mounted) {
      FILEMAN->Unmount(type, root, mount_point);
    }
  }
};

#if !defined(_WIN32)
int ExpectedHashFromStat(const struct stat& st) {
  return static_cast<int>(
      static_cast<unsigned int>(st.st_mtime) +
      static_cast<unsigned int>(st.st_size));
}
#endif

class RageFileManagerCacheTest : public ::testing::Test {
 protected:
  void SetUp() override { RemoveTestDir(); }
  void TearDown() override { RemoveTestDir(); }
};

}  // namespace

TEST_F(RageFileManagerCacheTest, CreateDirUpdatesParentCache) {
  ASSERT_FALSE(FILEMAN->DoesFileExist(kTestDir));

  FILEMAN->CreateDir(kTestDir);

  EXPECT_TRUE(FILEMAN->DoesFileExist(kTestDir));
  EXPECT_TRUE(FILEMAN->IsADirectory(kTestDir));
  EXPECT_EQ(FILEMAN->GetFileType(kTestDir), RageFileManager::TYPE_DIR);
}

TEST_F(RageFileManagerCacheTest, CannotOpenDirectoryForWrite) {
  FILEMAN->CreateDir(kTestDir);

  RageFile file;
  EXPECT_FALSE(file.Open(kTestDir, RageFile::WRITE));
}

TEST_F(RageFileManagerCacheTest, ImplicitDirectoryCreationUpdatesCache) {
  const std::string nestedFile = std::string(kTestDir) + "a/b/c/file.txt";

  RageFile file;
  ASSERT_TRUE(file.Open(nestedFile, RageFile::WRITE));
  ASSERT_EQ(file.Write("hello"), 5);
  file.Close();

  EXPECT_TRUE(FILEMAN->IsADirectory(std::string(kTestDir) + "a/"));
  EXPECT_TRUE(FILEMAN->IsADirectory(std::string(kTestDir) + "a/b/"));
  EXPECT_TRUE(FILEMAN->IsADirectory(std::string(kTestDir) + "a/b/c/"));
  EXPECT_TRUE(FILEMAN->IsAFile(nestedFile));

  RageFile readFile;
  ASSERT_TRUE(readFile.Open(nestedFile, RageFile::READ));
  std::string data;
  ASSERT_NE(readFile.Read(data), -1);
  EXPECT_EQ(data, "hello");
}

TEST_F(RageFileManagerCacheTest, ReadStringFullPartialAndSeek) {
  const std::string path = std::string(kTestDir) + "large.bin";
  std::string payload(150000, '\0');
  for (size_t i = 0; i < payload.size(); ++i) {
    payload[i] = static_cast<char>((i * 31 + 7) & 0xFF);
  }

  {
    RageFile out;
    ASSERT_TRUE(out.Open(path, RageFile::WRITE));
    ASSERT_EQ(out.Write(payload), static_cast<int>(payload.size()));
    out.Close();
  }

  RageFile in;
  ASSERT_TRUE(in.Open(path, RageFile::READ));
  EXPECT_EQ(in.GetFileSize(), static_cast<int>(payload.size()));

  // Full read into non-empty string clears prior contents and reaches EOF.
  std::string data = "stale-data";
  EXPECT_EQ(in.Read(data), static_cast<int>(payload.size()));
  EXPECT_EQ(data, payload);
  EXPECT_TRUE(in.AtEOF());

  // Zero-byte read returns empty string.
  ASSERT_EQ(in.Seek(100), 100);
  EXPECT_EQ(in.Read(data, 0), 0);
  EXPECT_TRUE(data.empty());
  EXPECT_EQ(in.Tell(), 100);

  // Partial read after Seek.
  EXPECT_EQ(in.Read(data, 5000), 5000);
  EXPECT_EQ(data, payload.substr(100, 5000));
  EXPECT_FALSE(in.AtEOF());

  // Read more bytes than remaining.
  ASSERT_EQ(
      in.Seek(static_cast<int>(payload.size()) - 25),
      static_cast<int>(payload.size()) - 25);
  EXPECT_EQ(in.Read(data, 100), 25);
  EXPECT_EQ(data, payload.substr(payload.size() - 25));
  EXPECT_TRUE(in.AtEOF());
}

TEST_F(RageFileManagerCacheTest, GetFileSizeMatchesWrittenBytes) {
  for (int expected_size : {0, 17, 100000}) {
    const std::string path =
        std::string(kTestDir) + "size_" + std::to_string(expected_size);
    {
      RageFile out;
      ASSERT_TRUE(out.Open(path, RageFile::WRITE));
      std::string payload(expected_size, 'x');
      ASSERT_EQ(out.Write(payload), expected_size);
      out.Close();
    }

    RageFile in;
    ASSERT_TRUE(in.Open(path, RageFile::READ));
    EXPECT_EQ(in.GetFileSize(), expected_size);
    if (expected_size > 5) {
      ASSERT_EQ(in.Seek(5), 5);
      EXPECT_EQ(in.GetFileSize(), expected_size);
      EXPECT_EQ(in.Tell(), 5);
    }
  }
}

TEST_F(RageFileManagerCacheTest, ReadOpenExactCaseInsensitiveAndErrors) {
  const std::string exact_path =
      std::string(kTestDir) + "MixedDir/TestFile.Txt";
  const std::string lower_path =
      std::string(kTestDir) + "mixeddir/testfile.txt";
  {
    RageFile out;
    ASSERT_TRUE(out.Open(exact_path, RageFile::WRITE));
    ASSERT_EQ(out.Write("payload"), 7);
    out.Close();
  }

  // Exact-case fast path.
  {
    RageFile in;
    ASSERT_TRUE(in.Open(exact_path, RageFile::READ));
    std::string data;
    ASSERT_EQ(in.Read(data), 7);
    EXPECT_EQ(data, "payload");
  }

  // Case-insensitive fallback via FilenameDB.
  {
    RageFile in;
    ASSERT_TRUE(in.Open(lower_path, RageFile::READ));
    std::string data;
    ASSERT_EQ(in.Read(data), 7);
    EXPECT_EQ(data, "payload");
  }

  // Missing file fails cleanly.
  {
    RageFile in;
    EXPECT_FALSE(
        in.Open(std::string(kTestDir) + "does_not_exist.txt", RageFile::READ));
  }

  // Opening a directory for read fails cleanly.
  {
    RageFile in;
    EXPECT_FALSE(in.Open(std::string(kTestDir) + "MixedDir", RageFile::READ));
  }
}

TEST_F(RageFileManagerCacheTest, GetFileSizeAndHash) {
  const std::string mixed_dir = std::string(kTestDir) + "MixedDir";
  const std::string exact_path = mixed_dir + "/TestFile.Txt";
  const std::string lower_path =
      std::string(kTestDir) + "mixeddir/testfile.txt";
  const std::string sub_dir = mixed_dir + "/SubDir";
  const std::string sub_file = sub_dir + "/nested.txt";

  ASSERT_NO_FATAL_FAILURE(WriteFile(exact_path, "hello world"));
  ASSERT_NO_FATAL_FAILURE(WriteFile(sub_file, "abc"));

  // Exact-case, case-insensitive, and trailing-slash lookups.
  const int file_hash = FILEMAN->GetFileHash(exact_path);
  EXPECT_EQ(FILEMAN->GetFileSizeInBytes(exact_path), 11);
  EXPECT_NE(file_hash, -1);

  EXPECT_EQ(FILEMAN->GetFileSizeInBytes(lower_path), 11);
  EXPECT_EQ(FILEMAN->GetFileHash(lower_path), file_hash);

  EXPECT_EQ(FILEMAN->GetFileSizeInBytes(exact_path + "/"), 11);
  EXPECT_EQ(FILEMAN->GetFileHash(exact_path + "/"), file_hash);

  // Directory size and hash with and without trailing slash.
  const int dir_size = FILEMAN->GetFileSizeInBytes(mixed_dir);
  const int dir_hash = FILEMAN->GetFileHash(mixed_dir);
  EXPECT_EQ(FILEMAN->GetFileSizeInBytes(mixed_dir + "/"), dir_size);
  EXPECT_EQ(FILEMAN->GetFileHash(mixed_dir + "/"), dir_hash);

#if !defined(_WIN32)
  const std::string root = GetMountRoot("/");
  ASSERT_FALSE(root.empty());

  struct stat file_st;
  ASSERT_EQ(stat((root + exact_path).c_str(), &file_st), 0);
  EXPECT_EQ(
      FILEMAN->GetFileSizeInBytes(exact_path),
      static_cast<int>(file_st.st_size));
  EXPECT_EQ(file_hash, ExpectedHashFromStat(file_st));

  struct stat dir_st;
  ASSERT_EQ(stat((root + mixed_dir).c_str(), &dir_st), 0);
  EXPECT_EQ(dir_size, static_cast<int>(dir_st.st_size));
  EXPECT_EQ(dir_hash, ExpectedHashFromStat(dir_st));
#endif

  // Missing and invalid / traversal paths return -1.
  for (const char* invalid :
       {"", "/", "/.", "/..", "/unit_test_ragefile/does_not_exist.txt"}) {
    EXPECT_EQ(FILEMAN->GetFileSizeInBytes(invalid), -1) << invalid;
    EXPECT_EQ(FILEMAN->GetFileHash(invalid), -1) << invalid;
  }
#if !defined(_WIN32)
  EXPECT_EQ(FILEMAN->GetFileSizeInBytes("/../unit_test_scratch"), -1);
  EXPECT_EQ(FILEMAN->GetFileHash("/../unit_test_scratch"), -1);
#endif

  // GetHashForDirectory includes both files and subdirectories.
  const std::string mixed_dir_slash = mixed_dir + "/";
  const unsigned int expected_dir_hash = GetHashForString(mixed_dir_slash) +
                                         GetHashForFile(exact_path) +
                                         GetHashForFile(sub_dir);
  EXPECT_EQ(GetHashForDirectory(mixed_dir_slash), expected_dir_hash);

#if !defined(_WIN32)
  // Live update after overwrite without FlushDirCache.
  std::vector<std::string> listing;
  FILEMAN->GetDirListing(mixed_dir_slash + "*", listing, false, false);
  ASSERT_NO_FATAL_FAILURE(WriteFile(exact_path, "updated longer content"));

  EXPECT_EQ(FILEMAN->GetFileSizeInBytes(exact_path), 22);
  EXPECT_NE(FILEMAN->GetFileHash(exact_path), file_hash);
  EXPECT_NE(GetHashForDirectory(mixed_dir_slash), expected_dir_hash);
#endif
}

#if !defined(_WIN32)
TEST_F(RageFileManagerCacheTest, PosixSymlinkHandling) {
  const std::string target_file = std::string(kTestDir) + "target.txt";
  const std::string target_dir = std::string(kTestDir) + "target_dir";
  const std::string nested_file = target_dir + "/nested.txt";
  ASSERT_NO_FATAL_FAILURE(WriteFile(target_file, "symlinked"));
  ASSERT_NO_FATAL_FAILURE(WriteFile(nested_file, "in-dir"));

  const std::string root = GetMountRoot("/");
  ASSERT_FALSE(root.empty());
  const std::string real_dir = root + kTestDir;
  const std::string real_link_file = real_dir + "link_to_file";
  const std::string real_link_dir = real_dir + "link_to_dir";
  const std::string real_broken = real_dir + "broken_link";

  struct SymlinkGuard {
    std::vector<std::string> paths;
    ~SymlinkGuard() {
      for (const std::string& p : paths) {
        unlink(p.c_str());
      }
    }
  } guard{{real_link_file, real_link_dir, real_broken}};

  ASSERT_EQ(symlink("target.txt", real_link_file.c_str()), 0);
  ASSERT_EQ(symlink("target_dir", real_link_dir.c_str()), 0);
  ASSERT_EQ(symlink("does_not_exist", real_broken.c_str()), 0);

  FILEMAN->FlushDirCache(kTestDir);

  std::vector<std::string> listing;
  FILEMAN->GetDirListing(std::string(kTestDir) + "*", listing, false, false);
  auto has_entry = [&](const std::string& name) {
    return std::find(listing.begin(), listing.end(), name) != listing.end();
  };
  EXPECT_TRUE(has_entry("link_to_file"));
  EXPECT_TRUE(has_entry("link_to_dir"));
  EXPECT_FALSE(has_entry("broken_link"));

  const std::string link_file = std::string(kTestDir) + "link_to_file";
  const std::string link_dir = std::string(kTestDir) + "link_to_dir";
  const std::string broken_link = std::string(kTestDir) + "broken_link";

  EXPECT_EQ(FILEMAN->GetFileType(link_file), RageFileManager::TYPE_FILE);
  EXPECT_EQ(FILEMAN->GetFileSizeInBytes(link_file), 9);
  EXPECT_EQ(FILEMAN->GetFileHash(link_file), FILEMAN->GetFileHash(target_file));

  EXPECT_EQ(FILEMAN->GetFileType(link_dir), RageFileManager::TYPE_DIR);
  EXPECT_EQ(
      FILEMAN->GetFileSizeInBytes(link_dir),
      FILEMAN->GetFileSizeInBytes(target_dir));
  EXPECT_EQ(FILEMAN->GetFileHash(link_dir), FILEMAN->GetFileHash(target_dir));
  EXPECT_EQ(FILEMAN->GetFileSizeInBytes(link_dir + "/nested.txt"), 6);

  EXPECT_EQ(FILEMAN->GetFileType(broken_link), RageFileManager::TYPE_NONE);
  EXPECT_EQ(FILEMAN->GetFileSizeInBytes(broken_link), -1);
  EXPECT_EQ(FILEMAN->GetFileHash(broken_link), -1);
}
#endif

TEST_F(RageFileManagerCacheTest, TimeoutDriverDelegatesSizeAndHash) {
  const std::string src_dir = std::string(kTestDir) + "timeout_src";
  ASSERT_NO_FATAL_FAILURE(
      WriteFile(src_dir + "/Sample.Txt", "timeout-payload"));

  const std::string root = GetMountRoot("/");
  ASSERT_FALSE(root.empty());

  ScopedMount native("dir", root + src_dir, "/unit_test_timeout_native");
  ASSERT_TRUE(native.mounted);
  ScopedMount timeout(
      "timeout", "/unit_test_timeout_native", "/unit_test_timeout");
  ASSERT_TRUE(timeout.mounted);

  const std::string native_file = "/unit_test_timeout_native/Sample.Txt";
  const std::string timeout_file = "/unit_test_timeout/Sample.Txt";
  const std::string timeout_lower = "/unit_test_timeout/sample.txt";
  const std::string timeout_missing = "/unit_test_timeout/missing.txt";

  EXPECT_EQ(FILEMAN->GetFileSizeInBytes(timeout_file), 15);
  EXPECT_EQ(
      FILEMAN->GetFileSizeInBytes(timeout_file),
      FILEMAN->GetFileSizeInBytes(native_file));
  EXPECT_EQ(
      FILEMAN->GetFileHash(timeout_file), FILEMAN->GetFileHash(native_file));
  EXPECT_NE(FILEMAN->GetFileHash(timeout_file), -1);

  EXPECT_EQ(FILEMAN->GetFileSizeInBytes(timeout_lower), 15);
  EXPECT_EQ(
      FILEMAN->GetFileHash(timeout_lower), FILEMAN->GetFileHash(native_file));

  EXPECT_EQ(FILEMAN->GetFileSizeInBytes(timeout_missing), -1);
  EXPECT_EQ(FILEMAN->GetFileHash(timeout_missing), -1);
}
