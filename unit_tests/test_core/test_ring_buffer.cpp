#include <gtest/gtest.h>

#include "types/RingBuffer.hpp"

// `types::RingBuffer` is the inbound RX buffer: fixed capacity, no allocation, one slot always left
// empty so "full" and "empty" stay distinguishable without a shared counter.

namespace
{
using ByteRing = oat::types::RingBuffer<uint8_t, 4>;
}  // namespace

TEST(RingBufferTest, StartsEmpty)
{
    ByteRing ring;

    EXPECT_TRUE(ring.empty());
    EXPECT_EQ(0u, ring.available());
    EXPECT_EQ(3u, ring.free());  // one of four slots stays empty

    uint8_t value = 0;
    EXPECT_FALSE(ring.pop(value));
    EXPECT_FALSE(ring.peek(value));
}

TEST(RingBufferTest, PreservesOrder)
{
    ByteRing ring;
    EXPECT_TRUE(ring.push(1));
    EXPECT_TRUE(ring.push(2));
    EXPECT_TRUE(ring.push(3));
    EXPECT_EQ(3u, ring.available());
    EXPECT_EQ(0u, ring.free());

    for (uint8_t expected = 1; expected <= 3; expected++)
    {
        uint8_t value = 0;
        ASSERT_TRUE(ring.pop(value));
        EXPECT_EQ(expected, value);
    }
    EXPECT_TRUE(ring.empty());
}

TEST(RingBufferTest, PeekDoesNotConsume)
{
    ByteRing ring;
    ring.push(42);

    uint8_t value = 0;
    EXPECT_TRUE(ring.peek(value));
    EXPECT_EQ(42, value);
    EXPECT_EQ(1u, ring.available());
}

TEST(RingBufferTest, WrapsAroundWithoutLosingOrder)
{
    ByteRing ring;
    for (uint8_t i = 0; i < 3; i++)
    {
        ring.push(i);
    }

    uint8_t value = 0;
    ASSERT_TRUE(ring.pop(value));
    EXPECT_EQ(0, value);
    ASSERT_TRUE(ring.pop(value));
    EXPECT_EQ(1, value);

    // The free slots are now at the front, so these two wrap past the end of the storage.
    EXPECT_TRUE(ring.push(3));
    EXPECT_TRUE(ring.push(4));

    for (uint8_t expected = 2; expected <= 4; expected++)
    {
        ASSERT_TRUE(ring.pop(value));
        EXPECT_EQ(expected, value);
    }
    EXPECT_TRUE(ring.empty());
}

TEST(RingBufferTest, FullBufferDropsTheNewestItemAndCountsIt)
{
    ByteRing ring;
    for (uint8_t i = 0; i < 3; i++)
    {
        EXPECT_TRUE(ring.push(i));
    }

    EXPECT_FALSE(ring.push(99));
    EXPECT_EQ(1u, ring.dropped());
    EXPECT_EQ(3u, ring.available());

    // The bytes already accepted are still the head of the stream.
    uint8_t value = 0;
    ASSERT_TRUE(ring.pop(value));
    EXPECT_EQ(0, value);
}

TEST(RingBufferTest, ClearEmptiesTheBufferButKeepsTheDropCount)
{
    ByteRing ring;
    ring.push(1);
    ring.push(2);
    ring.push(3);
    EXPECT_FALSE(ring.push(4));
    EXPECT_FALSE(ring.push(5));

    ring.clear();
    EXPECT_TRUE(ring.empty());
    EXPECT_EQ(2u, ring.dropped());
}

TEST(RingBufferTest, AlternatingPushAndPopNeverReportsFull)
{
    ByteRing ring;
    for (uint8_t i = 0; i < 200; i++)
    {
        ASSERT_TRUE(ring.push(i));
        uint8_t value = 0;
        ASSERT_TRUE(ring.pop(value));
        EXPECT_EQ(i, value);
    }
    EXPECT_EQ(0u, ring.dropped());
}
