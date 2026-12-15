// Host tests for zip_stream: pio test -e native -f test_zip_stream
// The archive is checked two times: by a small reader here, and by Python zipfile (when python3 is there).

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unity.h>

#include <string>
#include <vector>

#include "zip_stream.h"

namespace {

std::vector<uint8_t> s_zip;
size_t s_failAfter = SIZE_MAX;  // the write function fails when the archive gets longer than this
ZipStreamWriter::Entry s_entries[200];

bool memWrite(void* ctx, const uint8_t* data, size_t len) {
  (void)ctx;
  if (s_zip.size() + len > s_failAfter) return false;
  s_zip.insert(s_zip.end(), data, data + len);
  return true;
}

uint16_t rd16(size_t at) { return uint16_t(s_zip[at] | (s_zip[at + 1] << 8)); }
uint32_t rd32(size_t at) { return uint32_t(rd16(at)) | (uint32_t(rd16(at + 2)) << 16); }

bool writeFile(ZipStreamWriter& z, const char* name, const std::string& data, size_t chunk = 7) {
  if (!z.beginFile(name, 0)) return false;
  for (size_t i = 0; i < data.size(); i += chunk) {
    const size_t n = data.size() - i < chunk ? data.size() - i : chunk;
    if (!z.writeData(reinterpret_cast<const uint8_t*>(data.data() + i), n)) return false;
  }
  return z.endFile();
}

// Reads the archive in s_zip through the central directory. Checks each local header and CRC.
// Returns name -> data in the order of the archive.
std::vector<std::pair<std::string, std::string>> readZip() {
  std::vector<std::pair<std::string, std::string>> files;
  TEST_ASSERT_TRUE(s_zip.size() >= 22);
  const size_t end = s_zip.size() - 22;
  TEST_ASSERT_EQUAL_HEX32(0x06054b50, rd32(end));
  const uint16_t count = rd16(end + 10);
  const uint32_t cdSize = rd32(end + 12);
  size_t p = rd32(end + 16);
  TEST_ASSERT_EQUAL_UINT32(end, p + cdSize);

  for (uint16_t i = 0; i < count; ++i) {
    TEST_ASSERT_EQUAL_HEX32(0x02014b50, rd32(p));
    TEST_ASSERT_EQUAL_UINT16(0, rd16(p + 10));  // store
    const uint32_t crc = rd32(p + 16);
    const uint32_t size = rd32(p + 24);
    TEST_ASSERT_EQUAL_UINT32(size, rd32(p + 20));
    const uint16_t nameLen = rd16(p + 28);
    const uint32_t local = rd32(p + 42);
    const std::string name(reinterpret_cast<const char*>(&s_zip[p + 46]), nameLen);

    TEST_ASSERT_EQUAL_HEX32(0x04034b50, rd32(local));
    TEST_ASSERT_EQUAL_UINT16(nameLen, rd16(local + 26));
    TEST_ASSERT_EQUAL_MEMORY(name.data(), &s_zip[local + 30], nameLen);
    const size_t dataAt = local + 30 + nameLen + rd16(local + 28);
    const std::string data(reinterpret_cast<const char*>(&s_zip[dataAt]), size);
    TEST_ASSERT_EQUAL_HEX32(crc, crc32Update(0, reinterpret_cast<const uint8_t*>(data.data()), data.size()));

    const size_t dd = dataAt + size;  // data descriptor after the data
    TEST_ASSERT_EQUAL_HEX32(0x08074b50, rd32(dd));
    TEST_ASSERT_EQUAL_HEX32(crc, rd32(dd + 4));
    TEST_ASSERT_EQUAL_UINT32(size, rd32(dd + 8));

    files.emplace_back(name, data);
    p += 46 + nameLen + rd16(p + 30) + rd16(p + 32);
  }
  return files;
}

}  // namespace

void setUp() {
  s_zip.clear();
  s_failAfter = SIZE_MAX;
}
void tearDown() {}

static void test_crc32_known_value() {
  const uint8_t text[] = "123456789";
  TEST_ASSERT_EQUAL_HEX32(0xCBF43926, crc32Update(0, text, 9));
  TEST_ASSERT_EQUAL_HEX32(0, crc32Update(0, text, 0));
  // In pieces = in one call.
  TEST_ASSERT_EQUAL_HEX32(0xCBF43926, crc32Update(crc32Update(0, text, 4), text + 4, 5));
}

static void test_dos_date_time() {
  uint16_t date, time;
  zipDosDateTime(1765802096000ULL, date, time);  // 2025-12-15 12:34:56 UTC
  TEST_ASSERT_EQUAL_HEX16(((2025 - 1980) << 9) | (12 << 5) | 15, date);
  TEST_ASSERT_EQUAL_HEX16((12 << 11) | (34 << 5) | (56 / 2), time);

  zipDosDateTime(0, date, time);  // unknown time
  TEST_ASSERT_EQUAL_HEX16((1 << 5) | 1, date);
  TEST_ASSERT_EQUAL_HEX16(0, time);

  zipDosDateTime(1709164800000ULL, date, time);  // 2024-02-29 00:00:00 (leap day)
  TEST_ASSERT_EQUAL_HEX16(((2024 - 1980) << 9) | (2 << 5) | 29, date);
}

