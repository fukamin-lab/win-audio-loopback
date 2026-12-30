#pragma once

#include <ntddk.h>
#include "../../shared/CableRingCore.h"

namespace wvac
{
    constexpr ULONG kSamplesPerSecond = 48000;
    constexpr ULONG kBitsPerSample = 16;
    constexpr ULONG kChannelCount = 2;
    constexpr ULONG kFrameBytes = 4;
    // KS volume is in signed 1/65536 dB units. Preserve the old capture grid.
    constexpr long kCaptureStep = 98304; // 1.5 dB
    constexpr long kCaptureMinimum = -96 * 65536;
    constexpr ULONG kCapacityMilliseconds = 250;
    constexpr ULONG kCapacityBytes =
        (kSamplesPerSecond * kFrameBytes * kCapacityMilliseconds) / 1000;
    constexpr ULONG kPoolTag = 'cavW';

    enum class CableId : ULONG
    {
        A = 0,
        B = 1,
    };

    enum class CableBlockReason : ULONG
    {
        NoRenderStream = 0x00000001,
        ContentProtection = 0x00000002,
        LoopbackProtection = 0x00000004,
        AdapterUnavailable = 0x00000008,
    };

    using CableStatistics = core::Statistics;

    class CableRing final
    {
    public:
        CableRing() noexcept;
        ~CableRing();

        CableRing(const CableRing&) = delete;
        CableRing& operator=(const CableRing&) = delete;

        _IRQL_requires_max_(PASSIVE_LEVEL)
        NTSTATUS Initialize(_In_ ULONG frameBytes, _In_ ULONG capacityBytes) noexcept;

        // The owner must stop all active streams before Destroy.
        _IRQL_requires_max_(DISPATCH_LEVEL)
        void Destroy() noexcept;

        // At DISPATCH_LEVEL, source must be nonpaged and resident.
        _IRQL_requires_max_(DISPATCH_LEVEL)
        NTSTATUS Write(
            _In_reads_bytes_(byteCount) const UCHAR* source,
            _In_ ULONG byteCount) noexcept;

        // At DISPATCH_LEVEL, destination must be nonpaged and resident.
        _IRQL_requires_max_(DISPATCH_LEVEL)
        NTSTATUS Read(
            _Out_writes_bytes_(byteCount) UCHAR* destination,
            _In_ ULONG byteCount) noexcept;

        _IRQL_requires_max_(DISPATCH_LEVEL)
        void Reset() noexcept;

        _IRQL_requires_max_(DISPATCH_LEVEL)
        void SetBlockReason(
            _In_ CableBlockReason reason,
            _In_ BOOLEAN blocked) noexcept;

        _IRQL_requires_max_(DISPATCH_LEVEL)
        CableStatistics GetStatistics() noexcept;

        // Node IDs repeat on the two filters. Keep their state on the cable.
        long RecordingControl(bool mute, ULONG channel) noexcept;
        void SetRecordingControl(bool mute, ULONG channel, long value) noexcept;

    private:
        KSPIN_LOCK m_lock;
        UCHAR* m_storage;
        ULONG m_blockReasons;
        core::CableRingCore m_core;
        long m_level[kChannelCount]{};
        bool m_muted[kChannelCount]{};
    };

    class VirtualCableTransport final
    {
    public:
        VirtualCableTransport() noexcept;

        _IRQL_requires_max_(PASSIVE_LEVEL)
        NTSTATUS Initialize() noexcept;

        // The owner must complete stream rundown before Destroy.
        _IRQL_requires_max_(DISPATCH_LEVEL)
        void Destroy() noexcept;

        // The returned pointer is valid only while this transport remains initialized.
        CableRing* Get(_In_ CableId cableId) noexcept;

        _IRQL_requires_max_(DISPATCH_LEVEL)
        void SetAdapterAvailable(_In_ BOOLEAN available) noexcept;

    private:
        CableRing m_cableA;
        CableRing m_cableB;
        BOOLEAN m_initialized;
    };
}
