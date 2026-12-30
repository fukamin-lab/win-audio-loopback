#include "VirtualCableTransport.h"

namespace
{
    // round(2^24 * 10^(-1.5 * i / 20)). No FP or allocation on the DPC path.
    constexpr long GainQ24[] = {
        16777216, 14116268, 11877359, 9993552, 8408526, 7074893, 5952781, 5008641,
        4214246, 3545846, 2983458, 2510267, 2112126, 1777133, 1495271, 1258114,
        1058571, 890676, 749411, 630551, 530542, 446396, 375595, 316024,
        265901, 223728, 188243, 158387, 133266, 112130, 94345, 79382,
        66791, 56198, 47285, 39785, 33475, 28166, 23698, 19940,
        16777, 14116, 11877, 9994, 8409, 7075, 5953, 5009,
        4214, 3546, 2983, 2510, 2112, 1777, 1495, 1258,
        1059, 891, 749, 631, 531, 446, 376, 316,
        266,
    };
    static_assert(sizeof(GainQ24) / sizeof(GainQ24[0]) ==
        1 - wvac::kCaptureMinimum / wvac::kCaptureStep, "capture range");

    void Attenuate(UCHAR* pcm, ULONG bytes, const long* gain) noexcept
    {
        if (gain[0] == GainQ24[0] && gain[1] == GainQ24[0]) return;
        for (ULONG i = 0; i + 1 < bytes; i += 2)
        {
            const short sample = static_cast<short>(pcm[i] | (pcm[i + 1] << 8));
            const long long product = static_cast<long long>(sample) * gain[(i / 2) % 2];
            const long long half = 1LL << 23;
            const auto rounded = (product + (product < 0 ? -half : half)) / (1LL << 24);
            pcm[i] = static_cast<UCHAR>(rounded);
            pcm[i + 1] = static_cast<UCHAR>(rounded >> 8);
        }
    }

    NTSTATUS MapCoreStatus(wvac::core::Status status) noexcept
    {
        switch (status)
        {
        case wvac::core::Status::Ok:
            return STATUS_SUCCESS;
        case wvac::core::Status::CopyProtected:
            return STATUS_ACCESS_DENIED;
        case wvac::core::Status::InvalidArgument:
        default:
            return STATUS_INVALID_PARAMETER;
        }
    }
}
namespace wvac
{
    CableRing::CableRing() noexcept :
        m_storage(nullptr),
        m_blockReasons(0)
    {
        KeInitializeSpinLock(&m_lock);
    }

    CableRing::~CableRing()
    {
        Destroy();
    }

    NTSTATUS CableRing::Initialize(ULONG frameBytes, ULONG capacityBytes) noexcept
    {
        if (m_storage != nullptr)
        {
            return STATUS_INVALID_DEVICE_STATE;
        }
        if (frameBytes == 0 || capacityBytes == 0 || capacityBytes % frameBytes != 0)
        {
            return STATUS_INVALID_PARAMETER;
        }

        UCHAR* storage = static_cast<UCHAR*>(
            ExAllocatePool2(POOL_FLAG_NON_PAGED, capacityBytes, kPoolTag));
        if (storage == nullptr)
        {
            return STATUS_INSUFFICIENT_RESOURCES;
        }

        const core::Status status = m_core.Initialize(storage, frameBytes, capacityBytes);
        if (status != core::Status::Ok)
        {
            ExFreePoolWithTag(storage, kPoolTag);
            return MapCoreStatus(status);
        }
        m_storage = storage;
        for (ULONG i = 0; i < kChannelCount; ++i)
        {
            m_level[i] = 0;
            m_muted[i] = false;
        }
        m_blockReasons = static_cast<ULONG>(CableBlockReason::NoRenderStream);
        m_core.SetCopyProtected(true);
        return STATUS_SUCCESS;
    }

    void CableRing::Destroy() noexcept
    {
        KIRQL oldIrql;
        KeAcquireSpinLock(&m_lock, &oldIrql);
        UCHAR* storage = m_storage;
        if (storage != nullptr)
        {
            m_core.Reset();
            m_core.Detach();
            m_storage = nullptr;
            m_blockReasons = 0;
        }
        KeReleaseSpinLock(&m_lock, oldIrql);

        if (storage != nullptr)
        {
            ExFreePoolWithTag(storage, kPoolTag);
        }
    }

    NTSTATUS CableRing::Write(const UCHAR* source, ULONG byteCount) noexcept
    {
        KIRQL oldIrql;
        KeAcquireSpinLock(&m_lock, &oldIrql);
        const core::Status status = m_core.Write(source, byteCount);
        KeReleaseSpinLock(&m_lock, oldIrql);
        return MapCoreStatus(status);
    }

