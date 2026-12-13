#include <gtest/gtest.h>
#include <mishmesh/core/PendingRequest.h>

using mishmesh::PendingRequest;

TEST(PendingRequest, BeginEntersWaiting) {
  PendingRequest r;
  r.begin(5, 1000);
  EXPECT_TRUE(r.waiting());
  EXPECT_EQ(PendingRequest::State::Waiting, r.poll(5, 1000));  // no bump, no timeout
}

TEST(PendingRequest, SeqBumpBecomesReady) {
  PendingRequest r;
  r.begin(5, 1000);
  EXPECT_EQ(PendingRequest::State::Ready, r.poll(6, 1100));    // seq changed
  EXPECT_EQ(PendingRequest::State::Ready, r.poll(6, 1200));    // sticky
}

TEST(PendingRequest, TimeoutFires) {
  PendingRequest r;
  r.timeoutMs = 8000;
  r.begin(5, 1000);
  EXPECT_EQ(PendingRequest::State::Waiting, r.poll(5, 8000));  // 7000ms elapsed
  EXPECT_EQ(PendingRequest::State::TimedOut, r.poll(5, 9001)); // >8000ms elapsed
}

TEST(PendingRequest, RearmKeepsWaitingButKeepsTimeoutClock) {
  PendingRequest r;
  r.timeoutMs = 8000;
  r.begin(5, 1000);
  ASSERT_EQ(PendingRequest::State::Ready, r.poll(6, 1100));    // a bump (for another contact)
  r.rearm(6);                                                  // consumer keeps waiting
  EXPECT_TRUE(r.waiting());
  EXPECT_EQ(PendingRequest::State::Waiting, r.poll(6, 2000));  // no further bump
  EXPECT_EQ(PendingRequest::State::TimedOut, r.poll(6, 9001)); // original clock still counts
}

TEST(PendingRequest, ResetReturnsToIdle) {
  PendingRequest r;
  r.begin(5, 1000);
  r.reset();
  EXPECT_FALSE(r.waiting());
  EXPECT_EQ(PendingRequest::State::Idle, r.poll(9, 9999));     // Idle is inert
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
