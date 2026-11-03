#pragma once

#include <stddef.h>
#include <stdint.h>

namespace oat
{
namespace types
{

/// A fixed-capacity FIFO that never allocates.
///
/// Single producer, single consumer, lock-free: the producer only writes `_head` and the consumer
/// only writes `_tail`, so an interrupt-context producer and a main-loop consumer can share it
/// without masking interrupts. One slot is always left empty, which is what distinguishes "full"
/// from "empty" without a separate count (a count would need both sides to write it).
///
/// The indices are `volatile` and every access is followed or preceded by a compiler barrier: that
/// is all the ordering this needs on the single-core MCUs the firmware targets, and it keeps the
/// header free of `__atomic_*` builtins — avr-gcc emits calls to libatomic for the 16-bit forms and
/// never links it.
///
/// Lives in `types/` rather than `core/` because the RX path that uses it is in `hal/` and
/// `adapters/`, and neither may include `core/`; `types/` is the one leaf every layer may name.
///
/// Overflow policy: a push into a full buffer drops the *newest* byte and counts it, because the
/// bytes already accepted are the start of a command and the layer above is what decides to
/// resynchronise.
template <typename T, size_t Capacity> class RingBuffer
{
    static_assert(Capacity >= 2, "a ring needs two slots: one always stays empty");

  public:
    /// Bytes that can be written before the buffer is full.
    size_t free() const
    {
        const size_t head = load(&_head);
        const size_t tail = load(&_tail);
        return Capacity - 1 - used(head, tail);
    }

    /// Bytes waiting to be read.
    size_t available() const
    {
        return used(load(&_head), load(&_tail));
    }

    bool empty() const
    {
        return available() == 0;
    }

    /// Appends one item. False when the buffer was full, in which case the item is dropped and
    /// counted.
    bool push(T item)
    {
        const size_t head = load(&_head);
        const size_t next = increment(head);
        if (next == load(&_tail))
        {
            _dropped++;
            return false;
        }
        _storage[head] = item;
        store(&_head, next);
        return true;
    }

    /// Removes the oldest item. False when the buffer was empty.
    bool pop(T &out)
    {
        const size_t tail = load(&_tail);
        if (tail == load(&_head))
        {
            return false;
        }
        out = _storage[tail];
        store(&_tail, increment(tail));
        return true;
    }

    /// The oldest item without removing it. False when the buffer was empty.
    bool peek(T &out) const
    {
        const size_t tail = load(&_tail);
        if (tail == load(&_head))
        {
            return false;
        }
        out = _storage[tail];
        return true;
    }

    /// Forgets everything buffered. Producer and consumer must be quiescent.
    void clear()
    {
        store(&_tail, load(&_head));
    }

    /// Items dropped because the buffer was full. Diagnostics and tests.
    uint32_t dropped() const
    {
        return _dropped;
    }

  private:
    static constexpr size_t increment(size_t index)
    {
        return (index + 1) % Capacity;
    }

    static size_t used(size_t head, size_t tail)
    {
        return (head >= tail) ? (head - tail) : (Capacity - tail + head);
    }

    /// Keeps the compiler from moving loads or stores across the index update: the other side may
    /// be an interrupt handler, which the compiler cannot see.
    static void barrier()
    {
        __asm__ __volatile__("" ::: "memory");
    }

    static size_t load(const volatile size_t *value)
    {
        const size_t result = *value;
        barrier();
        return result;
    }

    static void store(volatile size_t *target, size_t value)
    {
        barrier();
        *target = value;
    }

    T _storage[Capacity]       = {};
    volatile size_t _head      = 0;  ///< written by the producer only
    volatile size_t _tail      = 0;  ///< written by the consumer only
    uint32_t _dropped          = 0;  ///< producer only
};

}  // namespace types
}  // namespace oat
