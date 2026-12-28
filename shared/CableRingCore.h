#pragma once

#include <stddef.h>

namespace wvac::core
{
    using Byte = unsigned char;
    using Counter = unsigned long long;

    enum class Status : unsigned char
    {
        Ok = 0,
        InvalidArgument = 1,
        CopyProtected = 2,
    };

    struct Statistics final
    {
        size_t CapacityBytes;
        size_t AvailableBytes;
        Counter Generation;
        Counter BytesAccepted;
        Counter BytesReadFromCable;
        Counter BytesDropped;
        Counter ProtectedDropBytes;
        Counter SilenceBytes;
        bool CopyProtected;
    };

    // Caller owns storage and synchronization. This core performs no allocation,
    // waiting, file I/O, registry access, exception handling, or floating point work.
    class CableRingCore final
    {
    public:
        CableRingCore() noexcept
        {
            Detach();
        }

        CableRingCore(const CableRingCore&) = delete;
        CableRingCore& operator=(const CableRingCore&) = delete;

        Status Initialize(Byte* storage, size_t frameBytes, size_t capacityBytes) noexcept
        {
            if (storage == nullptr || frameBytes == 0 || capacityBytes == 0 ||
                capacityBytes % frameBytes != 0)
            {
                return Status::InvalidArgument;
            }

            m_storage = storage;
            m_frameBytes = frameBytes;
            m_capacityBytes = capacityBytes;
            m_readOffset = 0;
            m_writeOffset = 0;
            m_availableBytes = 0;
            m_startupSilenceBytes = 0;
            m_generation = 1;
            m_bytesAccepted = 0;
            m_bytesReadFromCable = 0;
            m_bytesDropped = 0;
            m_protectedDropBytes = 0;
            m_silenceBytes = 0;
            m_copyProtected = false;
            ZeroBytes(m_storage, m_capacityBytes);
            return Status::Ok;
        }

        void Detach() noexcept
        {
            m_storage = nullptr;
            m_frameBytes = 0;
            m_capacityBytes = 0;
            m_readOffset = 0;
            m_writeOffset = 0;
            m_availableBytes = 0;
            m_startupSilenceBytes = 0;
            m_generation = 0;
            m_bytesAccepted = 0;
            m_bytesReadFromCable = 0;
            m_bytesDropped = 0;
            m_protectedDropBytes = 0;
            m_silenceBytes = 0;
            m_copyProtected = false;
        }

        bool IsInitialized() const noexcept
        {
            return m_storage != nullptr;
        }

        Status Write(const Byte* source, size_t byteCount) noexcept
        {
            if (!IsAlignedBuffer(source, byteCount))
            {
                return Status::InvalidArgument;
            }
            if (m_copyProtected)
            {
                AddCounter(m_protectedDropBytes, byteCount);
                return Status::CopyProtected;
            }
            if (byteCount == 0)
            {
                return Status::Ok;
            }

            const Byte* input = source;
            size_t inputBytes = byteCount;
            if (inputBytes >= m_capacityBytes)
            {
                const size_t skippedInputBytes = inputBytes - m_capacityBytes;
                AddCounter(m_bytesDropped, m_availableBytes);
                AddCounter(m_bytesDropped, skippedInputBytes);
                input += skippedInputBytes;
                inputBytes = m_capacityBytes;
                m_readOffset = 0;
                m_writeOffset = 0;
                m_availableBytes = 0;
            }
            else
            {
                const size_t freeBytes = m_capacityBytes - m_availableBytes;
                const size_t overflowBytes = inputBytes > freeBytes
                    ? inputBytes - freeBytes
                    : 0;
                if (overflowBytes > 0)
                {
                    m_readOffset = (m_readOffset + overflowBytes) % m_capacityBytes;
                    m_availableBytes -= overflowBytes;
                    AddCounter(m_bytesDropped, overflowBytes);
                }
            }

            CopyIntoRing(input, inputBytes);
            m_availableBytes += inputBytes;
            AddCounter(m_bytesAccepted, byteCount);
            return Status::Ok;
        }

