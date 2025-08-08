#include "fh.hpp"
#include <gtest/gtest.h>
#include <random>
#include <string>

std::string random_string(size_t len) {
  const std::string chars =
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
  std::random_device rd;
  std::mt19937 gen(rd());
  std::uniform_int_distribution<size_t> dist(0, chars.size() - 1);

  std::string str;
  for (size_t i = 0; i < len; ++i)
    str += chars[dist(gen)];
  return str;
}

TEST(FunnelHash, InsertAndLookup) {
  FunnelHashTable<std::string, std::string> fh(1280);
  for (size_t i = 0; i < 100; ++i) {
    std::string randok = random_string(rand() % 15);
    std::string randov = random_string(rand() % 15);
    fh.insert(randok, randov);
  }
  fh.insert("Achyuth", "Couchbase");
  auto const t = fh.at("Achyuth");
  ASSERT_NE(t, nullptr);
  EXPECT_EQ(t->val, "Couchbase");
}

int main(int argc, char **argv) {
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
