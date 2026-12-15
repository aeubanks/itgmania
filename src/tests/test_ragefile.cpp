#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "RageFile.h"
#include "RageFileManager.h"

namespace {

const char* kTestDir = "/unit_test_ragefile/";

void RemoveTestDir() {
  FILEMAN->DeleteRecursive(kTestDir);
  // Flush for inter-test isolation: FilenameDB::ResolvePath and DelFile use
  // different trailing-slash keys, so DelFile can leave stale entries behind.
  FILEMAN->FlushDirCache(kTestDir);
}

void WriteAndClose(
    const std::string& path, const std::string& data,
    int mode = RageFile::WRITE) {
  RageFile file;
  ASSERT_TRUE(file.Open(path, mode));
  ASSERT_EQ(file.Write(data), static_cast<int>(data.size()));
  file.Close();
}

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

TEST_F(RageFileManagerCacheTest, WriteIntoCachedDirectoryUpdatesCache) {
  FILEMAN->CreateDir(kTestDir);

  // Verify CreateDir removed its temporary file and cache kTestDir.
  std::vector<std::string> listing;
  FILEMAN->GetDirListing(std::string(kTestDir) + "*", listing, false, false);
  EXPECT_TRUE(listing.empty());

  const std::string safe_path = std::string(kTestDir) + "safe.txt";
  ASSERT_NO_FATAL_FAILURE(WriteAndClose(safe_path, "safe-write"));
  EXPECT_TRUE(FILEMAN->DoesFileExist(safe_path));
  EXPECT_TRUE(FILEMAN->IsAFile(safe_path));
  EXPECT_EQ(FILEMAN->GetFileSizeInBytes(safe_path), 10);

  const std::string streamed_path = std::string(kTestDir) + "streamed.txt";
  const std::string reopened_path = std::string(kTestDir) + "reopened.txt";
  RageFile file;
  ASSERT_TRUE(file.Open(streamed_path, RageFile::WRITE | RageFile::STREAMED));
  ASSERT_EQ(file.Write("streamed-data"), 13);

  // Reopening the same RageFile triggers an implicit Close() on streamed_path.
  ASSERT_TRUE(file.Open(reopened_path, RageFile::WRITE));
  EXPECT_TRUE(FILEMAN->DoesFileExist(streamed_path));
  EXPECT_TRUE(FILEMAN->IsAFile(streamed_path));
  EXPECT_EQ(FILEMAN->GetFileSizeInBytes(streamed_path), 13);

  ASSERT_EQ(file.Write("reopened"), 8);
  file.Close();
  EXPECT_TRUE(FILEMAN->DoesFileExist(reopened_path));
  EXPECT_TRUE(FILEMAN->IsAFile(reopened_path));
  EXPECT_EQ(FILEMAN->GetFileSizeInBytes(reopened_path), 8);
}

TEST_F(RageFileManagerCacheTest, OverwriteInCachedDirectoryUpdatesSizeAndHash) {
  FILEMAN->CreateDir(kTestDir);

  const std::string path = std::string(kTestDir) + "overwrite.txt";
  ASSERT_NO_FATAL_FAILURE(WriteAndClose(path, "initial"));

  ASSERT_TRUE(FILEMAN->IsAFile(path));
  const int initial_size = FILEMAN->GetFileSizeInBytes(path);
  const int initial_hash = FILEMAN->GetFileHash(path);
  ASSERT_EQ(initial_size, 7);

  ASSERT_NO_FATAL_FAILURE(WriteAndClose(path, "longer overwritten payload"));

  EXPECT_TRUE(FILEMAN->IsAFile(path));
  EXPECT_EQ(FILEMAN->GetFileSizeInBytes(path), 26);
  EXPECT_NE(FILEMAN->GetFileHash(path), initial_hash);
}
