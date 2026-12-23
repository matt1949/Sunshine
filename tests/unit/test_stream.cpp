/**
 * @file tests/unit/test_stream.cpp
 * @brief Test src/stream.*
 */

#include <cstdint>
#include <functional>
#include <src/stream.h>
#include <string>
#include <vector>

namespace stream {
  std::vector<uint8_t> concat_and_insert(uint64_t insert_size, uint64_t slice_size, const std::string_view &data1, const std::string_view &data2);
  /** @brief Verify production ping routing keeps each channel's sender endpoint. */
  bool test_receive_ping_endpoints(bool session_id_pings);
}  // namespace stream

#include "../tests_common.h"

TEST(StreamPingTests, KeepsLegacyAudioAndVideoSenderEndpointsSeparate) {
  for (int attempt = 0; attempt < 20; ++attempt) {
    ASSERT_TRUE(stream::test_receive_ping_endpoints(false)) << "Attempt " << attempt;
  }
}

TEST(StreamPingTests, KeepsSessionIdAudioAndVideoSenderEndpointsSeparate) {
  for (int attempt = 0; attempt < 20; ++attempt) {
    ASSERT_TRUE(stream::test_receive_ping_endpoints(true)) << "Attempt " << attempt;
  }
}

TEST(ConcatAndInsertTests, ConcatNoInsertionTest) {
  char b1[] = {'a', 'b'};
  char b2[] = {'c', 'd', 'e'};
  auto res = stream::concat_and_insert(0, 2, std::string_view {b1, sizeof(b1)}, std::string_view {b2, sizeof(b2)});
  auto expected = std::vector<uint8_t> {'a', 'b', 'c', 'd', 'e'};
  ASSERT_EQ(res, expected);
}

TEST(ConcatAndInsertTests, ConcatLargeStrideTest) {
  char b1[] = {'a', 'b'};
  char b2[] = {'c', 'd', 'e'};
  auto res = stream::concat_and_insert(1, sizeof(b1) + sizeof(b2) + 1, std::string_view {b1, sizeof(b1)}, std::string_view {b2, sizeof(b2)});
  auto expected = std::vector<uint8_t> {0, 'a', 'b', 'c', 'd', 'e'};
  ASSERT_EQ(res, expected);
}

TEST(ConcatAndInsertTests, ConcatSmallStrideTest) {
  char b1[] = {'a', 'b'};
  char b2[] = {'c', 'd', 'e'};
  auto res = stream::concat_and_insert(1, 1, std::string_view {b1, sizeof(b1)}, std::string_view {b2, sizeof(b2)});
  auto expected = std::vector<uint8_t> {0, 'a', 0, 'b', 0, 'c', 0, 'd', 0, 'e'};
  ASSERT_EQ(res, expected);
}

TEST(StreamVideoPacingTests, LanKeepsOriginalHighSpeedRate) {
  constexpr std::size_t block_size = 1024;
  const auto rate = stream::video_send_rate_packets_per_ms(false, 10000, 20, block_size);
  EXPECT_DOUBLE_EQ(rate, 800000000.0 / 1000.0 / block_size / 8.0);
}

TEST(StreamVideoPacingTests, WanRateIncludesFecAndBurstHeadroom) {
  constexpr std::size_t block_size = 1024;
  const auto rate = stream::video_send_rate_packets_per_ms(true, 10000, 20, block_size);
  EXPECT_DOUBLE_EQ(rate, 10000 * 1000.0 * 1.2 * 1.25 / 1000.0 / block_size / 8.0);
}

TEST(StreamVideoPacingTests, WanRateNeverReachesZeroAtLowBitrate) {
  const auto rate = stream::video_send_rate_packets_per_ms(true, 0, 0, 65535);
  EXPECT_GT(rate, 0.0);
  EXPECT_DOUBLE_EQ(rate, 1000 * 1000.0 * 1.25 / 1000.0 / 65535.0 / 8.0);
}