    NTSTATUS CableRing::Read(UCHAR* destination, ULONG byteCount) noexcept
    {
        KIRQL oldIrql;
        KeAcquireSpinLock(&m_lock, &oldIrql);
        const core::Status status = m_core.Read(destination, byteCount);
        long gain[kChannelCount];
        for (ULONG i = 0; i < kChannelCount; ++i)
            gain[i] = m_muted[i] ? 0 : GainQ24[-m_level[i] / kCaptureStep];
        KeReleaseSpinLock(&m_lock, oldIrql);
        if (status == core::Status::Ok) Attenuate(destination, byteCount, gain);
        return MapCoreStatus(status);
    }

    long CableRing::RecordingControl(bool mute, ULONG channel) noexcept
    {
        if (channel >= kChannelCount) return 0;
        KIRQL oldIrql;
        KeAcquireSpinLock(&m_lock, &oldIrql);
        const long value = mute ? static_cast<long>(m_muted[channel]) : m_level[channel];
        KeReleaseSpinLock(&m_lock, oldIrql);
        return value;
    }

    void CableRing::SetRecordingControl(bool mute, ULONG channel, long value) noexcept
    {
        // Restored KS values arrive in dB too. Clamp before negating (LONG_MIN).
        const long level = value >= 0 ? 0 : value <= kCaptureMinimum ? kCaptureMinimum :
            -((-value + kCaptureStep / 2) / kCaptureStep) * kCaptureStep;
        KIRQL oldIrql;
        KeAcquireSpinLock(&m_lock, &oldIrql);
        for (ULONG i = 0; i < kChannelCount; ++i)
        {
            if (channel != i && channel != static_cast<ULONG>(-1)) continue;
            if (mute) m_muted[i] = value != 0;
            else m_level[i] = level;
        }
        KeReleaseSpinLock(&m_lock, oldIrql);
    }

    void CableRing::Reset() noexcept
    {
        KIRQL oldIrql;
        KeAcquireSpinLock(&m_lock, &oldIrql);
        // Accumulate 10 ms of render lead to absorb render/capture timer jitter.
        m_core.Reset(kSamplesPerSecond / 100);
        KeReleaseSpinLock(&m_lock, oldIrql);
    }

    void CableRing::SetBlockReason(CableBlockReason reason, BOOLEAN blocked) noexcept
    {
        KIRQL oldIrql;
        KeAcquireSpinLock(&m_lock, &oldIrql);
        const ULONG reasonValue = static_cast<ULONG>(reason);
        const ULONG oldReasons = m_blockReasons;
        if (blocked != FALSE)
        {
            m_blockReasons |= reasonValue;
        }
        else
        {
            m_blockReasons &= ~reasonValue;
        }
        if (m_blockReasons != oldReasons)
        {
            m_core.SetCopyProtected(m_blockReasons != 0);
        }
        KeReleaseSpinLock(&m_lock, oldIrql);
    }

    CableStatistics CableRing::GetStatistics() noexcept
    {
        KIRQL oldIrql;
        KeAcquireSpinLock(&m_lock, &oldIrql);
        const CableStatistics statistics = m_core.GetStatistics();
        KeReleaseSpinLock(&m_lock, oldIrql);
        return statistics;
    }

    VirtualCableTransport::VirtualCableTransport() noexcept :
        m_initialized(FALSE)
    {
    }

    NTSTATUS VirtualCableTransport::Initialize() noexcept
    {
        if (m_initialized != FALSE)
        {
            return STATUS_INVALID_DEVICE_STATE;
        }

        NTSTATUS status = m_cableA.Initialize(kFrameBytes, kCapacityBytes);
        if (!NT_SUCCESS(status))
        {
            return status;
        }

        status = m_cableB.Initialize(kFrameBytes, kCapacityBytes);
        if (!NT_SUCCESS(status))
        {
            m_cableA.Destroy();
        }
        else
        {
            m_initialized = TRUE;
        }
        return status;
    }

    void VirtualCableTransport::Destroy() noexcept
    {
        m_cableB.Destroy();
        m_cableA.Destroy();
        m_initialized = FALSE;
    }

    CableRing* VirtualCableTransport::Get(CableId cableId) noexcept
    {
        if (m_initialized == FALSE)
        {
            return nullptr;
        }
        if (cableId == CableId::A)
        {
            return &m_cableA;
        }
        if (cableId == CableId::B)
        {
            return &m_cableB;
        }
        return nullptr;
    }

    void VirtualCableTransport::SetAdapterAvailable(BOOLEAN available) noexcept
    {
        if (m_initialized == FALSE)
        {
            return;
        }

        const BOOLEAN blocked = available == FALSE ? TRUE : FALSE;
        m_cableA.SetBlockReason(CableBlockReason::AdapterUnavailable, blocked);
        m_cableB.SetBlockReason(CableBlockReason::AdapterUnavailable, blocked);
    }
}