        Status Read(Byte* destination, size_t byteCount) noexcept
        {
            if (!IsAlignedBuffer(destination, byteCount))
            {
                return Status::InvalidArgument;
            }
            if (byteCount == 0)
            {
                return Status::Ok;
            }

            // Start the lead only when PCM first arrives. Charge it in frames
            // across reads so even a single queued frame is eventually released.
            if (!m_copyProtected && m_availableBytes != 0 && m_startupSilenceBytes != 0)
            {
                const size_t lead = byteCount < m_startupSilenceBytes
                    ? byteCount : m_startupSilenceBytes;
                ZeroBytes(destination, lead);
                AddCounter(m_silenceBytes, lead);
                m_startupSilenceBytes -= lead;
                destination += lead;
                byteCount -= lead;
            }

            const size_t readableBytes = m_copyProtected
                ? 0
                : ((byteCount < m_availableBytes) ? byteCount : m_availableBytes);
            if (readableBytes > 0)
            {
                CopyOutOfRing(destination, readableBytes);
                m_availableBytes -= readableBytes;
                AddCounter(m_bytesReadFromCable, readableBytes);
            }
            const size_t silenceBytes = byteCount - readableBytes;
            if (silenceBytes > 0)
            {
                ZeroBytes(destination + readableBytes, silenceBytes);
                AddCounter(m_silenceBytes, silenceBytes);
            }
            return Status::Ok;
        }

        void Reset(size_t startupFrames = 0) noexcept
        {
            if (!IsInitialized())
            {
                return;
            }
            ZeroBytes(m_storage, m_capacityBytes);
            m_readOffset = 0;
            m_writeOffset = 0;
            m_availableBytes = 0;
            m_startupSilenceBytes = startupFrames <= m_capacityBytes / m_frameBytes
                ? startupFrames * m_frameBytes : m_capacityBytes;
            IncrementGeneration();
        }

        void SetCopyProtected(bool copyProtected) noexcept
        {
            if (!IsInitialized())
            {
                return;
            }
            ZeroBytes(m_storage, m_capacityBytes);
            m_readOffset = 0;
            m_writeOffset = 0;
            m_availableBytes = 0;
            m_copyProtected = copyProtected;
            IncrementGeneration();
        }

        Statistics GetStatistics() const noexcept
        {
            return Statistics
            {
                m_capacityBytes,
                m_availableBytes,
                m_generation,
                m_bytesAccepted,
                m_bytesReadFromCable,
                m_bytesDropped,
                m_protectedDropBytes,
                m_silenceBytes,
                m_copyProtected,
            };
        }

    private:
        bool IsAlignedBuffer(const Byte* buffer, size_t byteCount) const noexcept
        {
            return m_storage != nullptr && buffer != nullptr &&
                m_frameBytes != 0 && byteCount % m_frameBytes == 0;
        }

        static void ZeroBytes(Byte* destination, size_t byteCount) noexcept
        {
            for (size_t index = 0; index < byteCount; ++index)
            {
                destination[index] = 0;
            }
        }

        static void CopyBytes(Byte* destination, const Byte* source, size_t byteCount) noexcept
        {
            for (size_t index = 0; index < byteCount; ++index)
            {
                destination[index] = source[index];
            }
        }

        static void AddCounter(Counter& counter, size_t increment) noexcept
        {
            constexpr Counter maximum = ~static_cast<Counter>(0);
            const Counter value = static_cast<Counter>(increment);
            counter = value > maximum - counter ? maximum : counter + value;
        }

        void IncrementGeneration() noexcept
        {
            constexpr Counter maximum = ~static_cast<Counter>(0);
            if (m_generation < maximum)
            {
                ++m_generation;
            }
        }

        void CopyIntoRing(const Byte* source, size_t byteCount) noexcept
        {
            const size_t firstBytes = byteCount < m_capacityBytes - m_writeOffset
                ? byteCount
                : m_capacityBytes - m_writeOffset;
            CopyBytes(m_storage + m_writeOffset, source, firstBytes);
            if (firstBytes < byteCount)
            {
                CopyBytes(m_storage, source + firstBytes, byteCount - firstBytes);
            }
            m_writeOffset = (m_writeOffset + byteCount) % m_capacityBytes;
        }

        void CopyOutOfRing(Byte* destination, size_t byteCount) noexcept
        {
            const size_t firstBytes = byteCount < m_capacityBytes - m_readOffset
                ? byteCount
                : m_capacityBytes - m_readOffset;
            CopyBytes(destination, m_storage + m_readOffset, firstBytes);
            if (firstBytes < byteCount)
            {
                CopyBytes(destination + firstBytes, m_storage, byteCount - firstBytes);
            }
            m_readOffset = (m_readOffset + byteCount) % m_capacityBytes;
        }

        Byte* m_storage;
        size_t m_frameBytes;
        size_t m_capacityBytes;
        size_t m_readOffset;
        size_t m_writeOffset;
        size_t m_availableBytes;
        size_t m_startupSilenceBytes;
        Counter m_generation;
        Counter m_bytesAccepted;
        Counter m_bytesReadFromCable;
        Counter m_bytesDropped;
        Counter m_protectedDropBytes;
        Counter m_silenceBytes;
        bool m_copyProtected;
    };
}