static void test_archive_round_trip() {
  ZipStreamWriter z;
  TEST_ASSERT_TRUE(z.begin(memWrite, nullptr, s_entries, 200));
  const std::string a = "t_us,sys,comp,time_boot_ms\n1,1,1,100\n2,1,1,200\n";
  std::string b;
  for (int i = 0; i < 1000; ++i) b += "line " + std::to_string(i) + ",\"text\"\n";
  TEST_ASSERT_TRUE(writeFile(z, "S0007/ATTITUDE.001.csv", a));
  TEST_ASSERT_TRUE(writeFile(z, "S0007/events.csv", ""));  // empty file
  TEST_ASSERT_TRUE(writeFile(z, "S0008/GLOBAL_POSITION_INT.001.csv", b, 333));
  TEST_ASSERT_TRUE(z.finish());
  TEST_ASSERT_EQUAL_UINT32(s_zip.size(), z.bytesWritten());

  const auto files = readZip();
  TEST_ASSERT_EQUAL_size_t(3, files.size());
  TEST_ASSERT_EQUAL_STRING("S0007/ATTITUDE.001.csv", files[0].first.c_str());
  TEST_ASSERT_TRUE(files[0].second == a);
  TEST_ASSERT_TRUE(files[1].second.empty());
  TEST_ASSERT_TRUE(files[2].second == b);
}

static void test_empty_archive() {
  ZipStreamWriter z;
  z.begin(memWrite, nullptr, s_entries, 200);
  TEST_ASSERT_TRUE(z.finish());
  TEST_ASSERT_EQUAL_size_t(22, s_zip.size());
  TEST_ASSERT_EQUAL_size_t(0, readZip().size());
}

static void test_python_reads_archive() {
  if (system("python3 -c 'import zipfile' 2>/dev/null") != 0) TEST_IGNORE_MESSAGE("no python3");

  ZipStreamWriter z;
  z.begin(memWrite, nullptr, s_entries, 200);
  std::string big(100000, 'x');
  for (size_t i = 0; i < big.size(); i += 61) big[i] = '\n';
  TEST_ASSERT_TRUE(writeFile(z, "S0001/meta.txt", "fw=1.0\nboot=3\n"));
  TEST_ASSERT_TRUE(writeFile(z, "S0001/ATTITUDE.001.csv", big, 4096));
  for (int i = 0; i < 100; ++i) {  // many files: offsets of the central directory
    char name[40];
    snprintf(name, sizeof(name), "S0002/M%03d.001.csv", i);
    TEST_ASSERT_TRUE(writeFile(z, name, std::to_string(i)));
  }
  TEST_ASSERT_TRUE(z.finish());

  const char* path = ".pio/test_zip_stream.zip";
  FILE* f = fopen(path, "wb");
  TEST_ASSERT_NOT_NULL(f);
  fwrite(s_zip.data(), 1, s_zip.size(), f);
  fclose(f);

  // python -m zipfile -t prints a bad CRC but exits with 0: use testzip() and assert.
  const std::string cmd = std::string("python3 -c \"import zipfile,sys; z=zipfile.ZipFile(sys.argv[1]); ") +
                          "assert z.testzip() is None; " + "n=z.namelist(); assert len(n)==102, len(n); " +
                          "assert z.read('S0001/meta.txt')==b'fw=1.0\\nboot=3\\n'; " +
                          "assert len(z.read('S0001/ATTITUDE.001.csv'))==100000; " +
                          "assert z.read('S0002/M099.001.csv')==b'99'\" " + path;
  TEST_ASSERT_EQUAL_INT(0, system(cmd.c_str()));
}

static void test_write_error_stops_all() {
  ZipStreamWriter z;
  z.begin(memWrite, nullptr, s_entries, 200);
  s_failAfter = 100;  // the client closes the connection
  TEST_ASSERT_FALSE(writeFile(z, "S0001/A.001.csv", std::string(500, 'a')));
  TEST_ASSERT_TRUE(z.failed());
  TEST_ASSERT_FALSE(z.beginFile("S0001/B.001.csv", 0));
  TEST_ASSERT_FALSE(z.finish());
}

static void test_wrong_use_fails() {
  ZipStreamWriter z;
  const uint8_t d[] = {1, 2, 3};

  z.begin(memWrite, nullptr, s_entries, 200);
  TEST_ASSERT_FALSE(z.writeData(d, 3));  // no beginFile()

  z.begin(memWrite, nullptr, s_entries, 200);
  TEST_ASSERT_TRUE(z.beginFile("a.csv", 0));
  TEST_ASSERT_FALSE(z.beginFile("b.csv", 0));  // no endFile()

  z.begin(memWrite, nullptr, s_entries, 200);
  TEST_ASSERT_TRUE(z.beginFile("a.csv", 0));
  TEST_ASSERT_FALSE(z.finish());  // file not ended

  z.begin(memWrite, nullptr, s_entries, 200);
  const std::string longName(ZipStreamWriter::NAME_MAX_LEN + 1, 'n');
  TEST_ASSERT_FALSE(z.beginFile(longName.c_str(), 0));
  z.begin(memWrite, nullptr, s_entries, 200);
  TEST_ASSERT_FALSE(z.beginFile("", 0));

  TEST_ASSERT_FALSE(z.begin(memWrite, nullptr, nullptr, 0));
}

static void test_too_many_files() {
  ZipStreamWriter z;
  z.begin(memWrite, nullptr, s_entries, 2);
  TEST_ASSERT_TRUE(writeFile(z, "a", "1"));
  TEST_ASSERT_TRUE(writeFile(z, "b", "2"));
  TEST_ASSERT_FALSE(z.beginFile("c", 0));
  TEST_ASSERT_TRUE(z.failed());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_crc32_known_value);
  RUN_TEST(test_dos_date_time);
  RUN_TEST(test_archive_round_trip);
  RUN_TEST(test_empty_archive);
  RUN_TEST(test_python_reads_archive);
  RUN_TEST(test_write_error_stops_all);
  RUN_TEST(test_wrong_use_fails);
  RUN_TEST(test_too_many_files);
  return UNITY_END();
}
